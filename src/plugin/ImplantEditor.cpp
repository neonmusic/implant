#include "ImplantEditor.h"

using namespace ImplantColours;

namespace
{
    juce::String utf8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

    constexpr float smallestScale = 0.5f, largestScale = 2.0f;

    // Le misure pronte del tasto destro (rimpicciolita o ingrandita, stesso aspetto)
    constexpr std::array<std::pair<const char*, float>, 3> windowSizes {{ { "Small", 0.75f }, { "Normal", 1.0f }, { "Large", 1.25f } }};

    using ImplantUi::ChipKind;

    ImplantProcessor::Family familyOf (ImplantProcessor& p)
    {
        return (ImplantProcessor::Family) juce::jlimit (0, 3, (int) std::lround (p.parameters.getRawParameterValue ("chip")->load()));
    }

    bool playsAy (ImplantProcessor& p) { return familyOf (p) == ImplantProcessor::Family::ay; }
    bool playsPaula (ImplantProcessor& p) { return familyOf (p) == ImplantProcessor::Family::paula; }
    bool playsPokey (ImplantProcessor& p) { return familyOf (p) == ImplantProcessor::Family::pokey; }

    // Le voci di POKEY per chip nel layout di adesso
    int pokeyVoicesOf (ImplantProcessor& p)
    {
        const auto layout = (int) std::lround (p.parameters.getRawParameterValue ("pk_layout")->load());
        return layout == 0 ? 4 : (layout == 2 ? 3 : 2);
    }

    void setPlain (ImplantProcessor& p, const char* id, float value)
    {
        auto* param = p.parameters.getParameter (id);
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (value));
        param->endChangeGesture();
    }

    // Il nome corto del chip, per la barra in alto
    juce::String shortName (ChipKind kind)
    {
        switch (kind)
        {
            case ChipKind::sid8580: return "SID 8580";
            case ChipKind::sid6581: return "SID 6581";
            case ChipKind::ay8910:  return "AY-3-8910";
            case ChipKind::ym2149:  return "YM2149";
            case ChipKind::paula:   return "PAULA";
            case ChipKind::pokey:   return "POKEY";
        }

        return {};
    }

    const juce::StringArray& machines()
    {
        static const juce::StringArray names { "SPECTRUM 128", "AMSTRAD CPC", "MSX", "ATARI ST" };
        return names;
    }
}

// ---------------- La barra in alto (come quella di Aether) ----------------

class ImplantEditor::Header final : public juce::Component
{
public:
    // Un tasto piatto come quelli di Aether: acceso col filo viola (o magenta)
    class FlatButton final : public juce::Button
    {
    public:
        // accent: uno dei colori della skin (segue la skin)
        FlatButton (const juce::String& name, const juce::Colour& accentToUse) : juce::Button (name), accent (&accentToUse) {}

        void paintButton (juce::Graphics& g, bool highlighted, bool) override
        {
            const auto on = getToggleState();
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (raised);
            g.fillRect (r);

            if (on)
            {
                g.setColour (accent->withAlpha (0.1f));
                g.fillRect (r);
            }

            g.setColour (on ? *accent : (highlighted ? line.brighter (0.4f) : line));
            g.drawRect (r, 1.0f);
            g.setColour (on ? juce::Colour (0xffece2ff) : textDim);
            g.setFont (ImplantDraw::font (14.5f));
            g.drawText (getButtonText(), r, juce::Justification::centred, false);
        }

    private:
        const juce::Colour* accent;
    };

    // I tasti piccoli del riquadro della patch: il preset prima, quello dopo, Generate (un dado)
    class Glyph final : public juce::Button
    {
    public:
        enum class Kind { previous, next, generate };

        explicit Glyph (Kind k) : juce::Button ({}), kind (k) {}

        void paintButton (juce::Graphics& g, bool highlighted, bool down) override
        {
            const auto r = getLocalBounds().toFloat();
            const auto colour = down ? juce::Colours::white : (highlighted ? violetLight : violet.withAlpha (0.85f));

            if (highlighted)
            {
                g.setColour (violet.withAlpha (0.12f));
                g.fillRect (r.reduced (1.0f));
            }

            g.setColour (colour);
            const auto c = r.getCentre();

            if (kind == Kind::generate)
            {
                // Il dado: cinque punti
                const auto box = juce::Rectangle<float> (12.0f, 12.0f).withCentre (c);
                g.drawRoundedRectangle (box, 2.0f, 1.2f);

                for (const auto& [dx, dy] : std::array<std::pair<float, float>, 5> {{ { -3.0f, -3.0f }, { 3.0f, -3.0f }, { 0.0f, 0.0f }, { -3.0f, 3.0f }, { 3.0f, 3.0f } }})
                    g.fillEllipse (c.x + dx - 1.1f, c.y + dy - 1.1f, 2.2f, 2.2f);

                return;
            }

            const auto dir = kind == Kind::next ? 1.0f : -1.0f;
            juce::Path arrow;
            arrow.addTriangle (c.x - 3.5f * dir, c.y - 5.0f, c.x - 3.5f * dir, c.y + 5.0f, c.x + 4.0f * dir, c.y);
            g.fillPath (arrow);
        }

    private:
        Kind kind;
    };

    // Quello che fanno il riquadro della patch e i suoi tasti (lo decide la finestra)
    struct PresetActions
    {
        std::function<void (juce::Component*)> menu;
        std::function<void (int)> step;
        std::function<void()> generate;
    };

