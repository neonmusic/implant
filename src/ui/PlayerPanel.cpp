#include "PlayerPanel.h"

using namespace ImplantColours;

namespace ImplantUi
{
    namespace
    {
        struct Dial { const char* id; const char* label; };

        // Le manopole di una voce, nell'ordine della riga (l'AY ne ha 4, Paula 3)
        constexpr Dial voiceDials[] { { "vibrato", "VIBRATO" }, { "slide", "SLIDE" }, { "slide_time", "TIME" }, { "noise_hit", "NOISE" },
                                      { "pwm", "PWM" }, { "pwm_rate", "RATE" } };
        constexpr Dial chipDials[] { { "arp_chord", "CHORD" }, { "arp_speed", "SPEED" }, { "vibrato_rate", "RATE" }, { "vibrato_delay", "DELAY" },
                                     { "glide", "GLIDE" } };
        constexpr Dial sweepDials[] { { "filter_sweep", "SWEEP" }, { "filter_sweep_time", "TIME" } };

        // SID tutte e sei, AY e POKEY senza PWM, Paula anche senza il colpo di rumore
        int dialsFor (PlayerPanel::Family f) { return f == PlayerPanel::Family::sid ? 6 : (f == PlayerPanel::Family::paula ? 3 : 4); }
        int rowsFor (PlayerPanel::Family f) { return f == PlayerPanel::Family::paula || f == PlayerPanel::Family::pokey ? 4 : 3; }

        juce::String prefixFor (PlayerPanel::Family f, int voice)
        {
            switch (f)
            {
                case PlayerPanel::Family::ay:    return ImplantParams::ayVoiceId (voice, "");
                case PlayerPanel::Family::paula: return ImplantParams::paulaVoiceId (voice, "");
                case PlayerPanel::Family::pokey: return ImplantParams::pokeyVoiceId (voice, "");
                case PlayerPanel::Family::sid:   break;
            }

            return ImplantParams::voiceId (voice, "");
        }

        juce::String rowName (PlayerPanel::Family f, int voice)
        {
            return f == PlayerPanel::Family::paula ? "CHANNEL " + juce::String::charToString ((juce::juce_wchar) ('A' + voice))
                                                   : (f == PlayerPanel::Family::ay ? "CHANNEL " : "VOICE ") + juce::String (voice + 1);
        }

        constexpr float chipKnobY = 104.0f;
        float chipKnobX (int i) { return 40.0f + (float) i * 61.0f; }
    }

    PlayerPanel::PlayerPanel (ImplantProcessor& p) : processor (p)
    {
        auto& state = processor.parameters;

        for (int i = 0; i < 5; ++i)
        {
            auto* k = chipKnobs.add (new ImplantWidgets::Knob (state, chipDials[i].id, chipDials[i].label, 14.0f));
            k->placeAt ({ chipKnobX (i), chipKnobY });
            addAndMakeVisible (k);
        }

        for (int i = 0; i < 2; ++i)
        {
            auto* k = sweepKnobs.add (new ImplantWidgets::Knob (state, sweepDials[i].id, sweepDials[i].label, 14.0f));
            k->placeAt ({ chipKnobX (5 + i), chipKnobY });
            addAndMakeVisible (k);
        }

        for (int f = 0; f < families; ++f)
        {
            const auto family = (Family) f;

            for (int v = 0; v < rowsFor (family); ++v)
            {
                auto& row = rows[(size_t) f][(size_t) v];
                const auto prefix = prefixFor (family, v);
                const auto top = rowTop + (float) v * rowHeight;

                for (int d = 0; d < dialsFor (family); ++d)
                {
                    auto* k = row.knobs.add (new ImplantWidgets::Knob (state, prefix + voiceDials[d].id, voiceDials[d].label, 14.0f));
                    k->placeAt ({ 45.0f + (float) d * 70.0f, top + 66.0f });
                    addChildComponent (k);
                }

                row.arp = std::make_unique<ImplantWidgets::LedButton> (state, prefix + "arp", "ARP");
                row.arp->setBounds (348, (int) top + 2, 80, 26);
                row.arp->setTooltip ("This voice follows the arpeggio (when a chord is chosen above)");
                addChildComponent (*row.arp);
            }
        }

        showFamily (Family::sid);
    }

    juce::StringArray PlayerPanel::parameterIds (Family family)
    {
        juce::StringArray ids;

        for (const auto& d : chipDials)
            ids.add (d.id);

        if (family == Family::sid)
            for (const auto& d : sweepDials)
                ids.add (d.id);

        for (int v = 0; v < rowsFor (family); ++v)
        {
            for (int d = 0; d < dialsFor (family); ++d)
                ids.add (prefixFor (family, v) + voiceDials[d].id);

            ids.add (prefixFor (family, v) + "arp");
        }

        return ids;
    }

    void PlayerPanel::showFamily (Family family)
    {
        shown = family;

        for (auto* k : sweepKnobs)
            k->setVisible (family == Family::sid);

        for (int f = 0; f < families; ++f)
            for (auto& row : rows[(size_t) f])
            {
                for (auto* k : row.knobs)
                    k->setVisible (f == (int) family);

                if (row.arp != nullptr)
                    row.arp->setVisible (f == (int) family);
            }

        repaint();
    }

