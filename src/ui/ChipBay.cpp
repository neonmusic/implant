#include "ChipBay.h"

using namespace ImplantColours;

namespace
{
    // Le misure del cassetto, nelle coordinate del cassettino (340 × 222). Lo zoccolo è uno ZIF universale a 48
    // contatti: il SID (28 piedini), l'AY e POKEY (40) ci stanno, Paula (48) lo riempie. Un piedino ogni 10 punti
    constexpr float trayX = 36.0f, trayY = 62.0f, trayWidth = 268.0f, trayLength = 118.0f;
    constexpr float socketWidth = 254.0f, socketHeight = 62.0f;
    constexpr int socketContacts = 24; // per lato
    constexpr float socketX = trayX + (trayWidth - socketWidth) * 0.5f, socketY = trayY + 30.0f;

    juce::Rectangle<float> chipBody (ImplantUi::ChipKind kind)
    {
        const auto width = (float) ImplantUi::chipPins (kind) * 10.0f;
        return { socketX + (socketWidth - width) * 0.5f, socketY + 12.0f, width, 38.0f };
    }

    float ease (float t) { return t < 0.5f ? 2.0f * t * t : 1.0f - std::pow (-2.0f * t + 2.0f, 2.0f) * 0.5f; }

    double now() { return juce::Time::getMillisecondCounterHiRes(); }

    void setParameter (ImplantProcessor& processor, const char* id, float value)
    {
        auto* param = processor.parameters.getParameter (id);

        if (std::abs (param->getValue() - value) > 0.1f)
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (value);
            param->endChangeGesture();
        }
    }

    // Il chip seduto nello zoccolo diventa quello che suona: SID, AY, Paula o POKEY, e il suo modello (Paula: la
    // macchina resta quella scelta, A500 o A1200; POKEY ha un modello solo)
    void setChipParameters (ImplantProcessor& processor, ImplantUi::ChipKind kind)
    {
        using ImplantUi::ChipKind;
        auto* chip = processor.parameters.getParameter ("chip");
        const auto family = ImplantUi::isPokey (kind) ? 3.0f : (ImplantUi::isPaula (kind) ? 2.0f : (ImplantUi::isAy (kind) ? 1.0f : 0.0f));
        setParameter (processor, "chip", chip->convertTo0to1 (family));

        if (ImplantUi::isPaula (kind) || ImplantUi::isPokey (kind))
            return;

        if (ImplantUi::isAy (kind))
            setParameter (processor, "ay_model", kind == ChipKind::ym2149 ? 1.0f : 0.0f);
        else
            setParameter (processor, "model", kind == ChipKind::sid6581 ? 1.0f : 0.0f);
    }

    // I chip della spugna: i due SID, i due AY, Paula e POKEY (un chip senza tipo sarebbe di una fase futura, spento)
    struct TrayChip { const char* name; const char* sub; std::optional<ImplantUi::ChipKind> kind; const char* phase; };
    const TrayChip trayChips[] { { "SID", "8580", ImplantUi::ChipKind::sid8580, nullptr }, { "SID", "6581", ImplantUi::ChipKind::sid6581, nullptr },
                                 { "AY-3", "8910", ImplantUi::ChipKind::ay8910, nullptr }, { "YM", "2149", ImplantUi::ChipKind::ym2149, nullptr },
                                 { "PAULA", "8364", ImplantUi::ChipKind::paula, nullptr }, { "POKEY", "C012294", ImplantUi::ChipKind::pokey, nullptr } };
    constexpr int trayCount = 6;
}

namespace ImplantUi
{
    juce::String chipName (ChipKind kind)
    {
        switch (kind)
        {
            case ChipKind::sid8580: return "CSG 8580R5";
            case ChipKind::sid6581: return "MOS 6581R4";
            case ChipKind::ay8910:  return "GI AY-3-8910";
            case ChipKind::ym2149:  return "YAMAHA YM2149F";
            case ChipKind::paula:   return "MOS 8364R7 PAULA";
            case ChipKind::pokey:   return "C012294B-01 POKEY";
        }

        return {};
    }