    Header (ImplantProcessor& p, std::function<void (ChipKind)> insertChip, std::function<void (juce::PopupMenu&)> commonItems, PresetActions actions)
        : processor (p), insert (std::move (insertChip)), addCommon (std::move (commonItems)), presets (std::move (actions))
    {
        for (auto* b : { &mono, &layer, &voice, &chips, &m8580, &m6581, &pal, &ntsc, &machine, &authentic, &hardRestart, &safe })
            addAndMakeVisible (*b);

        for (auto* g : { &previousPreset, &nextPreset, &generatePreset })
            addAndMakeVisible (*g);

        previousPreset.setBounds (370, 16, 20, 24);
        nextPreset.setBounds (390, 16, 20, 24);
        generatePreset.setBounds (411, 16, 22, 24);
        previousPreset.setTooltip ("The previous preset (right-click anywhere: Presets)");
        nextPreset.setTooltip ("The next preset");
        generatePreset.setTooltip ("Generate: a new sound for the chip in the drawer, in the same category");
        previousPreset.onClick = [this] { presets.step (-1); };
        nextPreset.onClick = [this] { presets.step (1); };
        generatePreset.onClick = [this] { presets.generate(); };

        mono.setBounds (446, 14, 60, 28);
        layer.setBounds (505, 14, 60, 28);
        voice.setBounds (564, 14, 60, 28);
        chips.setBounds (634, 14, 82, 28);
        m8580.setBounds (728, 14, 54, 28);
        m6581.setBounds (781, 14, 54, 28);
        pal.setBounds (848, 14, 54, 28);
        ntsc.setBounds (901, 14, 54, 28);
        machine.setBounds (848, 14, 107, 28);
        authentic.setBounds (966, 14, 124, 28);
        hardRestart.setBounds (1096, 14, 112, 28);
        safe.setBounds (1214, 14, 112, 28);

        // Come suonano le note, e quanti chip
        auto setPlayMode = [this] (int mode)
        {
            auto* param = processor.parameters.getParameter ("play_mode");
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 ((float) mode));
            param->endChangeGesture();
            refresh();
        };