    void PlayerPanel::paint (juce::Graphics& g)
    {
        // Sopra: i trucchi di tutto il chip, coi nomi dei gruppi
        const auto group = [&g] (const juce::String& name, float from, float to)
        {
            ImplantDraw::text (g, name, (from + to) * 0.5f, 62.0f, 9.5f, violet, juce::Justification::centred, 0.2f);
            g.setColour (lineSoft);
            g.drawHorizontalLine (70, from - 22.0f, to + 22.0f);
        };

        group ("ARPEGGIO", chipKnobX (0), chipKnobX (1));
        group ("VIBRATO", chipKnobX (2), chipKnobX (3));
        group ("GLIDE", chipKnobX (4), chipKnobX (4));

        if (shown == Family::sid)
            group ("FILTER SWEEP", chipKnobX (5), chipKnobX (6));

        // Come funziona: col SID in fondo, con AY e Paula accanto a GLIDE (dove col SID sta il filter sweep)
        if (shown == Family::sid)
            ImplantDraw::text (g, "Register writes 50 or 60 times a second, like the music players of the time", (float) getWidth() * 0.5f,
                               rowTop + 3.0f * rowHeight + 14.0f, 9.5f, textDim, juce::Justification::centred, 0.1f);
        else
        {
            ImplantDraw::text (g, "Register writes,", chipKnobX (6) - 20.0f, 96.0f, 9.5f, textDim, juce::Justification::centred, 0.1f);
            ImplantDraw::text (g, "50 or 60 a second,", chipKnobX (6) - 20.0f, 110.0f, 9.5f, textDim, juce::Justification::centred, 0.1f);
            ImplantDraw::text (g, shown == Family::paula ? "like a tracker" : (shown == Family::pokey ? "like RMT" : "like the players"), chipKnobX (6) - 20.0f, 124.0f, 9.5f, textDim,
                               juce::Justification::centred, 0.1f);
        }

        // Sotto: una riga per voce
        for (int v = 0; v < voiceCount(); ++v)
        {
            const auto top = rowTop + (float) v * rowHeight;
            g.setColour (lineSoft);
            g.drawHorizontalLine ((int) top - 8, 12.0f, (float) getWidth() - 12.0f);
            ImplantDraw::text (g, rowName (shown, v), 16.0f, top + 16.0f, 11.0f, violetLight, juce::Justification::left, 0.22f);
        }
    }

    void PlayerPanel::resetAll()
    {
        for (const auto& id : parameterIds (shown))
            if (auto* p = processor.parameters.getParameter (id))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->getDefaultValue());
                p->endChangeGesture();
            }
    }

    void PlayerPanel::mouseDown (const juce::MouseEvent& e)
    {
        if (! e.mods.isPopupMenu())
            return;

        juce::PopupMenu menu;
        menu.addItem ("Reset the player tricks", [this] { resetAll(); });
        menu.addSeparator();

        if (addCommonItems)
            addCommonItems (menu);

        menu.showMenuAsync (juce::PopupMenu::Options());
    }

    // ---------------- Le linguette ----------------

    PageTabs::PageTabs()
    {
        setTooltip ("The right side shows the patchbay or the player tricks");
        setRepaintsOnMouseActivity (true);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void PageTabs::setPlayer (bool showPlayer)
    {
        if (player == showPlayer)
            return;

        player = showPlayer;
        repaint();

        if (onChange)
            onChange (player);
    }

    juce::Rectangle<float> PageTabs::tabArea (bool playerTab) const
    {
        return playerTab ? juce::Rectangle<float> (split + 6.0f, 4.0f, (float) getWidth() - split - 8.0f, 30.0f)
                         : juce::Rectangle<float> (10.0f, 4.0f, split - 16.0f, 30.0f);
    }

    void PageTabs::paint (juce::Graphics& g)
    {
        // Due tasti veri, come quelli della barra in alto: quello acceso è viola, l'altro ha la scritta chiara
        const auto tab = [this, &g] (const juce::String& name, bool playerTab)
        {
            const auto r = tabArea (playerTab);
            const auto active = (player == playerTab);
            const auto hover = ! active && isMouseOver() && r.contains (getMouseXYRelative().toFloat());

            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.fillRoundedRectangle (r.translated (1.0f, 3.0f), 2.0f);
            juce::ColourGradient face (juce::Colour (0xff211c2e), 0.0f, r.getY(), juce::Colour (0xff121019), 0.0f, r.getBottom(), false);
            g.setGradientFill (face);
            g.fillRoundedRectangle (r, 2.0f);

            if (active)
            {
                g.setColour (violet.withAlpha (0.22f));
                g.fillRoundedRectangle (r, 2.0f);
                g.setColour (violet.withAlpha (0.3f));
                g.drawRoundedRectangle (r.expanded (1.5f), 3.0f, 2.0f);
            }

            g.setColour (active ? violet : (hover ? violetLight : line.brighter (0.4f)));
            g.drawRoundedRectangle (r, 2.0f, active ? 1.5f : 1.0f);
            ImplantDraw::text (g, name, r.getCentreX(), r.getCentreY() + 5.0f, 14.0f, active ? juce::Colours::white : (hover ? violetLight : text),
                               juce::Justification::centred, 0.2f, true);
        };

        tab ("PATCHBAY", false);
        tab ("PLAYER TRICKS", true);
    }

    void PageTabs::mouseDown (const juce::MouseEvent& e)
    {
        setPlayer (e.position.x > split);
    }
}