    juce::String chipSub (ChipKind kind)
    {
        switch (kind)
        {
            case ChipKind::sid8580: return "2793  25  USA";
            case ChipKind::sid6581: return "3684  25  HONG KONG";
            case ChipKind::ay8910:  return "8524  TAIWAN";
            case ChipKind::ym2149:  return "8705  JAPAN";
            case ChipKind::paula:   return "CBM  4589  HONG KONG";
            case ChipKind::pokey:   return "ATARI  8246  USA";
        }

        return {};
    }

    int chipPins (ChipKind kind)  { return isPaula (kind) ? 24 : (isAy (kind) || isPokey (kind) ? 20 : 14); }
    bool isAy (ChipKind kind)     { return kind == ChipKind::ay8910 || kind == ChipKind::ym2149; }
    bool isPaula (ChipKind kind)  { return kind == ChipKind::paula; }
    bool isPokey (ChipKind kind)  { return kind == ChipKind::pokey; }

    ChipKind kindIn (ImplantProcessor& processor)
    {
        auto raw = [&processor] (const char* id) { return processor.parameters.getRawParameterValue (id)->load() > 0.5f; };
        const auto family = std::lround (processor.parameters.getRawParameterValue ("chip")->load());

        if (family == 3)
            return ChipKind::pokey;

        if (family == 2)
            return ChipKind::paula;

        if (family == 1)
            return raw ("ay_model") ? ChipKind::ym2149 : ChipKind::ay8910;

        return raw ("model") ? ChipKind::sid6581 : ChipKind::sid8580;
    }

    // ---------------- ChipOverlay ----------------

    ChipOverlay::ChipOverlay()
    {
        setInterceptsMouseClicks (false, false);
    }

    void ChipOverlay::startDrag (ChipKind model, juce::Point<float> at)
    {
        stopTimer();
        flightDone = nullptr;
        shownModel = model;
        position = at;
        scale = 1.12f;
        repaint();
    }

    void ChipOverlay::moveDrag (juce::Point<float> at)
    {
        position = at;
        repaint();
    }

    void ChipOverlay::endDrag()
    {
        shownModel.reset();
        repaint();
    }

    void ChipOverlay::fly (ChipKind model, juce::Point<float> from, juce::Point<float> to, double ms, std::function<void()> done)
    {
        shownModel = model;
        flightFrom = from;
        flightTo = to;
        position = from;
        flightStart = now();
        flightLength = ms;
        flightDone = std::move (done);
        startTimerHz (60);
        repaint();
    }

    void ChipOverlay::timerCallback()
    {
        const auto t = (float) juce::jlimit (0.0, 1.0, (now() - flightStart) / flightLength);
        const auto e = ease (t);
        // un piccolo arco verso l'alto, come una mano che porta il chip
        position = flightFrom + (flightTo - flightFrom) * e - juce::Point<float> (0.0f, 40.0f * std::sin (juce::MathConstants<float>::pi * e));
        repaint();

        if (t >= 1.0f)
        {
            stopTimer();
            shownModel.reset();
            repaint();

            if (auto done = std::move (flightDone))
                done();
        }
    }