        mono.onClick = [setPlayMode] { setPlayMode (0); };
        layer.onClick = [setPlayMode] { setPlayMode (1); };
        voice.onClick = [setPlayMode] { setPlayMode (2); };
        mono.setTooltip ("One note at a time: the three voices together, on one chip");
        layer.setTooltip ("Each note takes a whole chip, with its three voices layered");
        voice.setTooltip ("Each note takes one voice (three notes per chip, four with Paula, POKEY as its layout says), with the settings of its column");
        chips.setTooltip ("How many chips play (more chips, more notes, more work for the computer)");
        chips.onClick = [this]
        {
            juce::PopupMenu menu;
            menu.addSectionHeader ("Chips");
            const auto current = (int) processor.parameters.getRawParameterValue ("chips")->load();
            const auto perChip = playsPaula (processor) ? 4 : (playsPokey (processor) ? pokeyVoicesOf (processor) : 3);

            for (int n = 1; n <= SidBank::maxChips; ++n)
                menu.addItem (juce::String (n) + (n == 1 ? " chip" : " chips") + "  (" + juce::String (n) + " notes in Layer, " + juce::String (n * perChip)
                                  + " in Voice)", true, n == current, [this, n]
                              {
                                  auto* param = processor.parameters.getParameter ("chips");
                                  param->beginChangeGesture();
                                  param->setValueNotifyingHost (param->convertTo0to1 ((float) n));
                                  param->endChangeGesture();
                                  refresh();
                              });

            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&chips));
        };

        // I due modelli del chip nel cassettino: 8580 / 6581 col SID, AY / YM con l'AY; con Paula la macchina, A500 / A1200;
        // POKEY ha un modello solo: lì i due tasti sono il clock delle voci a 8 bit, 64 / 15 kHz
        m8580.onClick = [this]
        {
            if (playsPaula (processor))      setPlain (processor, "pa_model", 0.0f);
            else if (playsPokey (processor)) setPlain (processor, "pk_base", 0.0f);
            else                             insert (playsAy (processor) ? ChipKind::ay8910 : ChipKind::sid8580);
            refresh();
        };
        m6581.onClick = [this]
        {
            if (playsPaula (processor))      setPlain (processor, "pa_model", 1.0f);
            else if (playsPokey (processor)) setPlain (processor, "pk_base", 1.0f);
            else                             insert (playsAy (processor) ? ChipKind::ym2149 : ChipKind::sid6581);
            refresh();
        };

        // La macchina dell'AY (il suo clock)
        machine.onClick = [this]
        {
            juce::PopupMenu menu;
            menu.addSectionHeader ("The AY's machine (its clock)");
            const auto current = (int) processor.parameters.getRawParameterValue ("ay_clock")->load();
            const char* clocks[] { "1.7734 MHz", "1 MHz", "1.7898 MHz", "2 MHz" };

            for (int i = 0; i < machines().size(); ++i)
                menu.addItem (machines()[i] + "  (" + clocks[i] + ")", true, i == current, [this, i]
                {
                    auto* param = processor.parameters.getParameter ("ay_clock");
                    param->beginChangeGesture();
                    param->setValueNotifyingHost (param->convertTo0to1 ((float) i));
                    param->endChangeGesture();
                    refresh();
                });

            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&machine));
        };

        auto setClock = [this] (bool isNtsc)
        {
            auto* param = processor.parameters.getParameter (playsPaula (processor) ? "pa_clock" : (playsPokey (processor) ? "pk_clock" : "clock"));
            param->beginChangeGesture();
            param->setValueNotifyingHost (isNtsc ? 1.0f : 0.0f);
            param->endChangeGesture();
            refresh();
        };

        pal.onClick = [setClock] { setClock (false); };
        ntsc.onClick = [setClock] { setClock (true); };

        authentic.setClickingTogglesState (true);
        hardRestart.setClickingTogglesState (true);
        safe.setClickingTogglesState (true);
        hardRestart.setTooltip ("Like C64 music players: each note closes its voice's envelope 40 ms before it plays, so the real "
                                "chip's envelope bug can't make it late. Adds 40 ms of delay (the DAW makes up for it)");
        authentic.setTooltip ("The real chip's envelope, with its delays and jumps");
        safe.setTooltip ("Keeps loud peaks under -1 dB at the plugin's output, without touching the chip");
        authenticAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.parameters, "authentic_adsr", authentic);
        safeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.parameters, "safe_output", safe);
        hardRestartAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.parameters, "hard_restart", hardRestart);
        refresh();
    }

    void refresh()
    {
        const auto kind = ImplantUi::kindIn (processor);
        const auto ay = ImplantUi::isAy (kind), paula = ImplantUi::isPaula (kind), pokey = ImplantUi::isPokey (kind);
        const auto a1200 = processor.parameters.getRawParameterValue ("pa_model")->load() > 0.5f;
        const auto slow = processor.parameters.getRawParameterValue ("pk_base")->load() > 0.5f;
        const auto second = kind == ChipKind::sid6581 || kind == ChipKind::ym2149 || (paula && a1200) || (pokey && slow);
        const auto isNtsc = processor.parameters.getRawParameterValue (paula ? "pa_clock" : (pokey ? "pk_clock" : "clock"))->load() > 0.5f;

        // Il nome del preset: cambiato, o toccato dopo (l'asterisco; si controlla tre volte al secondo)
        const auto edited = (++editedCheck % 10 == 0) ? processor.presetEdited() : shownEdited;

        if (kind != shownKind || processor.presetVersion() != shownPreset || edited != shownEdited)
        {
            shownKind = kind;
            shownPreset = processor.presetVersion();
            shownEdited = edited;
            repaint (236, 14, 200, 28);
        }

        // Col SID: 8580 / 6581, PAL / NTSC, Authentic ADSR, Hard restart. Con l'AY: AY / YM e la macchina. Con Paula:
        // A500 / A1200 e PAL / NTSC (Authentic ADSR e Hard restart valgono solo per il SID)
        m8580.setButtonText (pokey ? "64 KHZ" : (paula ? "A500" : (ay ? "AY" : "8580")));
        m6581.setButtonText (pokey ? "15 KHZ" : (paula ? "A1200" : (ay ? "YM" : "6581")));
        m8580.setTooltip (pokey ? "The 8-bit voices count at 64 kHz: notes from about 125 Hz up"
                                : (paula ? "Amiga 500: the board's soft 4.4 kHz filter" : (ay ? "Put the AY-3-8910 in the drawer (ZX Spectrum 128, CPC, MSX)" : "Put the SID 8580 in the drawer")));
        m6581.setTooltip (pokey ? "The 8-bit voices count at 15 kHz: lower notes, coarser steps"
                                : (paula ? "Amiga 1200: the board's filter at 34 kHz, bright" : (ay ? "Put the YM2149 in the drawer (Atari ST)" : "Put the SID 6581 in the drawer")));
        pal.setTooltip (pokey ? "European Atari: 1773447 Hz, 50 frames a second"
                              : (paula ? "European Amiga: 3546895 Hz, 50 frames a second" : "European C64 clock: 985248 Hz"));
        ntsc.setTooltip (pokey ? "American Atari: 1789773 Hz, 60 frames a second"
                               : (paula ? "American Amiga: 3579545 Hz, 60 frames a second" : "American C64 clock: 1022727 Hz"));
        pal.setVisible (! ay);
        ntsc.setVisible (! ay);
        machine.setVisible (ay);
        machine.setButtonText (machines()[juce::jlimit (0, 3, (int) processor.parameters.getRawParameterValue ("ay_clock")->load())]);
        machine.setToggleState (true, juce::dontSendNotification);
        const auto sid = ! ay && ! paula && ! pokey;
        authentic.setEnabled (sid);
        hardRestart.setEnabled (sid);
        authentic.setAlpha (sid ? 1.0f : 0.35f);
        hardRestart.setAlpha (sid ? 1.0f : 0.35f);

        const auto mode = (int) processor.parameters.getRawParameterValue ("play_mode")->load();
        const auto count = (int) processor.parameters.getRawParameterValue ("chips")->load();
        mono.setToggleState (mode == 0, juce::dontSendNotification);
        layer.setToggleState (mode == 1, juce::dontSendNotification);
        voice.setToggleState (mode == 2, juce::dontSendNotification);
        chips.setButtonText (juce::String (count) + (count == 1 ? " CHIP" : " CHIPS"));
        chips.setToggleState (mode != 0, juce::dontSendNotification);
        m8580.setToggleState (! second, juce::dontSendNotification);
        m6581.setToggleState (second, juce::dontSendNotification);
        pal.setToggleState (! isNtsc, juce::dontSendNotification);
        ntsc.setToggleState (isNtsc, juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (background);
        juce::ColourGradient topVeil (veil, (float) getWidth() * 0.5f, -120.0f, background.withAlpha (0.0f), (float) getWidth() * 0.5f, 300.0f, true);
        g.setGradientFill (topVeil);
        g.fillRect (getLocalBounds());
        g.setColour (line);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

        // Il sole di Sol DAW
        static constexpr float heights[] { 18.7f, 41.3f, 39.3f, 55.6f, 50.2f, 58.4f, 56.7f, 54.3f, 57.8f, 45.5f, 50.2f, 31.4f, 25.0f };

        for (int i = 0; i < 13; ++i)
        {
            const auto colour = juce::Colour (0xffff5a60).interpolatedWith (violet, (float) i / 12.0f);
            const auto h = heights[i] * 0.38f;
            const auto bar = juce::Rectangle<float> (18.0f + (float) i * 3.4f, 40.0f - h, 2.2f, h);
            g.setColour (colour.withAlpha (0.3f));
            g.fillRect (bar.expanded (1.0f));
            g.setColour (colour);
            g.fillRect (bar);
        }

        // Il nome, sottile e spaziato, dal rosso al viola
        g.setGradientFill (juce::ColourGradient::horizontal (juce::Colour (0xffff8a8f), 74.0f, magenta, 74.0f + 150.0f));
        g.setFont (ImplantDraw::font (19.0f).withExtraKerningFactor (0.42f));
        g.drawText ("IMPLANT", juce::Rectangle<float> (74.0f, 14.0f, 160.0f, 28.0f), juce::Justification::centredLeft, false);

        // La patch
        const auto box = juce::Rectangle<float> (236.0f, 14.0f, 200.0f, 28.0f);
        g.setColour (juce::Colour (0xff0c0a14));
        g.fillRect (box);
        g.setColour (line);
        g.drawRect (box, 1.0f);
        // Sopra: da dove viene (il chip e la categoria); sotto: il nome, con l'asterisco se è stato toccato
        const auto& preset = processor.loadedPreset();
        using Source = ImplantPresets::Source;
        const auto dot = utf8 (" \xc2\xb7 ");
        juce::String where = "PATCH", name = preset.name;

        if (preset.source == Source::init)
            name = "Init" + dot + shortName (ImplantUi::kindIn (processor));
        else if (preset.source == Source::factory)
            where = preset.chip + dot + preset.category;
        else
            where = (preset.source == Source::mine ? "MINE" : "GENERATED") + dot + preset.chip + (preset.category.isNotEmpty() ? " " + preset.category : juce::String());

        ImplantDraw::text (g, where.toUpperCase(), 248.0f, 25.0f, 9.5f, violet, juce::Justification::left, 0.22f);
        g.setColour (text);
        g.setFont (ImplantDraw::font (15.0f));
        g.drawText (name + (shownEdited ? " *" : ""), juce::Rectangle<float> (248.0f, 27.0f, 120.0f, 14.0f), juce::Justification::centredLeft, true);

    }

    // Il riquadro della patch: il menu dei preset. Il tasto destro ovunque sulla barra: il menu di sempre (anche lì i preset)
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (juce::Rectangle<float> (236.0f, 14.0f, 200.0f, 28.0f).contains (e.position) && ! e.mods.isPopupMenu())
        {
            presets.menu (this);
            return;
        }

        if (e.mods.isPopupMenu() || juce::Rectangle<float> (236.0f, 14.0f, 200.0f, 28.0f).contains (e.position))
        {
            juce::PopupMenu menu;
            addCommon (menu);
            menu.showMenuAsync (juce::PopupMenu::Options());
        }
    }

private:
    ImplantProcessor& processor;
    std::function<void (ChipKind)> insert;
    std::function<void (juce::PopupMenu&)> addCommon;
    PresetActions presets;
    Glyph previousPreset { Glyph::Kind::previous }, nextPreset { Glyph::Kind::next }, generatePreset { Glyph::Kind::generate };
    int shownPreset = -1, editedCheck = 0;
    bool shownEdited = false;
    FlatButton mono { "MONO", violet }, layer { "LAYER", violet }, voice { "VOICE", violet }, chips { "4 CHIPS", magenta };
    FlatButton m8580 { "8580", violet }, m6581 { "6581", violet }, pal { "PAL", violet }, ntsc { "NTSC", violet }, machine { "SPECTRUM 128", violet };
    FlatButton authentic { "Authentic ADSR", violet }, hardRestart { "Hard restart", violet }, safe { "Safe Output", magenta };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> authenticAttachment, hardRestartAttachment, safeAttachment;
    ChipKind shownKind = ChipKind::sid8580;
};

// ---------------- Il pannello di metallo (tutto quello che sta fermo) ----------------

class ImplantEditor::Faceplate final : public juce::Component
{
public:
    explicit Faceplate (std::function<void (juce::PopupMenu&)> commonItems) : addCommon (std::move (commonItems))
    {
        setBufferedToImage (true);
        setOpaque (true);
    }