    void ChipOverlay::paint (juce::Graphics& g)
    {
        if (! shownModel)
            return;

        const auto body = chipBody (*shownModel).withCentre (position);
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::scale (scale, scale, position.x, position.y));
        ImplantDraw::softShadow (g, body.translated (8.0f, 14.0f).reduced (6.0f, 0.0f), 10.0f, 0.65f);
        ImplantDraw::chip (g, body, chipPins (*shownModel), chipName (*shownModel), chipSub (*shownModel));
    }

    // ---------------- ChipBay ----------------

    ChipBay::ChipBay (ImplantProcessor& p, ChipOverlay& o) : processor (p), overlay (o)
    {
        seatedModel = kindIn (processor);
        setTooltip ("The chip drawer. Click to open or close it; drag a chip from the foam into it; right-click for more");
    }

    juce::Point<float> ChipBay::socketCentre() const
    {
        return getBounds().toFloat().getTopLeft() + chipBody (ChipKind::sid8580).getCentre();
    }

    juce::Rectangle<float> ChipBay::frontArea() const
    {
        const auto y = trayY + trayLength - 2.0f - (1.0f - open) * trayLength;
        return { trayX - 10.0f, y, trayWidth + 20.0f, 20.0f };
    }

    void ChipBay::run (std::vector<Step> newSteps)
    {
        steps = std::move (newSteps);
        stepStarted = false;
        startTimerHz (60);
    }

    void ChipBay::timerCallback()
    {
        // Le fibre si spengono piano dopo l'innesto
        glow = std::max (0.0f, glow - 0.012f);

        if (steps.empty())
        {
            if (glow <= 0.0f)
                stopTimer();

            repaint();
            return;
        }

        auto& step = steps.front();

        if (! stepStarted)
        {
            stepStarted = true;
            stepStart = now();

            if (step.start)
                step.start();
        }

        const auto t = step.ms <= 0.0 ? 1.0f : (float) juce::jlimit (0.0, 1.0, (now() - stepStart) / step.ms);

        if (step.update)
            step.update (ease (t));

        if (t >= 1.0f && stepStarted)
        {
            auto end = std::move (step.end);
            steps.erase (steps.begin());
            stepStarted = false;

            if (end)
                end();
        }

        repaint();

        if (onChange)
            onChange();
    }

    void ChipBay::toggleDrawer()
    {
        if (isBusy())
            return;

        const auto from = open, to = open > 0.5f ? 0.0f : 1.0f;
        run ({ { 260.0, nullptr, [this, from, to] (float t) { open = from + (to - from) * t; }, nullptr } });
    }

    void ChipBay::insert (ChipKind model, std::optional<juce::Point<float>> fromPage)
    {
        if (isBusy())
            return;

        // Lo stesso chip già nel cassetto: torna nella spugna se era in mano, e basta
        if (chipIn && model == seatedModel)
        {
            if (fromPage && trayPositionOf)
                overlay.fly (model, *fromPage, trayPositionOf (model), 220.0, [this] { if (onChange) onChange(); });

            setChipParameters (processor, model);
            return;
        }

        std::vector<Step> plan;
        const auto openFrom = open;

        if (open < 1.0f)
            plan.push_back ({ 260.0 * (1.0f - openFrom), nullptr, [this, openFrom] (float t) { open = openFrom + (1.0f - openFrom) * t; }, nullptr });

        plan.push_back ({ 130.0, nullptr, [this] (float t) { lever = t; }, nullptr });

        if (chipIn)
        {
            plan.push_back ({ 230.0, nullptr, [this] (float t) { lift = t; fade = 1.0f - t; },
                             [this] { chipIn = false; lift = 0.0f; fade = 1.0f; if (onChange) onChange(); } });
        }

        // Il volo: lo fa lo strato sopra la pagina; il cassetto aspetta
        const auto from = fromPage ? *fromPage : (trayPositionOf ? trayPositionOf (model) : socketCentre().translated (0.0f, 200.0f));
        plan.push_back ({ 360.0, [this, model, from] { overlay.fly (model, from, socketCentre().translated (0.0f, -10.0f), 340.0, nullptr); }, nullptr,
                         [this, model] { seatedModel = model; chipIn = true; lift = 1.0f; fade = 1.0f; } });

        // Scende e si siede: qui il suono cambia
        plan.push_back ({ 160.0, nullptr, [this] (float t) { lift = 1.0f - t; },
                         [this, model] { lift = 0.0f; glow = 1.0f; setChipParameters (processor, model); if (onChange) onChange(); } });
        plan.push_back ({ 130.0, nullptr, [this] (float t) { lever = 1.0f - t; }, nullptr });

        // Era chiuso: si richiude, come l'aveva lasciato
        if (openFrom < 0.5f)
        {
            plan.push_back ({ 380.0, nullptr, nullptr, nullptr });
            plan.push_back ({ 280.0, nullptr, [this] (float t) { open = 1.0f - t; }, nullptr });
        }

        run (std::move (plan));
    }

    void ChipBay::mouseDown (const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
        {
            showMenu();
            return;
        }

        // La fessura e il frontale aprono e chiudono
        const auto slot = juce::Rectangle<float> (30.0f, 40.0f, 280.0f, 40.0f);

        if (slot.contains (e.position) || frontArea().expanded (4.0f).contains (e.position))
            toggleDrawer();
    }

    void ChipBay::showMenu()
    {
        juce::PopupMenu menu;
        menu.addSectionHeader ("Chip drawer");
        menu.addItem (open > 0.5f ? "Close the drawer" : "Open the drawer", ! isBusy(), false, [this] { toggleDrawer(); });
        menu.addSeparator();

        for (const auto& [model, label] : { std::pair { ChipKind::sid8580, "Insert the SID 8580" }, std::pair { ChipKind::sid6581, "Insert the SID 6581" },
                                            std::pair { ChipKind::ay8910, "Insert the AY-3-8910 (ZX Spectrum 128, CPC, MSX)" },
                                            std::pair { ChipKind::ym2149, "Insert the YM2149 (Atari ST)" },
                                            std::pair { ChipKind::paula, "Insert Paula (Amiga 500 / 1200)" },
                                            std::pair { ChipKind::pokey, "Insert POKEY (Atari 400 / 800 / XL / XE)" } })
            menu.addItem (label, ! isBusy(), chipIn && seatedModel == model, [this, model] { insert (model); });

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

    void ChipBay::paint (juce::Graphics& g)
    {
        // Due viti per lato tengono la piastra del cassettino
        for (const auto& [x, y] : { std::pair { 16.0f, 60.0f }, std::pair { 324.0f, 60.0f }, std::pair { 16.0f, 182.0f }, std::pair { 324.0f, 182.0f } })
            ImplantDraw::screw (g, x, y, 4.0f, x * 1.7f + y);

        // La fessura nel pannello
        const auto slot = juce::Rectangle<float> (30.0f, 40.0f, 280.0f, 40.0f);
        g.setColour (juce::Colour (0xff020104));
        g.fillRoundedRectangle (slot, 3.0f);
        juce::ColourGradient shade (juce::Colours::black, 0.0f, slot.getY(), juce::Colour (0xff1a1526).withAlpha (0.6f), 0.0f, slot.getBottom(), false);
        g.setGradientFill (shade);
        g.fillRoundedRectangle (slot, 3.0f);

        // Il cassetto: esce dalla fessura, il contenuto scorre con lui
        const auto dy = -(1.0f - open) * trayLength;
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (juce::Rectangle<int> (20, (int) trayY, 300, 160));
            g.addTransform (juce::AffineTransform::translation (0.0f, dy));

            juce::Path tray;
            tray.startNewSubPath (trayX, trayY);
            tray.lineTo (trayX + trayWidth, trayY);
            tray.lineTo (trayX + trayWidth + 6.0f, trayY + trayLength);
            tray.lineTo (trayX - 6.0f, trayY + trayLength);
            tray.closeSubPath();
            g.setColour (juce::Colour (0xff0d0a14));
            g.fillPath (tray);
            g.setColour (line);
            g.strokePath (tray, juce::PathStrokeType (1.0f));

            // Le fibre: qualcosa di vivo intorno allo zoccolo (si accendono all'innesto)
            const std::array<std::array<float, 4>, 4> fibres {{ { trayX + 6.0f, trayY + 8.0f, trayX + 60.0f, trayY + 52.0f },
                                                                { trayX + 262.0f, trayY + 10.0f, trayX + 212.0f, trayY + 50.0f },
                                                                { trayX + 2.0f, trayY + 108.0f, trayX + 58.0f, trayY + 84.0f },
                                                                { trayX + 268.0f, trayY + 106.0f, trayX + 214.0f, trayY + 86.0f } }};
            for (size_t i = 0; i < fibres.size(); ++i)
            {
                const auto& f = fibres[i];
                juce::Path fibre;
                fibre.startNewSubPath (f[0], f[1]);
                fibre.cubicTo (f[0] + (f[2] - f[0]) * 0.2f + 8.0f, f[1] + (f[3] - f[1]) * 0.8f, f[0] + (f[2] - f[0]) * 0.7f, f[3] - 10.0f, f[2], f[3]);
                const auto colour = i % 2 ? magenta : violet;
                g.setColour (colour.withAlpha (0.12f + 0.35f * glow));
                g.strokePath (fibre, juce::PathStrokeType (3.5f + 3.0f * glow));
                g.setColour (colour.withAlpha (0.6f + 0.4f * glow));
                g.strokePath (fibre, juce::PathStrokeType (1.0f));
            }

            // Lo zoccolo ZIF con la levetta
            const auto socket = juce::Rectangle<float> (socketX, socketY, socketWidth, socketHeight);
            juce::ColourGradient zif (juce::Colour (0xff3b2f5c), 0.0f, socket.getY(), juce::Colour (0xff1f1833), 0.0f, socket.getBottom(), false);
            g.setGradientFill (zif);
            g.fillRoundedRectangle (socket, 2.0f);
            g.setColour (juce::Colour (0xff05040a));
            g.drawRoundedRectangle (socket, 2.0f, 1.0f);
            g.setColour (juce::Colour (0xff0a0812));

            for (int i = 0; i < socketContacts; ++i)
            {
                g.fillRect (socketX + 8.0f + (float) i * 10.0f, socketY + 6.0f, 3.4f, 6.0f);
                g.fillRect (socketX + 8.0f + (float) i * 10.0f, socketY + 50.0f, 3.4f, 6.0f);
            }

            const auto pivot = juce::Point<float> (socketX + socketWidth - 2.0f, socketY + 8.0f);
            const auto angle = -juce::MathConstants<float>::halfPi * lever;
            const auto tip = pivot + juce::Point<float> (std::cos (angle), std::sin (angle)) * 20.0f;
            g.setColour (juce::Colour (0xff9c96a8));
            g.drawLine ({ pivot, tip }, 4.0f);
            g.setColour (juce::Colour (0xffbdb6c8));
            g.fillRoundedRectangle (juce::Rectangle<float> (6.0f, 6.0f).withCentre (tip), 2.0f);

            // Il chip, se c'è (sollevato mentre entra o esce)
            if (chipIn)
            {
                const auto scale = 1.0f + 0.12f * lift;
                const auto seat = chipBody (seatedModel);
                const auto body = seat.translated (0.0f, -10.0f * lift);
                juce::Graphics::ScopedSaveState chipState (g);
                g.setOpacity (fade);
                ImplantDraw::softShadow (g, seat.translated (2.0f + 6.0f * lift, 3.0f + 10.0f * lift).reduced (6.0f, 0.0f), 4.0f + 6.0f * lift, 0.6f);
                g.addTransform (juce::AffineTransform::scale (scale, scale, body.getCentreX(), body.getCentreY()));
                ImplantDraw::chip (g, body, chipPins (seatedModel), chipName (seatedModel), chipSub (seatedModel));
            }

            // Un velo viola sotto il chip
            if (chipIn)
            {
                const auto seat = chipBody (seatedModel);
                juce::ColourGradient veil (violet.withAlpha (0.08f + 0.12f * glow), seat.getCentreX(), seat.getCentreY(),
                                           violet.withAlpha (0.0f), seat.getCentreX() + 110.0f, seat.getCentreY(), true);
                g.setGradientFill (veil);
                g.fillEllipse (seat.expanded (30.0f, 26.0f));
            }
        }

        // Chiuso: sulla piastra, inciso, il chip che c'è dentro
        if (open < 0.3f && chipIn)
        {
            const auto alpha = 1.0f - open / 0.3f;
            ImplantDraw::text (g, "INSIDE", (float) getWidth() * 0.5f, 128.0f, 10.0f, textDim.withAlpha (alpha), juce::Justification::centred, 0.3f);
            g.setFont (ImplantDraw::mono (17.0f));
            g.setColour (violetLight.withAlpha (0.55f * alpha));
            g.drawText (chipName (seatedModel), juce::Rectangle<float> (0.0f, 134.0f, (float) getWidth(), 22.0f), juce::Justification::centred, false);
            ImplantDraw::text (g, "CLICK TO OPEN", (float) getWidth() * 0.5f, 174.0f, 10.0f, textDim.withAlpha (0.8f * alpha), juce::Justification::centred, 0.2f);
        }

        // Il frontale del cassetto con la maniglia e il suo LED
        const auto front = frontArea();
        juce::ColourGradient face (juce::Colour (0xff211c2e), 0.0f, front.getY(), juce::Colour (0xff121019), 0.0f, front.getBottom(), false);
        g.setGradientFill (face);
        g.fillRoundedRectangle (front, 2.0f);
        g.setColour (line);
        g.drawRoundedRectangle (front, 2.0f, 1.0f);
        g.setColour (juce::Colour (0xff030206));
        g.fillRoundedRectangle (juce::Rectangle<float> (56.0f, 7.0f).withCentre (front.getCentre()), 3.5f);
        g.setColour (line);
        g.drawRoundedRectangle (juce::Rectangle<float> (56.0f, 7.0f).withCentre (front.getCentre()), 3.5f, 1.0f);

        const auto busy = isBusy();
        const auto colour = busy ? magenta : violet;
        const auto ledX = front.getRight() - 16.0f, ledY = front.getCentreY();
        g.setColour (colour.withAlpha (0.35f));
        g.fillEllipse (ledX - 5.0f, ledY - 5.0f, 10.0f, 10.0f);
        g.setColour (colour);
        g.fillEllipse (ledX - 2.6f, ledY - 2.6f, 5.2f, 5.2f);
        ImplantDraw::text (g, busy ? "INSERTING" : (open > 0.5f ? "OPEN" : "LOCKED"), ledX - 8.0f, ledY + 3.5f, 9.0f, colour,
                           juce::Justification::right, 0.14f);

        ImplantDraw::text (g, juce::String (juce::CharPointer_UTF8 ("CLICK THE DRAWER \xc2\xb7 DRAG A CHIP IN")), (float) getWidth() * 0.5f,
                           214.0f, 10.0f, textDim, juce::Justification::centred, 0.1f);
    }

    // ---------------- ChipTray ----------------

    ChipTray::ChipTray (ChipBay& bayToUse, ChipOverlay& overlayToUse) : bay (bayToUse), overlay (overlayToUse)
    {
        setTooltip ("Spare chips. Drag one into the drawer, or right-click");
    }

    juce::Rectangle<float> ChipTray::slot (int index) const
    {
        return { 16.0f + (float) index * 52.0f, 41.0f, 46.0f, 32.0f };
    }

    juce::Point<float> ChipTray::chipCentre (ChipKind model) const
    {
        return getBounds().toFloat().getTopLeft() + slot ((int) model).getCentre();
    }

    std::optional<ChipKind> ChipTray::modelAt (juce::Point<float> p) const
    {
        for (int i = 0; i < trayCount; ++i)
            if (trayChips[i].kind && slot (i).expanded (3.0f).contains (p))
                return trayChips[i].kind;

        return std::nullopt;
    }

    void ChipTray::mouseDown (const juce::MouseEvent& e)
    {
        pressed.reset();
        dragging = false;

        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu menu;
            menu.addSectionHeader ("Spare chips");

            for (int i = 0; i < trayCount; ++i)
                if (const auto kind = trayChips[i].kind)
                    menu.addItem ("Put the " + chipName (*kind) + " in the drawer", ! bay.isBusy(), bay.hasChip() && bay.seated() == *kind,
                                  [this, k = *kind] { bay.insert (k); });

            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
            return;
        }

        const auto model = modelAt (e.position);

        // Il chip che è nel cassetto non è nella spugna
        if (model && ! (bay.hasChip() && bay.seated() == *model) && ! bay.isBusy())
            pressed = model;
    }

    void ChipTray::mouseDrag (const juce::MouseEvent& e)
    {
        if (! pressed)
            return;

        const auto page = getBounds().toFloat().getTopLeft() + e.position;

        if (! dragging && e.getDistanceFromDragStart() > 4)
        {
            dragging = true;
            overlay.startDrag (*pressed, page);
            repaint();
        }

        if (dragging)
            overlay.moveDrag (page);
    }

    void ChipTray::mouseUp (const juce::MouseEvent& e)
    {
        if (! pressed)
            return;

        const auto model = *pressed;
        const auto page = getBounds().toFloat().getTopLeft() + e.position;
        pressed.reset();

        if (! dragging)
        {
            // Un clic semplice su un chip: va nel cassetto
            bay.insert (model);
            return;
        }

        dragging = false;
        overlay.endDrag();

        if (bay.getBounds().toFloat().contains (page))
            bay.insert (model, page);
        else
            overlay.fly (model, page, chipCentre (model), 220.0, [this] { repaint(); });

        repaint();
    }

    void ChipTray::paint (juce::Graphics& g)
    {
        // La spugna: grigio scuro con i buchini
        const auto area = juce::Rectangle<float> (10.0f, 28.0f, (float) getWidth() - 20.0f, 64.0f);

        if (foam.isNull())
        {
            foam = juce::Image (juce::Image::ARGB, (int) area.getWidth(), (int) area.getHeight(), true);
            juce::Graphics f (foam);
            f.fillAll (juce::Colour (0xff16141b));
            juce::Random random (3);

            for (int i = 0; i < 1400; ++i)
            {
                f.setColour (random.nextBool() ? juce::Colour (0xff0b0a0e) : juce::Colour (0xff24212b));
                const auto s = 0.8f + random.nextFloat() * 1.6f;
                f.fillEllipse (random.nextFloat() * area.getWidth(), random.nextFloat() * area.getHeight(), s, s);
            }
        }

        g.drawImageAt (foam, (int) area.getX(), (int) area.getY());
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (area, 2.0f, 1.0f);

        const auto away = overlay.inHand();

        for (int i = 0; i < trayCount; ++i)
        {
            const auto& chip = trayChips[i];
            const auto r = slot (i);
            const auto inBay = chip.kind && bay.hasChip() && bay.seated() == *chip.kind;
            const auto flying = chip.kind && away && *away == *chip.kind;

            if (inBay || flying || (pressed && dragging && chip.kind && *pressed == *chip.kind))
            {
                const auto dash = std::array<float, 2> { 3.0f, 3.0f };
                juce::Path outline;
                outline.addRoundedRectangle (r, 1.5f);
                juce::Path dashed;
                juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dash.data(), 2);
                g.setColour (magenta.withAlpha (0.8f));
                g.fillPath (dashed);

                if (inBay && ! flying)
                    ImplantDraw::text (g, "IN BAY", r.getCentreX(), r.getCentreY() + 4.0f, 9.0f, magenta, juce::Justification::centred, 0.0f);

                continue;
            }

            ImplantDraw::chip (g, r, chip.kind && isPaula (*chip.kind) ? 10 : (chip.kind && (isAy (*chip.kind) || isPokey (*chip.kind)) ? 9 : 7), chip.name, chip.sub, chip.kind.has_value());

            if (chip.phase != nullptr)
                ImplantDraw::text (g, chip.phase, r.getCentreX(), r.getBottom() + 17.0f, 9.0f, textDim, juce::Justification::centred, 0.06f);
        }
    }
}