    void paint (juce::Graphics& g) override
    {
        using ImplantDraw::screw;
        g.fillAll (background);

        const auto face = juce::Rectangle<float> (12.0f, 68.0f, (float) pageWidth - 24.0f, (float) pageHeight - 80.0f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.fillRoundedRectangle (face.translated (0.0f, 4.0f).expanded (2.0f), 5.0f);
        juce::ColourGradient metal (faceTop, 0.0f, face.getY(), faceBottom, 0.0f, face.getBottom(), false);
        metal.addColour (0.5, faceMiddle);
        g.setGradientFill (metal);
        g.fillRoundedRectangle (face, 4.0f);

        // Neon Dusk: un tramonto che sale dal basso
        if (! glow.isTransparent())
        {
            juce::ColourGradient sunset (glow.withAlpha (0.35f), face.getCentreX(), face.getBottom() + 120.0f, glow.withAlpha (0.0f),
                                         face.getCentreX(), face.getBottom() - 560.0f, true);
            g.setGradientFill (sunset);
            g.fillRoundedRectangle (face, 4.0f);
        }

        if (brushed.isNull())
            brushed = ImplantDraw::brushedMetal ((int) face.getWidth(), (int) face.getHeight());

        g.drawImageAt (brushed, (int) face.getX(), (int) face.getY());
        g.setColour (line);
        g.drawRoundedRectangle (face, 4.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.fillRect (face.getX() + 1.0f, face.getY() + 1.0f, face.getWidth() - 2.0f, 1.5f);

        // Le viti del pannello
        for (const auto x : { face.getX() + 14.0f, face.getX() + 280.0f, face.getCentreX(), face.getRight() - 280.0f, face.getRight() - 14.0f })
        {
            if (std::abs (x - 52.0f) > 30.0f)
                screw (g, x, face.getY() + 13.0f, 7.0f, x * 0.37f);

            screw (g, x, face.getBottom() - 13.0f, 7.0f, x * 0.61f);
        }

        for (const auto y : { face.getY() + face.getHeight() / 3.0f, face.getY() + face.getHeight() * 2.0f / 3.0f })
        {
            screw (g, face.getX() + 12.0f, y, 6.5f, y);
            screw (g, face.getRight() - 12.0f, y, 6.5f, y * 1.3f);
        }

        // Il LED dell'accensione
        ImplantDraw::led (g, 52.0f, 81.0f, violet, 1.0f);
        ImplantDraw::text (g, "POWER", 64.0f, 85.0f, 10.0f, text, juce::Justification::left, 0.14f);

        // Le sezioni: nelle skin coi metalli chiari, piastre appena più scure con l'ombra e un filo di luce sotto
        if (sectionShade > 0.0f)
        {
            for (const auto& r : { juce::Rectangle<float> (34.0f, 92.0f, 486.0f, 742.0f), juce::Rectangle<float> (536.0f, 92.0f, 340.0f, 222.0f),
                                   juce::Rectangle<float> (536.0f, 390.0f, 340.0f, 176.0f), juce::Rectangle<float> (536.0f, 574.0f, 340.0f, 118.0f),
                                   juce::Rectangle<float> (536.0f, 702.0f, 340.0f, 104.0f), juce::Rectangle<float> (892.0f, 92.0f, 444.0f, 742.0f) })
            {
                g.setColour (juce::Colours::black.withAlpha (0.3f));
                g.fillRect (r.translated (2.0f, 3.0f));
                juce::ColourGradient inset (juce::Colours::black.withAlpha (sectionShade * 0.6f), 0.0f, r.getY(), juce::Colours::black.withAlpha (sectionShade * 1.4f),
                                            0.0f, r.getBottom(), false);
                g.setGradientFill (inset);
                g.fillRect (r);
                g.setColour (juce::Colours::white.withAlpha (0.08f));
                g.drawHorizontalLine ((int) r.getBottom() + 1, r.getX(), r.getRight());
            }
        }

        const auto family = shows ? shows() : Family::sid;
        ImplantDraw::hud (g, { 34.0f, 92.0f, 486.0f, 742.0f }, family == Family::sid || family == Family::pokey ? "VOICES" : "CHANNELS");
        ImplantDraw::hud (g, { 536.0f, 92.0f, 340.0f, 222.0f }, "CHIP BAY");
        ImplantDraw::hud (g, { 536.0f, 390.0f, 340.0f, 176.0f }, family == Family::pokey ? "POKEY CHIP"
                                                                 : (family == Family::paula ? "PAULA CHIP" : (family == Family::ay ? "AY CHIP" : "CHIP FILTER")));
        ImplantDraw::hud (g, { 536.0f, 574.0f, 340.0f, 118.0f });
        ImplantDraw::hud (g, { 536.0f, 702.0f, 340.0f, 104.0f }, "CHIPS");
        ImplantDraw::hud (g, { 892.0f, 92.0f, 444.0f, 742.0f }); // il titolo: le linguette PATCHBAY e PLAYER

        // Fra le voci, i fili (con Paula e POKEY le schede hanno il loro bordo)
        g.setColour (lineSoft);

        if (family != Family::paula && family != Family::pokey)
            for (int v = 1; v < 3; ++v)
                g.drawVerticalLine (44 + v * 159 - 4, 126.0f, 820.0f);

        for (const auto& [x, y] : { std::pair { 502.0f, 110.0f }, std::pair { 52.0f, 816.0f }, std::pair { 502.0f, 816.0f },
                                    std::pair { 1318.0f, 110.0f }, std::pair { 910.0f, 816.0f }, std::pair { 1318.0f, 816.0f } })
            screw (g, x, y, 5.0f, x + y);

        for (const auto& [x, y] : { std::pair { 541.0f, 579.0f }, std::pair { 871.0f, 579.0f }, std::pair { 541.0f, 687.0f }, std::pair { 871.0f, 687.0f } })
            screw (g, x, y, 3.4f, x * 0.3f + y);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
            return;

        juce::PopupMenu menu;
        addCommon (menu);
        menu.showMenuAsync (juce::PopupMenu::Options());
    }

    using Family = ImplantProcessor::Family;
    std::function<Family()> shows; // con l'AY, Paula e POKEY i titoli cambiano

    // La skin è cambiata: la grana si rifà coi nuovi colori
    void skinChanged()
    {
        brushed = {};
        repaint();
    }

private:
    std::function<void (juce::PopupMenu&)> addCommon;
    juce::Image brushed;
};

// ---------------- La finestra ----------------

ImplantEditor::ImplantEditor (ImplantProcessor& p)
    : AudioProcessorEditor (p), processor (p),
      bay (p, overlay), tray (bay, overlay), lcd (p), chipFilter (p), scope (p), patchPanel (p),
      chipLight (magenta, [this] { return bay.chipLight(); }, "CHIP"),
      gateLight (violet, [this] { return processor.gateLight.load() ? 1.0f : 0.0f; }),
      lfoLight (violet, [this] { return 0.5f + 0.5f * processor.lfoLight.load(); }),
      safeLight (red, [this] { return processor.safeLight.load() ? 1.0f : 0.0f; }, "SAFE", true)
{
    ImplantSkins::loadSaved();
    look.applySkin();
    setLookAndFeel (&look);
    ImplantSkins::changes().addChangeListener (this);
    auto common = [this] (juce::PopupMenu& menu) { addCommonItems (menu); };

    faceplate = std::make_unique<Faceplate> (common);
    faceplate->shows = [this] { return shownFamily; };
    header = std::make_unique<Header> (p, [this] (ChipKind kind) { bay.insert (kind); }, common,
                                       Header::PresetActions { [this] (juce::Component* target) { showPresetMenu (target); },
                                                               [this] (int direction) { stepPreset (direction); },
                                                               [this] { generate ({}); } });

    page.setBounds (0, 0, pageWidth, pageHeight);
    faceplate->setBounds (page.getLocalBounds());
    page.addAndMakeVisible (*faceplate);
    header->setBounds (0, 0, pageWidth, 56);
    page.addAndMakeVisible (*header);

    for (int v = 0; v < 3; ++v)
    {
        auto* strip = voices.add (new ImplantUi::VoiceStrip (p, v));
        strip->setBounds (44 + v * 159, 92, 152, 742);
        page.addAndMakeVisible (strip);

        auto* ayStrip = ayVoices.add (new ImplantUi::AyVoiceStrip (p, v));
        ayStrip->setBounds (44 + v * 159, 92, 152, 742);
        page.addChildComponent (ayStrip);
    }

    // Paula: quattro schede, due per riga (A B sopra, C D sotto)
    for (int c = 0; c < 4; ++c)
    {
        auto* card = paulaChannels.add (new ImplantUi::PaulaChannel (p, c));
        card->setBounds (42 + (c % 2) * 240, 118 + (c / 2) * 360, 236, 354);
        card->addCommonItems = common;
        page.addChildComponent (card);
    }

    // POKEY: quattro schede come Paula (le voci 1 2 sopra, 3 4 sotto)
    for (int v = 0; v < 4; ++v)
    {
        auto* card = pokeyVoices.add (new ImplantUi::PokeyVoice (p, v));
        card->setBounds (42 + (v % 2) * 240, 118 + (v / 2) * 360, 236, 354);
        card->addCommonItems = common;
        page.addChildComponent (card);
    }

    bay.setBounds (536, 92, 340, 222);
    lcd.setBounds (536, 322, 340, 58);
    chipFilter.setBounds (536, 390, 340, 176);
    ayPanel.setBounds (536, 390, 340, 176);
    page.addChildComponent (ayPanel);
    paulaPanel.setBounds (536, 390, 340, 176);
    page.addChildComponent (paulaPanel);
    pokeyPanel.setBounds (536, 390, 340, 176);
    pokeyPanel.addCommonItems = common;
    page.addChildComponent (pokeyPanel);
    scope.setBounds (546, 584, 320, 98);
    tray.setBounds (536, 702, 340, 104);
    patchPanel.setBounds (892, 92, 444, 742);
    patchPanel.addCommonItems = common;
    playerPanel.setBounds (892, 92, 444, 742);
    playerPanel.addCommonItems = common;
    page.addChildComponent (playerPanel);
    pageTabs.setBounds (892, 92, 360, 38);
    pageTabs.onChange = [this] (bool player)
    {
        processor.showsPlayerPage = player;
        patchPanel.setVisible (! player);
        playerPanel.setVisible (player);

        // I LED che stanno sulla patchbay
        for (auto* light : { &gateLight, &lfoLight, &safeLight })
            light->setVisible (! player);
    };

    for (auto* c : std::initializer_list<juce::Component*> { &bay, &lcd, &chipFilter, &scope, &tray, &patchPanel })
        page.addAndMakeVisible (c);

    page.addAndMakeVisible (pageTabs);

    bay.trayPositionOf = [this] (ChipKind kind) { return tray.chipCentre (kind); };
    bay.onChange = [this] { tray.repaint(); chipLight.refresh(); };

    // I LED: CHIP sul cassettino, GATE vicino alla tastiera, LFO sull'LFO, SAFE accanto all'uscita
    chipLight.setBounds (802, 90, 80, 36);
    const auto gate = patchPanel.getPosition().toFloat() + patchPanel.jackPosition (Patchbay::keys, 0, true);
    gateLight.setBounds ((int) gate.x + 34 - 18, (int) gate.y - 19 - 18, 36, 36);
    lfoLight.setBounds (1006 - 18, 350 - 18, 36, 36);
    safeLight.setBounds (1126 - 30, 382 - 18, 60, 46);
    gateLight.setTooltip ("A key is down");
    lfoLight.setTooltip ("The LFO of the patchbay");
    safeLight.setTooltip ("Safe Output is keeping a loud peak down");
    chipLight.setTooltip ("A chip is in the drawer");

    for (auto* light : { &chipLight, &gateLight, &lfoLight, &safeLight })
        page.addAndMakeVisible (light);

    overlay.setBounds (page.getLocalBounds());
    page.addAndMakeVisible (overlay);
    addAndMakeVisible (page);

    // La misura: quella dell'ultima volta, o quella normale rimpicciolita se lo schermo è piccolo. Si allarga
    // trascinando l'angolo, sempre con lo stesso aspetto
    setResizable (true, true);
    setResizeLimits ((int) (pageWidth * smallestScale), (int) (pageHeight * smallestScale), (int) (pageWidth * largestScale), (int) (pageHeight * largestScale));

    if (auto* limits = getConstrainer())
        limits->setFixedAspectRatio ((double) pageWidth / (double) pageHeight);

    showChip (familyOf (processor));
    const auto saved = processor.editorSize;
    const auto size = saved.x > 0 ? saved : fitToScreen();
    setSize (size.x, size.y);
    pageTabs.setPlayer (processor.showsPlayerPage);
    startTimerHz (30);
}

ImplantEditor::~ImplantEditor()
{
    ImplantSkins::changes().removeChangeListener (this);
    setLookAndFeel (nullptr);
}

// Cambiata la skin (da questa finestra o da un'altra di IMPLANT): tutto si ridisegna coi colori nuovi
void ImplantEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    look.applySkin();
    faceplate->skinChanged();
    std::function<void (juce::Component&)> repaintAll = [&repaintAll] (juce::Component& c)
    {
        c.repaint();

        for (auto* child : c.getChildren())
            repaintAll (*child);
    };

    repaintAll (page);
}

juce::Point<int> ImplantEditor::fitToScreen() const
{
    // Lo spazio libero dello schermo, meno la barra del titolo e quella di Sol DAW sopra il plugin
    const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();

    if (display == nullptr)
        return { pageWidth, pageHeight };

    const auto room = display->userBounds;
    const auto scale = juce::jlimit (smallestScale, 1.0f, std::min ((float) room.getWidth() * 0.92f / (float) pageWidth,
                                                                    ((float) room.getHeight() - 90.0f) / (float) pageHeight));
    return { (int) ((float) pageWidth * scale), (int) ((float) pageHeight * scale) };
}

// Col SID le sue voci e il suo filtro; con l'AY i canali A, B, C e il pannello AY CHIP; con Paula le quattro schede e
// il pannello PAULA CHIP; con POKEY le sue quattro schede e il pannello POKEY CHIP
void ImplantEditor::showChip (Family family)
{
    shownFamily = family;

    for (auto* v : voices)
        v->setVisible (family == Family::sid);

    for (auto* v : ayVoices)
        v->setVisible (family == Family::ay);

    for (auto* c : paulaChannels)
        c->setVisible (family == Family::paula);

    for (auto* c : pokeyVoices)
        c->setVisible (family == Family::pokey);

    playerPanel.showFamily (family);
    chipFilter.setVisible (family == Family::sid);
    ayPanel.setVisible (family == Family::ay);
    paulaPanel.setVisible (family == Family::paula);
    pokeyPanel.setVisible (family == Family::pokey);
    faceplate->repaint();
    header->refresh();
}

void ImplantEditor::resized()
{
    const auto scale = (float) getWidth() / (float) pageWidth;
    page.setTransform (juce::AffineTransform::scale (scale));
    processor.editorSize = { getWidth(), getHeight() };
}

void ImplantEditor::timerCallback()
{
    header->refresh();
    lcd.refresh();

    for (auto* v : voices)
        if (v->isVisible())
            v->refresh();

    for (auto* v : ayVoices)
        if (v->isVisible())
            v->refresh();

    for (auto* c : paulaChannels)
        if (c->isVisible())
            c->refresh();

    for (auto* c : pokeyVoices)
        if (c->isVisible())
            c->refresh();

    ayPanel.refresh();
    paulaPanel.refresh();
    pokeyPanel.refresh();

    scope.refresh();
    chipFilter.refresh();

    for (auto* light : { &chipLight, &gateLight, &lfoLight, &safeLight })
        light->refresh();

    // Il modello cambiato da fuori (automazione, una patch caricata): il chip giusto va nel cassetto
    if (! bay.isBusy() && bay.seated() != ImplantUi::kindIn (processor))
        bay.insert (ImplantUi::kindIn (processor));

    // SID, AY, Paula o POKEY: le voci e il pannello centrale cambiano col chip (quando si siede nello zoccolo)
    if (familyOf (processor) != shownFamily)
        showChip (familyOf (processor));
}

void ImplantEditor::addCommonItems (juce::PopupMenu& menu)
{
    juce::PopupMenu presets;
    addPresetItems (presets);
    menu.addSubMenu ("Presets", presets);
    menu.addItem ("Reset everything to Init", [this] { resetToInit(); });
    menu.addItem (pageTabs.showsPlayer() ? "Show the patchbay" : "Show the player tricks (arpeggio, vibrato, slide...)",
                  [this] { pageTabs.setPlayer (! pageTabs.showsPlayer()); });
    menu.addSeparator();

    juce::PopupMenu skins;
    const auto& all = ImplantSkins::all();

    for (size_t i = 0; i < all.size(); ++i)
        skins.addItem (juce::String (all[i].name) + "  -  " + all[i].description, true, (int) i == ImplantSkins::current(),
                       [i] { ImplantSkins::apply ((int) i); });

    menu.addSubMenu ("Skin", skins);

    juce::PopupMenu sizes;
    sizes.addItem ("Fit the screen", [this] { const auto size = fitToScreen(); setSize (size.x, size.y); });
    sizes.addSeparator();

    for (const auto& [name, scale] : windowSizes)
    {
        const auto width = (int) ((float) pageWidth * scale), height = (int) ((float) pageHeight * scale);
        sizes.addItem (juce::String (name) + "  (" + juce::String (width) + " x " + juce::String (height) + ")", true,
                       getWidth() == width, [this, width, height] { setSize (width, height); });
    }

    sizes.addSeparator();
    sizes.addItem ("Or drag the window's corner", false, false, nullptr);
    menu.addSubMenu ("Window size", sizes);
}

void ImplantEditor::resetToInit()
{
    // Anche quello che i preset non toccano (Safe Output, pitch bend, Hard restart)
    for (auto* param : processor.getParameters())
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->getDefaultValue());
        param->endChangeGesture();
    }

    processor.applyPreset (ImplantPresets::init ("SID"));
    patchPanel.repaint();
}

// ---------------- I preset ----------------

void ImplantEditor::addPresetItems (juce::PopupMenu& menu)
{
    using namespace ImplantPresets;
    const auto& loaded = processor.loadedPreset();
    const auto& all = factory();

    // Di fabbrica: chip → categoria → preset
    for (const auto& chip : chips())
    {
        juce::PopupMenu chipMenu;
        chipMenu.addItem ("Init", true, loaded.source == Source::init && loaded.chip == chip, [this, chip] { processor.applyPreset (init (chip)); });
        chipMenu.addSeparator();

        for (const auto& category : categories())
        {
            juce::PopupMenu categoryMenu;
            bool inside = false;

            for (const auto& preset : all)
                if (preset.chip == chip && preset.category == category)
                {
                    const auto ticked = loaded.source == Source::factory && loaded.chip == chip && loaded.name == preset.name;
                    inside = inside || ticked;
                    categoryMenu.addItem (preset.name + "   -   " + preset.description, true, ticked, [this, &preset] { processor.applyPreset (preset); });
                }

            chipMenu.addSubMenu (category, categoryMenu, true, nullptr, inside);
        }

        const auto here = loaded.chip == chip && loaded.source == Source::factory;
        menu.addSubMenu (chip == "AY" ? juce::String ("AY-3-8910 / YM2149") : (chip == "Paula" ? juce::String ("Paula (Amiga)") : juce::String ("SID (C64)")),
                         chipMenu, true, nullptr, here);
    }

    // I miei
    const auto mine = loadMine();
    juce::PopupMenu mineMenu, deleteMenu;

    for (const auto& preset : mine)
    {
        const auto label = preset.name + "   (" + preset.chip + (preset.category.isNotEmpty() ? " " + preset.category : juce::String()) + ")";
        const auto ticked = loaded.source == Source::mine && loaded.name == preset.name;
        mineMenu.addItem (label, true, ticked, [this, preset] { processor.applyPreset (preset); });
        deleteMenu.addItem (label, [this, preset]
        {
            juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                                              .withTitle ("Delete a preset")
                                              .withMessage ("Move \"" + preset.name + "\" to the trash?")
                                              .withButton ("Move to trash", 1).withButton ("Cancel", 0)
                                              .withAssociatedComponent (this),
                                          [file = preset.file] (int result) { if (result == 1) file.moveToTrash(); });
        });
    }

    if (mine.empty())
        mineMenu.addItem ("Nothing saved yet: use \"Save preset...\"", false, false, nullptr);

    menu.addSubMenu ("Mine", mineMenu, true, nullptr, loaded.source == Source::mine);
    menu.addSeparator();

    menu.addItem ("Previous preset", [this] { stepPreset (-1); });
    menu.addItem ("Next preset", [this] { stepPreset (1); });

    juce::PopupMenu generateMenu;
    generateMenu.addItem ("Surprise me (any category)", [this] { generate ("any"); });
    generateMenu.addSeparator();

    for (const auto& category : categories())
        generateMenu.addItem (category, [this, category] { generate (category); });

    menu.addSubMenu ("Generate a new " + chipName ((int) familyOf (processor)) + " sound", generateMenu);
    menu.addSeparator();

    menu.addItem ("Save preset...", [this] { savePreset(); });
    menu.addItem ("Export preset to a file...", [this] { exportPreset(); });
    menu.addItem ("Import a preset file...", [this] { importPreset(); });
    menu.addSubMenu ("Delete one of mine", deleteMenu, ! mine.empty());
    menu.addItem ("Show my presets folder", [] { folder().createDirectory(); folder().revealToUser(); });
}

void ImplantEditor::showPresetMenu (juce::Component* target)
{
    juce::PopupMenu menu;
    menu.addSectionHeader (juce::String ((int) ImplantPresets::factory().size()) + " factory presets, and yours");
    addPresetItems (menu);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target).withTargetScreenArea (
        target->localAreaToGlobal (juce::Rectangle<int> (236, 14, 200, 28))));
}

void ImplantEditor::stepPreset (int direction)
{
    using namespace ImplantPresets;
    const auto& loaded = processor.loadedPreset();

    // I miei fra i miei; gli altri fra quelli di fabbrica del chip nel cassettino
    std::vector<Preset> list;

    if (loaded.source == Source::mine)
        list = loadMine();

    if (list.empty())
        for (const auto& preset : factory())
            if (preset.chip == chipName ((int) familyOf (processor)))
                list.push_back (preset);

    if (list.empty())
        return;

    int at = -1;

    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].name == loaded.name && list[i].chip == loaded.chip && (loaded.source == Source::factory || loaded.source == Source::mine))
            at = (int) i;

    const auto count = (int) list.size();
    const auto next = at < 0 ? (direction > 0 ? 0 : count - 1) : (at + direction + count) % count;
    processor.applyPreset (list[(size_t) next]);
}

void ImplantEditor::generate (const juce::String& category)
{
    using namespace ImplantPresets;
    auto chosen = category;

    if (chosen.isEmpty())
        chosen = categories().contains (processor.loadedPreset().category) ? processor.loadedPreset().category : juce::String();
    else if (chosen == "any")
        chosen = {};

    generateRandom.setSeedRandomly();
    processor.applyPreset (ImplantPresets::generate (chipName ((int) familyOf (processor)), chosen, generateRandom));
}

void ImplantEditor::savePreset()
{
    using namespace ImplantPresets;
    const auto& loaded = processor.loadedPreset();
    auto* window = new juce::AlertWindow ("Save preset", "Your sound, with its name and category. It goes in your presets folder, for every DAW on this computer.",
                                          juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("name", loaded.source == Source::init ? juce::String ("My sound") : loaded.name, "Name:");
    window->addComboBox ("category", categories(), "Category:");

    if (auto* box = window->getComboBoxComponent ("category"))
        box->setSelectedItemIndex (juce::jmax (0, categories().indexOf (loaded.category)), juce::dontSendNotification);

    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window] (int result)
    {
        const auto name = window->getTextEditorContents ("name").trim();
        const auto* box = window->getComboBoxComponent ("category");

        if (result != 1 || name.isEmpty())
            return;

        auto preset = processor.capturePreset (name, box != nullptr ? box->getText() : juce::String());

        if (! ImplantPresets::fileFor (name).existsAsFile())
        {
            saveAs (std::move (preset));
            return;
        }

        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                                          .withTitle ("Save preset")
                                          .withMessage ("\"" + name + "\" is already one of yours. Replace it?")
                                          .withButton ("Replace", 1).withButton ("Cancel", 0)
                                          .withAssociatedComponent (this),
                                      [this, preset] (int answer) { if (answer == 1) saveAs (preset); });
    }), true);
}

void ImplantEditor::saveAs (ImplantPresets::Preset preset)
{
    const auto file = ImplantPresets::saveMine (preset);

    if (file == juce::File())
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon).withTitle ("Save preset")
                                          .withMessage ("The preset could not be written in " + ImplantPresets::folder().getFullPathName())
                                          .withButton ("OK", 0).withAssociatedComponent (this), nullptr);
        return;
    }

    preset.file = file;
    processor.applyPreset (preset); // ora il suono è questo preset (nome nella barra, niente asterisco)
}

void ImplantEditor::exportPreset()
{
    const auto& loaded = processor.loadedPreset();
    const auto name = loaded.source == ImplantPresets::Source::init ? juce::String ("My sound") : loaded.name;
    const auto start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                           .getChildFile (juce::File::createLegalFileName (name) + ImplantPresets::extension());
    chooser = std::make_unique<juce::FileChooser> ("Export the sound as a preset file", start, "*" + ImplantPresets::extension());
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, name] (const juce::FileChooser& picked)
    {
        auto file = picked.getResult();

        if (file == juce::File())
            return;

        file = file.withFileExtension (ImplantPresets::extension());
        const auto& current = processor.loadedPreset();

        if (! ImplantPresets::saveFile (processor.capturePreset (file.getFileNameWithoutExtension(), current.category), file))
            juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon).withTitle ("Export preset")
                                              .withMessage ("The file could not be written.").withButton ("OK", 0).withAssociatedComponent (this), nullptr);
    });
}

void ImplantEditor::importPreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Import a preset file", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                   "*" + ImplantPresets::extension());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& picked)
    {
        const auto file = picked.getResult();

        if (file == juce::File())
            return;

        auto preset = ImplantPresets::loadFile (file);

        if (! preset)
        {
            juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon).withTitle ("Import preset")
                                              .withMessage (file.getFileName() + " is not an IMPLANT preset.").withButton ("OK", 0)
                                              .withAssociatedComponent (this), nullptr);
            return;
        }

        // Fra i miei, con un nome libero (non rimpiazza niente)
        const auto base = preset->name;

        for (int n = 2; ImplantPresets::fileFor (preset->name).existsAsFile(); ++n)
            preset->name = base + " (" + juce::String (n) + ")";

        saveAs (std::move (*preset));
    });
}
