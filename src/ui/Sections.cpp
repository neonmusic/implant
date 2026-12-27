#include "Sections.h"

using namespace ImplantColours;
using ImplantWidgets::LedButton;

namespace
{
    constexpr float attackMs[16] { 2, 8, 16, 24, 38, 56, 68, 80, 100, 250, 500, 800, 1000, 3000, 5000, 8000 };

    float raw (juce::AudioProcessorValueTreeState& state, const juce::String& id)
    {
        return state.getRawParameterValue (id)->load();
    }

    juce::String shortTime (float ms)
    {
        return ms < 1000.0f ? juce::String (juce::roundToInt (ms)) : juce::String (ms / 1000.0f, ms < 10000.0f ? 1 : 0) + "s";
    }

    juce::String utf8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
}

namespace ImplantUi
{
    // ---------------- VoiceStrip ----------------

    VoiceStrip::VoiceStrip (ImplantProcessor& p, int voiceIndex)
        : processor (p), voice (voiceIndex),
          onLight (violet, [this] { return isOn() ? 1.0f : 0.0f; })
    {
        auto& state = processor.parameters;
        auto id = [this] (const char* name) { return ImplantParams::voiceId (voice, name); };

        const std::pair<const char*, LedButton::Glyph> waves[] { { "triangle", LedButton::Glyph::triangle }, { "sawtooth", LedButton::Glyph::sawtooth },
                                                                 { "pulse", LedButton::Glyph::pulse }, { "noise", LedButton::Glyph::noise } };
        for (int i = 0; i < 4; ++i)
        {
            auto* b = buttons.add (new LedButton (state, id (waves[i].first), {}, waves[i].second));
            b->setBounds (12 + (i % 2) * 66, 62 + (i / 2) * 34, 60, 30);
            addAndMakeVisible (b);
        }

        const std::pair<const char*, const char*> switches[] { { "sync", "SYNC" }, { "ring", "RING" }, { "filter", "FILTER" }, { "keys", "KEYS" } };

        for (int i = 0; i < 4; ++i)
        {
            auto* b = buttons.add (new LedButton (state, id (switches[i].first), switches[i].second));
            b->setBounds (12 + (i % 2) * 66, 508 + (i / 2) * 32, 60, 28);
            addAndMakeVisible (b);
        }

        const std::pair<const char*, const char*> dials[] { { "pulse_width", "PW" }, { "transpose", "TUNE" }, { "fine", "FINE" } };

        for (int i = 0; i < 3; ++i)
        {
            auto* k = knobs.add (new ImplantWidgets::Knob (state, id (dials[i].first), dials[i].second, 15.0f));
            k->placeAt ({ 30.0f + (float) i * 48.0f, 175.0f });
            addAndMakeVisible (k);
        }

        const std::pair<const char*, const char*> adsr[] { { "attack", "A" }, { "decay", "D" }, { "sustain", "S" }, { "release", "R" } };

        for (int i = 0; i < 4; ++i)
        {
            auto* f = faders.add (new ImplantWidgets::Fader (state, id (adsr[i].first), adsr[i].second));
            f->setBounds (24 + i * 36 - 16, 334 - 8, 32, 120 + 16 + 30);
            addAndMakeVisible (f);
        }

        // La luce accanto al nome: accende e spegne la voce
        onLight.setBounds (116, 26, 36, 36);
        onLight.setInterceptsMouseClicks (true, false);
        onLight.setTooltip ("Voice " + juce::String (voice + 1) + " on/off");
        onLight.onClick = [this, id]
        {
            if (auto* param = processor.parameters.getParameter (id ("on")))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (isOn() ? 0.0f : 1.0f);
                param->endChangeGesture();
            }
        };
        addAndMakeVisible (onLight);
    }

    bool VoiceStrip::isOn() const
    {
        return raw (processor.parameters, ImplantParams::voiceId (voice, "on")) > 0.5f;
    }

    int VoiceStrip::envelopeKey() const
    {
        auto& state = processor.parameters;
        auto get = [&] (const char* name) { return (int) raw (state, ImplantParams::voiceId (voice, name)); };
        return ((((get ("attack") * 16 + get ("decay")) * 16 + get ("sustain")) * 16 + get ("release")) * 2) + (isOn() ? 1 : 0);
    }

    void VoiceStrip::refresh()
    {
        const auto peak = processor.voicePeak[(size_t) voice].load (std::memory_order_relaxed);
        meter = std::max (peak, meter * 0.86f);
        const auto db = juce::Decibels::gainToDecibels (meter, -60.0f);
        const auto lit = juce::jlimit (0, 16, (int) std::round ((db + 48.0f) / 48.0f * 16.0f));
        const auto key = envelopeKey();
        onLight.refresh();

        if (lit != shownMeter || key != shownEnvelope)
        {
            shownMeter = lit;
            shownEnvelope = key;
            repaint (0, 240, getWidth(), 80);
            repaint (0, 590, getWidth(), 30);
        }
    }

    void VoiceStrip::paint (juce::Graphics& g)
    {
        const auto on = isOn();
        auto& state = processor.parameters;
        ImplantDraw::text (g, "VOICE " + juce::String (voice + 1), 14.0f, 52.0f, 13.0f, on ? text : textDim, juce::Justification::left, 0.16f, true);

        // Lo schermo dell'inviluppo: vetro nero, pixel viola
        const auto screen = juce::Rectangle<float> (10.0f, 248.0f, 136.0f, 62.0f);
        g.setColour (juce::Colour (0xff030206));
        g.fillRoundedRectangle (screen, 3.0f);
        g.setColour (lineSoft);
        g.drawRoundedRectangle (screen, 3.0f, 1.0f);

        const auto a = attackMs[(int) raw (state, ImplantParams::voiceId (voice, "attack"))];
        const auto d = 3.0f * attackMs[(int) raw (state, ImplantParams::voiceId (voice, "decay"))];
        const auto s = (int) raw (state, ImplantParams::voiceId (voice, "sustain"));
        const auto r = 3.0f * attackMs[(int) raw (state, ImplantParams::voiceId (voice, "release"))];
        const auto wa = std::sqrt (a), wd = std::sqrt (d), wr = std::sqrt (r), total = wa + wd + wr;
        const auto left = screen.getX() + 8.0f, width = 120.0f, top = screen.getY() + 18.0f, bottom = screen.getBottom() - 8.0f;
        const auto level = top + (bottom - top) * (1.0f - (float) s / 15.0f);
        juce::Path env;
        env.startNewSubPath (left, bottom);
        auto x = left + width * 0.7f * wa / total;
        env.lineTo (x, top);
        x += width * 0.7f * wd / total;
        env.lineTo (x, level);
        x += width * 0.3f;
        env.lineTo (x, level);
        env.lineTo (left + width, bottom);

        if (on)
            ImplantDraw::glowStroke (g, env, violetLight, 1.4f);
        else
        {
            g.setColour (juce::Colour (0xff4a4360));
            g.strokePath (env, juce::PathStrokeType (1.4f));
        }

        g.setFont (ImplantDraw::mono (12.5f));
        g.setColour (on ? violet : juce::Colour (0xff4a4360));
        g.drawText ("A" + shortTime (a) + " D" + shortTime (d) + " S" + juce::String (s) + " R" + shortTime (r),
                    screen.withTrimmedRight (6.0f).withHeight (17.0f).translated (0.0f, 1.0f), juce::Justification::centredRight, false);

        // Il misuratore a LED
        ImplantDraw::text (g, "LEVEL", 14.0f, 599.0f, 10.0f, textDim, juce::Justification::left, 0.14f);

        for (int i = 0; i < 16; ++i)
        {
            const auto lit = i < shownMeter;
            const auto colour = i < 10 ? meterLow : (i < 14 ? meterMiddle : meterHigh);
            const auto cell = juce::Rectangle<float> (12.0f + (float) i * 8.4f, 604.0f, 6.0f, 10.0f);

            if (lit && i > 8)
            {
                g.setColour (colour.withAlpha (0.3f));
                g.fillRect (cell.expanded (1.5f));
            }

            g.setColour (lit ? colour : juce::Colour (0xff1a1526));
            g.fillRect (cell);
        }

        ImplantDraw::text (g, "OUTPUTS", 14.0f, 645.0f, 10.0f, textDim, juce::Justification::left, 0.14f);
        const auto n = juce::String (voice + 1);
        ImplantDraw::text (g, "VOICE " + n + utf8 (" \xc2\xb7 OSC ") + n + utf8 (" \xc2\xb7 ENV ") + n, 14.0f, 663.0f, 10.0f, violet.withAlpha (0.85f),
                           juce::Justification::left, 0.02f);
        ImplantDraw::text (g, "in the patchbay", 14.0f, 679.0f, 10.0f, textDim, juce::Justification::left, 0.02f);
    }

    // ---------------- AyVoiceStrip ----------------

    AyVoiceStrip::AyVoiceStrip (ImplantProcessor& p, int voiceIndex)
        : processor (p), voice (voiceIndex),
          onLight (violet, [this] { return isOn() ? 1.0f : 0.0f; })
    {
        auto& state = processor.parameters;
        auto id = [this] (const char* name) { return ImplantParams::ayVoiceId (voice, name); };

        // TONE (la quadra), NOISE, BUZZ (l'inviluppo hardware come forma d'onda), KEYS
        const std::tuple<const char*, const char*, LedButton::Glyph, int, int> switches[] {
            { "tone", "TONE", LedButton::Glyph::none, 12, 62 }, { "noise", "NOISE", LedButton::Glyph::none, 78, 62 },
            { "buzz", "BUZZ", LedButton::Glyph::none, 12, 96 }, { "keys", "KEYS", LedButton::Glyph::none, 78, 96 } };

        for (const auto& [name, label, glyph, x, y] : switches)
        {
            auto* b = buttons.add (new LedButton (state, id (name), label, glyph));
            b->setBounds (x, y, 60, 30);
            addAndMakeVisible (b);
        }

        const std::pair<const char*, const char*> dials[] { { "volume", "VOLUME" }, { "transpose", "TUNE" }, { "fine", "FINE" } };

        for (int i = 0; i < 3; ++i)
        {
            auto* k = knobs.add (new ImplantWidgets::Knob (state, id (dials[i].first), dials[i].second, 15.0f));
            k->placeAt ({ 30.0f + (float) i * 48.0f, 175.0f });
            addAndMakeVisible (k);
        }

        const std::pair<const char*, const char*> adsr[] { { "attack", "A" }, { "decay", "D" }, { "sustain", "S" }, { "release", "R" } };

        for (int i = 0; i < 4; ++i)
        {
            auto* f = faders.add (new ImplantWidgets::Fader (state, id (adsr[i].first), adsr[i].second));
            f->setBounds (24 + i * 36 - 16, 334 - 8, 32, 120 + 16 + 30);
            addAndMakeVisible (f);
        }

        onLight.setBounds (116, 26, 36, 36);
        onLight.setInterceptsMouseClicks (true, false);
        onLight.setTooltip ("Channel " + juce::String::charToString ((juce::juce_wchar) ('A' + voice)) + " on/off");
        onLight.onClick = [this, id]
        {
            if (auto* param = processor.parameters.getParameter (id ("on")))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (isOn() ? 0.0f : 1.0f);
                param->endChangeGesture();
            }
        };
        addAndMakeVisible (onLight);
    }

    bool AyVoiceStrip::isOn() const
    {
        return raw (processor.parameters, ImplantParams::ayVoiceId (voice, "on")) > 0.5f;
    }

    juce::String AyVoiceStrip::envelopeKey() const
    {
        auto& state = processor.parameters;
        juce::String key (isOn() ? "1" : "0");

        for (const auto* name : { "attack", "decay", "sustain", "release", "volume" })
            key << "," << raw (state, ImplantParams::ayVoiceId (voice, name));

        return key + "," + juce::String (raw (state, "ay_frame_rate"));
    }

    void AyVoiceStrip::refresh()
    {
        const auto peak = processor.voicePeak[(size_t) voice].load (std::memory_order_relaxed);
        meter = std::max (peak, meter * 0.86f);
        const auto db = juce::Decibels::gainToDecibels (meter, -60.0f);
        const auto lit = juce::jlimit (0, 16, (int) std::round ((db + 48.0f) / 48.0f * 16.0f));
        const auto key = envelopeKey();
        onLight.refresh();

        if (lit != shownMeter || key != shownEnvelope)
        {
            shownMeter = lit;
            shownEnvelope = key;
            repaint (0, 240, getWidth(), 80);
            repaint (0, 590, getWidth(), 30);
        }
    }

    void AyVoiceStrip::paint (juce::Graphics& g)
    {
        const auto on = isOn();
        auto& state = processor.parameters;
        const auto letter = juce::String::charToString ((juce::juce_wchar) ('A' + voice));
        ImplantDraw::text (g, "CHANNEL " + letter, 14.0f, 52.0f, 13.0f, on ? text : textDim, juce::Justification::left, 0.12f, true);


        // L'inviluppo software: a gradini, un passo per fotogramma (come i player dello Spectrum)
        const auto screen = juce::Rectangle<float> (10.0f, 248.0f, 136.0f, 62.0f);
        g.setColour (juce::Colour (0xff030206));
        g.fillRoundedRectangle (screen, 3.0f);
        g.setColour (lineSoft);
        g.drawRoundedRectangle (screen, 3.0f, 1.0f);

        const auto perSecond = raw (state, "ay_frame_rate") > 0.5f ? 60.0f : 50.0f;
        const auto a = raw (state, ImplantParams::ayVoiceId (voice, "attack")), d = raw (state, ImplantParams::ayVoiceId (voice, "decay"));
        const auto s = (int) raw (state, ImplantParams::ayVoiceId (voice, "sustain"));
        const auto r = raw (state, ImplantParams::ayVoiceId (voice, "release"));
        const auto volume = raw (state, ImplantParams::ayVoiceId (voice, "volume"));
        auto frames = [perSecond] (float ms) { return std::max (1, juce::roundToInt (ms * 0.001f * perSecond)); };
        std::vector<float> levels; // il volume (0…15) a ogni fotogramma
        const auto fa = frames (a), fd = frames (d), fr = frames (r), hold = 10;

        for (int f = 1; f <= fa; ++f) levels.push_back ((float) f / (float) fa);
        for (int f = 1; f <= fd; ++f) levels.push_back (1.0f - (1.0f - (float) s / 15.0f) * (float) f / (float) fd);
        for (int f = 0; f < hold; ++f) levels.push_back ((float) s / 15.0f);
        const auto top = (float) s / 15.0f;
        for (int f = 1; f <= fr; ++f) levels.push_back (std::max (0.0f, top - (float) f / (float) fr));
        levels.push_back (0.0f);

        juce::Path steps;
        const auto left = screen.getX() + 8.0f, width = 120.0f, high = screen.getY() + 18.0f, low = screen.getBottom() - 8.0f;
        const auto dx = width / (float) levels.size();
        steps.startNewSubPath (left, low);

        for (size_t i = 0; i < levels.size(); ++i)
        {
            const auto y = low - (low - high) * std::round (levels[i] * volume) / 15.0f;
            steps.lineTo (left + dx * (float) i, y);
            steps.lineTo (left + dx * (float) (i + 1), y);
        }

        if (on)
            ImplantDraw::glowStroke (g, steps, violetLight, 1.3f);
        else
        {
            g.setColour (juce::Colour (0xff4a4360));
            g.strokePath (steps, juce::PathStrokeType (1.3f));
        }

        g.setFont (ImplantDraw::mono (12.5f));
        g.setColour (on ? violet : juce::Colour (0xff4a4360));
        g.drawText ("A" + shortTime (a) + " D" + shortTime (d) + " S" + juce::String (s) + " R" + shortTime (r),
                    screen.withTrimmedRight (6.0f).withHeight (17.0f).translated (0.0f, 1.0f), juce::Justification::centredRight, false);

        // Il misuratore a LED
        ImplantDraw::text (g, "LEVEL", 14.0f, 599.0f, 10.0f, textDim, juce::Justification::left, 0.14f);

        for (int i = 0; i < 16; ++i)
        {
            const auto lit = i < shownMeter;
            const auto colour = i < 10 ? meterLow : (i < 14 ? meterMiddle : meterHigh);
            const auto cell = juce::Rectangle<float> (12.0f + (float) i * 8.4f, 604.0f, 6.0f, 10.0f);

            if (lit && i > 8)
            {
                g.setColour (colour.withAlpha (0.3f));
                g.fillRect (cell.expanded (1.5f));
            }

            g.setColour (lit ? colour : juce::Colour (0xff1a1526));
            g.fillRect (cell);
        }

        ImplantDraw::text (g, "OUTPUTS", 14.0f, 645.0f, 10.0f, textDim, juce::Justification::left, 0.14f);
        const auto n = juce::String (voice + 1);
        ImplantDraw::text (g, "VOICE " + n + utf8 (" \xc2\xb7 OSC ") + n + utf8 (" \xc2\xb7 ENV ") + n, 14.0f, 663.0f, 10.0f, violet.withAlpha (0.85f),
                           juce::Justification::left, 0.02f);
        ImplantDraw::text (g, "channel " + letter + " in the patchbay", 14.0f, 679.0f, 10.0f, textDim, juce::Justification::left, 0.02f);
    }

    // ---------------- AyPanel ----------------

    AyPanel::AyPanel (ImplantProcessor& p)
        : processor (p),
          noise (p.parameters, "ay_noise", "NOISE", 26.0f),
          octave (p.parameters, "ay_buzz_octave", "BUZZ OCT", 17.0f),
          shape (p.parameters, "ay_shape", "BUZZ SHAPE", 17.0f),
          frames (p.parameters, "ay_frame_rate", "60 HZ")
    {
        noise.placeAt ({ 62.0f, 88.0f });
        octave.placeAt ({ 146.0f, 78.0f });
        shape.placeAt ({ 216.0f, 78.0f });

        // Il nome corto della forma (il menu della DAW ha quello lungo)
        shape.setValueText ([] (double value)
        {
            static const char* names[] { "Fall", "Fall", "Fall", "Fall", "Rise", "Rise", "Rise", "Rise", "Saw down", "Fall",
                                         "Triangle", "Fall, high", "Saw up", "Rise, high", "Triangle", "Rise" };
            return juce::String (names[juce::jlimit (0, 15, juce::roundToInt (value))]);
        });

        for (auto* k : { &noise, &octave, &shape })
            addAndMakeVisible (*k);

        frames.setBounds (268, 128, 58, 27);
        frames.setTooltip ("The player's frames: 50 per second (Europe, PAL) or 60 (NTSC)");
        addAndMakeVisible (frames);
    }

    void AyPanel::refresh()
    {
        const auto now = (int) processor.parameters.getRawParameterValue ("ay_shape")->load();

        if (now != shownShape)
        {
            shownShape = now;
            repaint();
        }
    }

    void AyPanel::paint (juce::Graphics& g)
    {
        // La forma dell'inviluppo, disegnata: due giri (come la vede il basso buzz)
        const auto box = juce::Rectangle<float> (264.0f, 34.0f, 66.0f, 84.0f);
        g.setColour (juce::Colour (0xff030206));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (lineSoft);
        g.drawRoundedRectangle (box, 3.0f, 1.0f);

        const auto value = juce::jlimit (0, 15, shownShape < 0 ? 8 : shownShape);
        const auto cont = (value & 8) != 0, att = (value & 4) != 0, alt = (value & 2) != 0, hold = (value & 1) != 0;
        const auto area = box.reduced (8.0f, 14.0f).withTrimmedTop (6.0f);
        juce::Path wave;
        auto up = att;
        auto level = [&area] (float l) { return area.getBottom() - area.getHeight() * l; };
        const auto cycle = area.getWidth() / 3.0f;
        wave.startNewSubPath (area.getX(), level (up ? 0.0f : 1.0f));
        auto x = area.getX();
        bool ended = false;
        float last = 0.0f;

        for (int c = 0; c < 3 && ! ended; ++c)
        {
            wave.lineTo (x + cycle, level (up ? 1.0f : 0.0f));
            x += cycle;

            if (! cont)                 { last = 0.0f; ended = true; }
            else if (hold)              { last = (up != alt) ? 1.0f : 0.0f; ended = true; }
            else if (alt)               up = ! up;

            if (! ended && c < 2)
                wave.lineTo (x, level (up ? 0.0f : 1.0f));
        }

        if (ended)
        {
            wave.lineTo (x, level (last));
            wave.lineTo (area.getRight(), level (last));
        }

        ImplantDraw::glowStroke (g, wave, violetLight, 1.4f);
        ImplantDraw::text (g, "SHAPE " + juce::String (value), box.getCentreX(), box.getY() + 14.0f, 8.5f, textDim, juce::Justification::centred, 0.1f);
        ImplantDraw::text (g, "NO FILTER ON THE AY", 18.0f, 160.0f, 9.0f, textDim.withAlpha (0.7f), juce::Justification::left, 0.1f);
    }

    // ---------------- PaulaChannel ----------------

    namespace
    {
        juce::String letterOf (int channel) { return juce::String::charToString ((juce::juce_wchar) ('A' + channel)); }

        // Come escono da Paula: 0 e 3 a sinistra, 1 e 2 a destra
        bool onLeft (int channel) { return channel == 0 || channel == 3; }

        void setPlain (juce::AudioProcessorValueTreeState& state, const juce::String& id, float value)
        {
            if (auto* param = state.getParameter (id))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (param->convertTo0to1 (value));
                param->endChangeGesture();
            }
        }

        bool isAudioFile (const juce::String& path)
        {
            return juce::File (path).hasFileExtension ("wav;aif;aiff;flac");
        }
    }

    PaulaChannel::PaulaChannel (ImplantProcessor& p, int channelIndex)
        : processor (p), channel (channelIndex),
          onLight (violet, [this] { return isOn() ? 1.0f : 0.0f; })
    {
        auto& state = processor.parameters;

        auto* keys = buttons.add (new LedButton (state, id ("keys"), "KEYS"));
        keys->setBounds (162, 194, 64, 28);
        keys->setTooltip ("The channel follows the keyboard (off: it always plays the lowest C)");
        addAndMakeVisible (keys);

        const std::pair<const char*, const char*> dials[] { { "volume", "VOLUME" }, { "transpose", "TUNE" }, { "fine", "FINE" } };

        for (int i = 0; i < 3; ++i)
        {
            auto* k = knobs.add (new ImplantWidgets::Knob (state, id (dials[i].first), dials[i].second, 14.0f));
            k->placeAt ({ 40.0f + (float) i * 78.0f, 128.0f });
            addAndMakeVisible (k);
        }

        const std::pair<const char*, const char*> adsr[] { { "attack", "A" }, { "decay", "D" }, { "sustain", "S" }, { "release", "R" } };

        for (int i = 0; i < 4; ++i)
        {
            auto* f = faders.add (new ImplantWidgets::Fader (state, id (adsr[i].first), adsr[i].second));
            f->setBounds (8 + i * 36, 186, 32, 166);
            addAndMakeVisible (f);
        }

        onLight.setBounds (196, 2, 36, 36);
        onLight.setInterceptsMouseClicks (true, false);
        onLight.setTooltip ("Channel " + letterOf (channel) + " on/off");
        onLight.onClick = [this] { setPlain (processor.parameters, id ("on"), isOn() ? 0.0f : 1.0f); };
        addAndMakeVisible (onLight);
    }

    bool PaulaChannel::isOn() const
    {
        return raw (processor.parameters, id ("on")) > 0.5f;
    }

    int PaulaChannel::wave() const
    {
        return juce::jlimit (0, PaulaSamples::numWaves(), (int) raw (processor.parameters, id ("wave")));
    }

    juce::String PaulaChannel::key() const
    {
        auto& state = processor.parameters;
        juce::String k (isOn() ? "1" : "0");

        for (const auto* name : { "wave", "attack", "decay", "sustain", "release", "volume" })
            k << "," << raw (state, id (name));

        return k + "," + juce::String (raw (state, "pa_clock"));
    }

    void PaulaChannel::refresh()
    {
        const auto peak = processor.voicePeak[(size_t) channel].load (std::memory_order_relaxed);
        meter = std::max (peak, meter * 0.86f);
        const auto db = juce::Decibels::gainToDecibels (meter, -60.0f);
        const auto lit = juce::jlimit (0, 8, (int) std::round ((db + 48.0f) / 48.0f * 8.0f));
        onLight.refresh();

        // Un campione nuovo (caricato, tolto, arrivato con un progetto): se ne prende una copia per disegnarlo
        if (const auto version = processor.paulaSampleVersion (channel); version != shownVersion)
        {
            shownVersion = version;
            sample = processor.paulaSample (channel);
            shownKey.clear();
        }

        if (const auto now = key(); now != shownKey)
        {
            shownKey = now;
            repaint();
        }
        else if (lit != shownMeter)
        {
            repaint (156, 296, 80, 40);
        }

        shownMeter = lit;
    }

    void PaulaChannel::setWave (int w)
    {
        setPlain (processor.parameters, id ("wave"), (float) w);
    }

    void PaulaChannel::load (const juce::File& file, bool dither)
    {
        if (processor.loadPaulaSample (channel, file, dither))
        {
            setWave (PaulaSamples::numWaves()); // si sente subito
            setPlain (processor.parameters, id ("on"), 1.0f);
        }
        else
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "IMPLANT",
                                                    "Couldn't read " + file.getFileName() + " as a sound.");
        }
    }

    void PaulaChannel::chooseFile (bool dither)
    {
        static juce::File lastFolder; // la cartella dell'ultimo campione, per tutti i canali
        const auto start = lastFolder.isDirectory() ? lastFolder : juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        chooser = std::make_unique<juce::FileChooser> ("Load a sample for channel " + letterOf (channel), start, "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, dither] (const juce::FileChooser& fc)
                              {
                                  const auto file = fc.getResult();

                                  if (file.existsAsFile())
                                  {
                                      lastFolder = file.getParentDirectory();
                                      load (file, dither);
                                  }
                              });
    }

    bool PaulaChannel::isInterestedInFileDrag (const juce::StringArray& files)
    {
        return std::any_of (files.begin(), files.end(), isAudioFile);
    }

    void PaulaChannel::filesDropped (const juce::StringArray& files, int, int)
    {
        dropping = false;
        repaint();

        for (const auto& f : files)
            if (isAudioFile (f))
            {
                load (juce::File (f), false);
                return;
            }
    }

    void PaulaChannel::mouseDown (const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
            showMenu (true);
        else if (waveScreen().contains (e.position))
            showMenu (false);
    }

    // Il menu delle forme e del campione (sullo schermo), o tutto il canale (tasto destro)
    void PaulaChannel::showMenu (bool everything)
    {
        juce::PopupMenu menu;
        auto& state = processor.parameters;
        menu.addSectionHeader ("Channel " + letterOf (channel) + (onLeft (channel) ? "  (left)" : "  (right)"));

        if (everything)
        {
            menu.addItem ("Channel on", true, isOn(), [this] { setPlain (processor.parameters, id ("on"), isOn() ? 0.0f : 1.0f); });
            const auto keys = raw (state, id ("keys")) > 0.5f;
            menu.addItem ("Follows the keys", true, keys, [this, keys] { setPlain (processor.parameters, id ("keys"), keys ? 0.0f : 1.0f); });
            menu.addSeparator();
        }

        menu.addSectionHeader ("Factory waves (8-bit)");

        for (int w = 0; w < PaulaSamples::numWaves(); ++w)
            menu.addItem (PaulaSamples::waveNames()[w], true, wave() == w, [this, w] { setWave (w); });

        menu.addSectionHeader ("Your sample");
        const auto has = ! sample.data.empty();
        menu.addItem (has ? "Play the sample: " + sample.name : juce::String ("Play the sample (none loaded yet)"), has,
                      wave() == PaulaSamples::numWaves(), [this] { setWave (PaulaSamples::numWaves()); });
        menu.addItem ("Load sample...", [this] { chooseFile (false); });
        menu.addItem ("Load sample with dither...", [this] { chooseFile (true); });
        menu.addItem ("Clear the sample", has, false, [this]
        {
            processor.setPaulaSample (channel, {});

            if (wave() == PaulaSamples::numWaves())
                setWave (0);
        });

        if (everything && addCommonItems)
        {
            menu.addSeparator();
            addCommonItems (menu);
        }

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

    void PaulaChannel::drawWave (juce::Graphics& g, juce::Rectangle<float> area, bool on)
    {
        const auto colour = on ? violetLight : juce::Colour (0xff4a4360);
        const auto w = wave();
        auto stroke = [&g, on, colour] (const juce::Path& path)
        {
            if (on)
                ImplantDraw::glowStroke (g, path, colour, 1.3f);
            else
            {
                g.setColour (colour);
                g.strokePath (path, juce::PathStrokeType (1.3f));
            }
        };

        auto y = [&area] (int value) { return area.getCentreY() - area.getHeight() * 0.5f * (float) value / 128.0f; };

        if (w < PaulaSamples::numWaves())
        {
            // La forma di fabbrica: due giri, a gradini come li suona Paula
            const auto bytes = PaulaSamples::isNoise (w) ? PaulaSamples::makeNoise() : PaulaSamples::makeWave (w, 32);
            const auto count = PaulaSamples::isNoise (w) ? 96 : 64;
            const auto dx = area.getWidth() / (float) count;
            juce::Path steps;
            steps.startNewSubPath (area.getX(), y (bytes[0]));

            for (int i = 0; i < count; ++i)
            {
                const auto v = bytes[(size_t) i % bytes.size()];
                steps.lineTo (area.getX() + dx * (float) i, y (v));
                steps.lineTo (area.getX() + dx * (float) (i + 1), y (v));
            }

            stroke (steps);
            return;
        }

        if (sample.data.empty())
        {
            ImplantDraw::text (g, dropping ? "DROP TO LOAD" : "CLICK OR DROP A WAV HERE", area.getCentreX(), area.getCentreY() + 4.0f, 10.0f,
                               dropping ? magenta : textDim, juce::Justification::centred, 0.1f);
            return;
        }

        // Il campione: il più alto e il più basso di ogni pezzetto, e il loop
        const auto size = sample.data.size();

        if (sample.loopBytes > 0)
        {
            const auto x0 = area.getX() + area.getWidth() * (float) sample.loopStart / (float) size;
            const auto x1 = area.getX() + area.getWidth() * (float) (sample.loopStart + sample.loopBytes) / (float) size;
            g.setColour (violet.withAlpha (0.14f));
            g.fillRect (juce::Rectangle<float> (x0, area.getY(), x1 - x0, area.getHeight()));
            g.setColour (violet.withAlpha (0.6f));
            g.drawVerticalLine ((int) x0, area.getY(), area.getBottom());
        }

        juce::Path bars;
        const auto columns = (int) area.getWidth();

        for (int c = 0; c < columns; ++c)
        {
            const auto from = size * (size_t) c / (size_t) columns, to = std::max (from + 1, size * (size_t) (c + 1) / (size_t) columns);
            int low = 127, high = -128;

            for (auto i = from; i < std::min (to, size); ++i)
            {
                low = std::min (low, (int) sample.data[i]);
                high = std::max (high, (int) sample.data[i]);
            }

            bars.startNewSubPath (area.getX() + (float) c + 0.5f, y (high));
            bars.lineTo (area.getX() + (float) c + 0.5f, y (low) + 0.5f);
        }

        g.setColour (colour.withAlpha (on ? 0.9f : 0.7f));
        g.strokePath (bars, juce::PathStrokeType (1.0f));
    }

    void PaulaChannel::paint (juce::Graphics& g)
    {
        const auto on = isOn();
        auto& state = processor.parameters;
        const auto bounds = getLocalBounds().toFloat();

        // La scheda
        g.setColour (juce::Colours::black.withAlpha (0.14f));
        g.fillRoundedRectangle (bounds, 4.0f);
        g.setColour (lineSoft);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);

        ImplantDraw::text (g, "CHANNEL " + letterOf (channel), 12.0f, 25.0f, 13.0f, on ? text : textDim, juce::Justification::left, 0.12f, true);
        ImplantDraw::text (g, onLeft (channel) ? "LEFT" : "RIGHT", 192.0f, 24.0f, 10.0f, textDim, juce::Justification::right, 0.14f);

        // Lo schermo della forma
        const auto screen = waveScreen();
        g.setColour (juce::Colour (0xff030206));
        g.fillRoundedRectangle (screen, 3.0f);
        g.setColour (dropping ? magenta : lineSoft);
        g.drawRoundedRectangle (screen, 3.0f, dropping ? 1.6f : 1.0f);
        drawWave (g, screen.reduced (8.0f, 6.0f).withTrimmedTop (14.0f), on);

        const auto w = wave();
        const auto isSample = w == PaulaSamples::numWaves();
        auto name = isSample ? "SAMPLE" + (sample.data.empty() ? juce::String() : utf8 (" \xc2\xb7 ") + sample.name.toUpperCase())
                             : PaulaSamples::waveNames()[w].toUpperCase();
        g.setFont (ImplantDraw::mono (12.5f));
        g.setColour (on ? violet : juce::Colour (0xff4a4360));
        g.drawText (name, screen.reduced (8.0f, 3.0f).withHeight (14.0f).withTrimmedRight (60.0f), juce::Justification::centredLeft, true);

        const auto size = isSample && ! sample.data.empty() ? juce::String ((double) sample.data.size() / 1024.0, 1) + "K " : juce::String();
        g.drawText (size + utf8 ("\xe2\x96\xbe"), screen.reduced (8.0f, 3.0f).withHeight (14.0f), juce::Justification::centredRight, false);

        // L'inviluppo software: a gradini, un passo per fotogramma (come i tracker)
        const auto env = juce::Rectangle<float> (160.0f, 232.0f, 66.0f, 56.0f);
        g.setColour (juce::Colour (0xff030206));
        g.fillRoundedRectangle (env, 3.0f);
        g.setColour (lineSoft);
        g.drawRoundedRectangle (env, 3.0f, 1.0f);

        const auto perSecond = raw (state, "pa_clock") > 0.5f ? 60.0f : 50.0f;
        const auto a = raw (state, id ("attack")), d = raw (state, id ("decay")), r = raw (state, id ("release"));
        const auto s = raw (state, id ("sustain")) / 64.0f, volume = raw (state, id ("volume")) / 64.0f;
        auto frames = [perSecond] (float ms) { return std::max (1, juce::roundToInt (ms * 0.001f * perSecond)); };
        std::vector<float> levels;
        const auto fa = frames (a), fd = frames (d), fr = frames (r);

        for (int f = 1; f <= fa; ++f) levels.push_back ((float) f / (float) fa);
        for (int f = 1; f <= fd; ++f) levels.push_back (1.0f - (1.0f - s) * (float) f / (float) fd);
        for (int f = 0; f < 10; ++f) levels.push_back (s);
        for (int f = 1; f <= fr; ++f) levels.push_back (std::max (0.0f, s - (float) f / (float) fr));
        levels.push_back (0.0f);

        juce::Path steps;
        const auto inner = env.reduced (6.0f, 8.0f);
        const auto dx = inner.getWidth() / (float) levels.size();
        steps.startNewSubPath (inner.getX(), inner.getBottom());

        for (size_t i = 0; i < levels.size(); ++i)
        {
            const auto level = std::round (levels[i] * volume * 64.0f) / 64.0f;
            const auto yy = inner.getBottom() - inner.getHeight() * level;
            steps.lineTo (inner.getX() + dx * (float) i, yy);
            steps.lineTo (inner.getX() + dx * (float) (i + 1), yy);
        }

        if (on)
            ImplantDraw::glowStroke (g, steps, violetLight, 1.2f);
        else
        {
            g.setColour (juce::Colour (0xff4a4360));
            g.strokePath (steps, juce::PathStrokeType (1.2f));
        }

        // Il misuratore a LED
        for (int i = 0; i < 8; ++i)
        {
            const auto lit = i < shownMeter;
            const auto colour = i < 5 ? meterLow : (i < 7 ? meterMiddle : meterHigh);
            const auto cell = juce::Rectangle<float> (162.0f + (float) i * 8.2f, 300.0f, 6.0f, 10.0f);

            if (lit && i > 4)
            {
                g.setColour (colour.withAlpha (0.3f));
                g.fillRect (cell.expanded (1.5f));
            }

            g.setColour (lit ? colour : juce::Colour (0xff1a1526));
            g.fillRect (cell);
        }

        ImplantDraw::text (g, "LEVEL", 162.0f, 326.0f, 10.0f, textDim, juce::Justification::left, 0.14f);
        ImplantDraw::text (g, "VOICE " + juce::String (channel + 1), 162.0f, 344.0f, 10.0f, violet.withAlpha (0.85f), juce::Justification::left, 0.04f);
    }

    // ---------------- PaulaPanel ----------------

    PaulaPanel::PaulaPanel (ImplantProcessor& p)
        : processor (p),
          ledFilter (p.parameters, "pa_led", "LED FILTER"),
          width (p.parameters, "pa_width", "WIDTH", 18.0f)
    {
        ledFilter.setBounds (20, 38, 118, 30);
        ledFilter.setTooltip ("The Amiga's LED filter: a 3.1 kHz low-pass that music programs switch on together with the power light "
                              "(ProTracker's E0 effect)");
        addAndMakeVisible (ledFilter);

        width.placeAt ({ 292.0f, 72.0f });
        addAndMakeVisible (width);
    }

    juce::String PaulaPanel::key()
    {
        juce::String k;

        for (const auto* id : { "pa_led", "pa_model", "pa_clock" })
            k << raw (processor.parameters, id) << ",";

        for (int slot = 0; slot < PaulaSamples::userSlots; ++slot)
        {
            if (const auto version = processor.paulaSampleVersion (slot); version != versions[(size_t) slot])
            {
                versions[(size_t) slot] = version;
                sizes[(size_t) slot] = processor.paulaSample (slot).data.size();
            }

            k << (int) sizes[(size_t) slot] << ",";
        }

        return k;
    }

    void PaulaPanel::refresh()
    {
        if (const auto now = key(); now != shown)
        {
            shown = now;
            repaint();
        }
    }

    void PaulaPanel::paint (juce::Graphics& g)
    {
        auto& state = processor.parameters;
        const auto led = raw (state, "pa_led") > 0.5f, a1200 = raw (state, "pa_model") > 0.5f;

        // La luce dell'alimentazione dell'Amiga: piena col filtro LED acceso, fioca senza
        ImplantDraw::led (g, 34.0f, 96.0f, red, led ? 1.0f : 0.18f);
        ImplantDraw::text (g, "POWER", 48.0f, 100.0f, 10.0f, text, juce::Justification::left, 0.14f);
        ImplantDraw::text (g, led ? "BRIGHT: FILTER ON" : "DIM: FILTER OFF", 20.0f, 122.0f, 9.0f, textDim, juce::Justification::left, 0.08f);

        // Il filtro della scheda
        ImplantDraw::text (g, "BOARD FILTER", 160.0f, 52.0f, 9.5f, textDim, juce::Justification::left, 0.14f);
        ImplantDraw::text (g, a1200 ? "A1200  34 kHz" : "A500  4.4 kHz", 160.0f, 70.0f, 12.0f, violetLight, juce::Justification::left, 0.04f);
        ImplantDraw::text (g, led ? "+ LED  3.1 kHz" : "LED off", 160.0f, 88.0f, 12.0f, led ? violetLight : textDim, juce::Justification::left, 0.04f);
        ImplantDraw::text (g, "STEREO: A D | B C", 160.0f, 110.0f, 9.0f, textDim, juce::Justification::left, 0.06f);

        // La chip RAM: 512 KB, come un Amiga 500. Le forme di fabbrica all'inizio, poi un posto per canale
        constexpr float total = 512.0f * 1024.0f;
        const auto bar = juce::Rectangle<float> (20.0f, 148.0f, 300.0f, 12.0f);
        size_t used = PaulaSamples::userStart;

        for (const auto s : sizes)
            used += s;

        ImplantDraw::text (g, "CHIP RAM", bar.getX(), bar.getY() - 6.0f, 9.5f, textDim, juce::Justification::left, 0.14f);
        ImplantDraw::text (g, juce::String (juce::roundToInt ((double) used / 1024.0)) + " KB OF 512 KB", bar.getRight(), bar.getY() - 6.0f, 9.5f, textDim,
                           juce::Justification::right, 0.08f);
        g.setColour (juce::Colour (0xff0a0812));
        g.fillRect (bar);
        g.setColour (violet.withAlpha (0.8f));
        g.fillRect (bar.withWidth (bar.getWidth() * (float) PaulaSamples::userStart / total));

        for (int slot = 0; slot < PaulaSamples::userSlots; ++slot)
        {
            const auto start = (float) (PaulaSamples::userStart + (uint32_t) slot * PaulaSamples::userStride) / total;
            const auto length = (float) sizes[(size_t) slot] / total;
            const auto cell = juce::Rectangle<float> (bar.getX() + bar.getWidth() * start, bar.getY(), std::max (1.0f, bar.getWidth() * length), bar.getHeight());

            if (sizes[(size_t) slot] > 0)
            {
                g.setColour (magenta.withAlpha (0.75f));
                g.fillRect (cell);
            }

            ImplantDraw::text (g, letterOf (slot), bar.getX() + bar.getWidth() * (start + 0.5f * (float) PaulaSamples::userStride / total),
                               bar.getBottom() - 2.0f, 8.5f, sizes[(size_t) slot] > 0 ? juce::Colours::white : textDim.withAlpha (0.6f),
                               juce::Justification::centred, 0.0f);
        }

        g.setColour (line);
        g.drawRect (bar, 1.0f);
    }

    // ---------------- PokeyVoice ----------------

    namespace
    {
        int pokeyLayout (juce::AudioProcessorValueTreeState& state) { return juce::jlimit (0, 3, (int) std::lround (raw (state, "pk_layout"))); }
        int pokeyVoices (int layout) { return layout == 0 ? 4 : (layout == 2 ? 3 : 2); }

        // Le distorsioni nel menu: il nome e cosa fanno
        const char* const distortionHelp[] { "a clean square", "the 4-bit pattern: about four octaves lower, the Atari bass",
                                             "the 5-bit pattern on the tone", "5-bit and 4-bit together", "17-bit noise: its colour follows the note",
                                             "5-bit and 17-bit noise" };
    }

    juce::String PokeyVoice::channelsOf (int layout, int voice)
    {
        switch (layout)
        {
            case 0: return "CH " + juce::String (voice + 1) + "  8-BIT";
            case 1: return voice == 0 ? "CH 1+2  16-BIT" : (voice == 1 ? "CH 3+4  16-BIT" : juce::String());
            case 2: return voice == 0 ? "CH 1+2  16-BIT" : (voice < 3 ? "CH " + juce::String (voice + 2) + "  8-BIT" : juce::String());
            case 3: return voice < 2 ? "CH " + juce::String (voice + 1) + "  FILTER BY " + juce::String (voice + 3) : juce::String();
            default: break;
        }

        return {};
    }

    PokeyVoice::PokeyVoice (ImplantProcessor& p, int voiceIndex)
        : processor (p), voice (voiceIndex),
          onLight (violet, [this] { return isOn() ? 1.0f : 0.0f; })
    {
        auto& state = processor.parameters;

        auto* keys = buttons.add (new LedButton (state, id ("keys"), "KEYS"));
        keys->setBounds (162, 194, 64, 28);
        keys->setTooltip ("The voice follows the keyboard (off: it always plays the lowest C)");
        addAndMakeVisible (keys);

        const std::pair<const char*, const char*> dials[] { { "volume", "VOLUME" }, { "transpose", "TUNE" }, { "fine", "FINE" } };

        for (int i = 0; i < 3; ++i)
        {
            auto* k = knobs.add (new ImplantWidgets::Knob (state, id (dials[i].first), dials[i].second, 14.0f));
            k->placeAt ({ 40.0f + (float) i * 78.0f, 128.0f });
            addAndMakeVisible (k);
        }

        const std::pair<const char*, const char*> adsr[] { { "attack", "A" }, { "decay", "D" }, { "sustain", "S" }, { "release", "R" } };

        for (int i = 0; i < 4; ++i)
        {
            auto* f = faders.add (new ImplantWidgets::Fader (state, id (adsr[i].first), adsr[i].second));
            f->setBounds (8 + i * 36, 186, 32, 166);
            addAndMakeVisible (f);
        }

        onLight.setBounds (196, 2, 36, 36);
        onLight.setInterceptsMouseClicks (true, false);
        onLight.setTooltip ("Voice " + juce::String (voice + 1) + " on/off");
        onLight.onClick = [this] { setPlain (processor.parameters, id ("on"), isOn() ? 0.0f : 1.0f); };
        addAndMakeVisible (onLight);
    }

    bool PokeyVoice::isOn() const
    {
        return raw (processor.parameters, id ("on")) > 0.5f;
    }

    bool PokeyVoice::inLayout() const
    {
        return voice < pokeyVoices (pokeyLayout (processor.parameters));
    }

    int PokeyVoice::distortion() const
    {
        return juce::jlimit (0, 5, (int) std::lround (raw (processor.parameters, id ("distortion"))));
    }

    juce::String PokeyVoice::key() const
    {
        auto& state = processor.parameters;
        juce::String k (isOn() ? "1" : "0");

        for (const auto* name : { "distortion", "attack", "decay", "sustain", "release", "volume" })
            k << "," << raw (state, id (name));

        return k + "," + juce::String (raw (state, "pk_clock")) + "," + juce::String (pokeyLayout (state));
    }

    void PokeyVoice::refresh()
    {
        const auto peak = processor.voicePeak[(size_t) voice].load (std::memory_order_relaxed);
        meter = std::max (peak, meter * 0.86f);
        const auto db = juce::Decibels::gainToDecibels (meter, -60.0f);
        const auto lit = juce::jlimit (0, 8, (int) std::round ((db + 48.0f) / 48.0f * 8.0f));
        onLight.refresh();

        if (const auto now = key(); now != shownKey)
        {
            shownKey = now;

            // Una voce che il layout non usa: i comandi restano (valgono quando il layout torna), ma spenti a vista
            for (auto* child : getChildren())
                child->setAlpha (inLayout() ? 1.0f : 0.35f);

            repaint();
        }
        else if (lit != shownMeter)
        {
            repaint (156, 296, 80, 40);
        }

        shownMeter = lit;
    }

    void PokeyVoice::mouseDown (const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
            showMenu (true);
        else if (screen().contains (e.position))
            showMenu (false);
    }

    // Il menu delle distorsioni (sullo schermo), o tutta la voce (tasto destro)
    void PokeyVoice::showMenu (bool everything)
    {
        juce::PopupMenu menu;
        auto& state = processor.parameters;
        const auto channels = channelsOf (pokeyLayout (state), voice);
        menu.addSectionHeader ("Voice " + juce::String (voice + 1) + "  (" + (channels.isEmpty() ? juce::String ("not used by this layout") : channels.toLowerCase()) + ")");

        if (everything)
        {
            menu.addItem ("Voice on", true, isOn(), [this] { setPlain (processor.parameters, id ("on"), isOn() ? 0.0f : 1.0f); });
            const auto keys = raw (state, id ("keys")) > 0.5f;
            menu.addItem ("Follows the keys", true, keys, [this, keys] { setPlain (processor.parameters, id ("keys"), keys ? 0.0f : 1.0f); });
            menu.addSeparator();
        }

        menu.addSectionHeader ("Distortion");

        for (int d = 0; d < 6; ++d)
            menu.addItem (PokeyPlayer::distortionNames()[d] + "  -  " + distortionHelp[d], true, distortion() == d,
                          [this, d] { setPlain (processor.parameters, id ("distortion"), (float) d); });

        if (everything && addCommonItems)
        {
            menu.addSeparator();
            addCommonItems (menu);
        }

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

    // La sequenza che esce dal canale con questa distorsione, giro dopo giro del divisore (i contatori del chip vero)
    void PokeyVoice::drawPattern (juce::Graphics& g, juce::Rectangle<float> area, bool on)
    {
        const auto d = distortion();
        const auto count = d == 0 ? 16 : (d == 1 ? 30 : 62);
        std::vector<bool> bits;
        bool out = false;

        for (int i = 0; i < count; ++i)
        {
            const auto gate = PokeyChip::polyBit (5, i);

            switch (d)
            {
                case 0: out = ! out; break;
                case 1: out = PokeyChip::polyBit (4, i); break;
                case 2: if (gate) out = ! out; break;
                case 3: if (gate) out = PokeyChip::polyBit (4, i); break;
                case 4: out = PokeyChip::polyBit (17, i * 7); break;
                default: if (gate) out = PokeyChip::polyBit (17, i * 7); break;
            }

            bits.push_back (out);
        }

        const auto dx = area.getWidth() / (float) count;
        juce::Path steps;
        auto y = [&area] (bool high) { return high ? area.getY() : area.getBottom(); };
        steps.startNewSubPath (area.getX(), y (bits[0]));

        for (int i = 0; i < count; ++i)
        {
            steps.lineTo (area.getX() + dx * (float) i, y (bits[(size_t) i]));
            steps.lineTo (area.getX() + dx * (float) (i + 1), y (bits[(size_t) i]));
        }

        if (on)
            ImplantDraw::glowStroke (g, steps, violetLight, 1.3f);
        else
        {
            g.setColour (juce::Colour (0xff4a4360));
            g.strokePath (steps, juce::PathStrokeType (1.3f));
        }
    }

    void PokeyVoice::paint (juce::Graphics& g)
    {
        auto& state = processor.parameters;
        const auto used = inLayout();
        const auto on = isOn() && used;
        const auto bounds = getLocalBounds().toFloat();

        // La scheda
        g.setColour (juce::Colours::black.withAlpha (0.14f));
        g.fillRoundedRectangle (bounds, 4.0f);
        g.setColour (lineSoft);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);

        ImplantDraw::text (g, "VOICE " + juce::String (voice + 1), 12.0f, 25.0f, 13.0f, on ? text : textDim, juce::Justification::left, 0.12f, true);
        const auto channels = channelsOf (pokeyLayout (state), voice);
        ImplantDraw::text (g, channels.isEmpty() ? juce::String ("UNUSED") : channels, 192.0f, 24.0f, 10.0f, textDim, juce::Justification::right, 0.08f);

        // Lo schermo della distorsione
        const auto box = screen();
        g.setColour (juce::Colour (0xff030206));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (lineSoft);
        g.drawRoundedRectangle (box, 3.0f, 1.0f);

        if (! used)
        {
            ImplantDraw::text (g, "NOT USED BY THIS LAYOUT", box.getCentreX(), box.getCentreY() + 4.0f, 10.0f, textDim, juce::Justification::centred, 0.1f);
        }
        else
        {
            drawPattern (g, box.reduced (8.0f, 8.0f).withTrimmedTop (14.0f), on);
            g.setFont (ImplantDraw::mono (12.5f));
            g.setColour (on ? violet : juce::Colour (0xff4a4360));
            g.drawText (PokeyPlayer::distortionNames()[distortion()].toUpperCase(), box.reduced (8.0f, 3.0f).withHeight (14.0f), juce::Justification::centredLeft, false);
            g.drawText (utf8 ("\xe2\x96\xbe"), box.reduced (8.0f, 3.0f).withHeight (14.0f), juce::Justification::centredRight, false);
        }

        // L'inviluppo software: a gradini, un passo per fotogramma (come RMT)
        const auto env = juce::Rectangle<float> (160.0f, 232.0f, 66.0f, 56.0f);
        g.setColour (juce::Colour (0xff030206));
        g.fillRoundedRectangle (env, 3.0f);
        g.setColour (lineSoft);
        g.drawRoundedRectangle (env, 3.0f, 1.0f);

        const auto perSecond = raw (state, "pk_clock") > 0.5f ? 60.0f : 50.0f;
        const auto a = raw (state, id ("attack")), d = raw (state, id ("decay")), r = raw (state, id ("release"));
        const auto sustain = raw (state, id ("sustain")) / 15.0f, volume = raw (state, id ("volume")) / 15.0f;
        auto frames = [perSecond] (float ms) { return std::max (1, juce::roundToInt (ms * 0.001f * perSecond)); };
        std::vector<float> levels;
        const auto fa = frames (a), fd = frames (d), fr = frames (r);

        for (int f = 1; f <= fa; ++f) levels.push_back ((float) f / (float) fa);
        for (int f = 1; f <= fd; ++f) levels.push_back (1.0f - (1.0f - sustain) * (float) f / (float) fd);
        for (int f = 0; f < 10; ++f) levels.push_back (sustain);
        for (int f = 1; f <= fr; ++f) levels.push_back (std::max (0.0f, sustain - (float) f / (float) fr));
        levels.push_back (0.0f);

        juce::Path steps;
        const auto inner = env.reduced (6.0f, 8.0f);
        const auto dx = inner.getWidth() / (float) levels.size();
        steps.startNewSubPath (inner.getX(), inner.getBottom());

        for (size_t i = 0; i < levels.size(); ++i)
        {
            const auto level = std::round (levels[i] * volume * 15.0f) / 15.0f; // i 16 gradini del volume
            const auto yy = inner.getBottom() - inner.getHeight() * level;
            steps.lineTo (inner.getX() + dx * (float) i, yy);
            steps.lineTo (inner.getX() + dx * (float) (i + 1), yy);
        }

        if (on)
            ImplantDraw::glowStroke (g, steps, violetLight, 1.2f);
        else
        {
            g.setColour (juce::Colour (0xff4a4360));
            g.strokePath (steps, juce::PathStrokeType (1.2f));
        }

        // Il misuratore a LED
        for (int i = 0; i < 8; ++i)
        {
            const auto lit = i < shownMeter;
            const auto colour = i < 5 ? meterLow : (i < 7 ? meterMiddle : meterHigh);
            const auto cell = juce::Rectangle<float> (162.0f + (float) i * 8.2f, 300.0f, 6.0f, 10.0f);

            if (lit && i > 4)
            {
                g.setColour (colour.withAlpha (0.3f));
                g.fillRect (cell.expanded (1.5f));
            }

            g.setColour (lit ? colour : juce::Colour (0xff1a1526));
            g.fillRect (cell);
        }

        ImplantDraw::text (g, "LEVEL", 162.0f, 326.0f, 10.0f, textDim, juce::Justification::left, 0.14f);
        ImplantDraw::text (g, "VOICE " + juce::String (voice + 1), 162.0f, 344.0f, 10.0f, violet.withAlpha (0.85f), juce::Justification::left, 0.04f);
    }

    // ---------------- PokeyPanel ----------------

    namespace
    {
        const char* const layoutNames[] { "4 x 8-BIT", "2 x 16-BIT", "16-BIT + 2 x 8-BIT", "2 x 8-BIT + FILTER" };
        const char* const layoutHelp[] { "four voices, each one channel at 64 kHz (the Atari's crooked scale)",
                                         "two voices in tune, channels joined 1+2 and 3+4",
                                         "one voice in tune (1+2) and two 8-bit voices (3, 4)",
                                         "two voices with the high-pass filter; channels 3 and 4 clock it" };
    }

    PokeyPanel::PokeyPanel (ImplantProcessor& p)
        : processor (p),
          poly9 (p.parameters, "pk_poly9", "9-BIT NOISE"),
          shift (p.parameters, "pk_filter_shift", "SHIFT", 13.0f)
    {
        poly9.setBounds (192, 82, 134, 27);
        poly9.setTooltip ("The noise from the 9-bit counter instead of the 17-bit one: shorter, it repeats and sounds more tonal");
        addAndMakeVisible (poly9);

        shift.placeAt ({ 212.0f, 128.0f });
        addAndMakeVisible (shift);
    }

    int PokeyPanel::layout() const
    {
        return pokeyLayout (processor.parameters);
    }

    void PokeyPanel::setLayout (int newLayout)
    {
        setPlain (processor.parameters, "pk_layout", (float) newLayout);
        repaint();
    }

    void PokeyPanel::refresh()
    {
        auto& state = processor.parameters;
        const auto now = juce::String (layout()) + "," + juce::String (raw (state, "pk_filter_shift"));

        if (now != shown)
        {
            shown = now;
            shift.setAlpha (layout() == 3 ? 1.0f : 0.4f);
            repaint();
        }
    }

    void PokeyPanel::mouseDown (const juce::MouseEvent& e)
    {
        if (! e.mods.isPopupMenu())
        {
            for (int l = 0; l < 4; ++l)
                if (layoutButton (l).contains (e.position))
                    setLayout (l);

            return;
        }

        juce::PopupMenu menu;
        menu.addSectionHeader ("POKEY layout: how the four channels are used");

        for (int l = 0; l < 4; ++l)
            menu.addItem (juce::String (layoutNames[l]) + "  -  " + layoutHelp[l], true, layout() == l, [this, l] { setLayout (l); });

        menu.addSeparator();
        const auto nine = raw (processor.parameters, "pk_poly9") > 0.5f;
        menu.addItem ("9-bit noise", true, nine, [this, nine] { setPlain (processor.parameters, "pk_poly9", nine ? 0.0f : 1.0f); });
        menu.addItem ("Filter shift back to +1", [this] { setPlain (processor.parameters, "pk_filter_shift", 1.0f); });

        if (addCommonItems)
        {
            menu.addSeparator();
            addCommonItems (menu);
        }

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

    void PokeyPanel::paint (juce::Graphics& g)
    {
        const auto current = layout();

        // I quattro tasti del LAYOUT (come i tasti retroilluminati: quello scelto è acceso)
        ImplantDraw::text (g, "LAYOUT", 16.0f, 42.0f, 9.5f, textDim, juce::Justification::left, 0.14f);

        for (int l = 0; l < 4; ++l)
        {
            const auto r = layoutButton (l);
            const auto on = l == current;
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.fillRoundedRectangle (r.translated (1.0f, 3.0f), 2.0f);
            juce::ColourGradient face (juce::Colour (0xff211c2e), 0.0f, r.getY(), juce::Colour (0xff121019), 0.0f, r.getBottom(), false);
            g.setGradientFill (face);
            g.fillRoundedRectangle (r, 2.0f);

            if (on)
            {
                g.setColour (violet.withAlpha (0.13f));
                g.fillRoundedRectangle (r, 2.0f);
                g.setColour (violet.withAlpha (0.25f));
                g.drawRoundedRectangle (r.expanded (1.5f), 3.0f, 2.0f);
            }

            g.setColour (on ? violet : line);
            g.drawRoundedRectangle (r, 2.0f, 1.0f);
            ImplantDraw::led (g, r.getRight() - 12.0f, r.getCentreY(), red, on ? 1.0f : 0.1f);
            ImplantDraw::text (g, layoutNames[l], r.getX() + 10.0f, r.getCentreY() + 4.0f, 10.0f, on ? text : textDim, juce::Justification::left, 0.06f);
        }

        // La mappa dei canali: chi suona (acceso), chi fa le cifre basse di un 16 bit o dà il ritmo al filtro (spento)
        ImplantDraw::text (g, "CHANNELS", 192.0f, 40.0f, 9.5f, textDim, juce::Justification::left, 0.14f);
        static const char* const roles[4][4] { { "V1", "V2", "V3", "V4" }, { "LOW", "V1", "LOW", "V2" }, { "LOW", "V1", "V2", "V3" },
                                               { "V1", "V2", "CLK", "CLK" } };

        for (int ch = 0; ch < 4; ++ch)
        {
            const auto cell = juce::Rectangle<float> (192.0f + (float) ch * 36.0f, 46.0f, 26.0f, 20.0f);
            const auto role = juce::String (roles[current][ch]);
            const auto plays = role.startsWith ("V");
            g.setColour (plays ? violet.withAlpha (0.25f) : juce::Colour (0xff0a0812));
            g.fillRect (cell);
            g.setColour (plays ? violet : line);
            g.drawRect (cell, 1.0f);
            ImplantDraw::text (g, juce::String (ch + 1), cell.getCentreX(), cell.getCentreY() + 4.0f, 10.0f, plays ? juce::Colours::white : textDim,
                               juce::Justification::centred, 0.0f);
            ImplantDraw::text (g, role, cell.getCentreX(), cell.getBottom() + 11.0f, 8.5f, plays ? violetLight : textDim, juce::Justification::centred, 0.0f);
        }

        // Le coppie a 16 bit si toccano (col filtro i canali del ritmo si chiamano CLK)
        g.setColour (violet.withAlpha (0.8f));

        if (current == 1 || current == 2)
            g.fillRect (218.0f, 54.0f, 10.0f, 4.0f);

        if (current == 1)
            g.fillRect (290.0f, 54.0f, 10.0f, 4.0f);

        // Lo spostamento del filtro (conta solo col layout del filtro)
        ImplantDraw::text (g, "FILTER SHIFT", 240.0f, 124.0f, 9.5f, current == 3 ? text : textDim, juce::Justification::left, 0.1f);
        ImplantDraw::text (g, current == 3 ? "channels 3, 4 sit" : "only with the", 240.0f, 138.0f, 8.5f, textDim, juce::Justification::left, 0.04f);
        ImplantDraw::text (g, current == 3 ? "this far from the note" : "filter layout", 240.0f, 150.0f, 8.5f, textDim, juce::Justification::left, 0.04f);
    }

    // ---------------- Lcd ----------------

    Lcd::Lcd (ImplantProcessor& p) : processor (p) {}

    juce::String Lcd::line2() const
    {
        juce::String s;
        const auto family = std::lround (processor.parameters.getRawParameterValue ("chip")->load());
        const auto count = family == 3 ? pokeyVoices (pokeyLayout (processor.parameters)) : (family == 2 ? 4 : 3);
        const auto cells = count == 4 ? 5 : 6;

        for (int v = 0; v < count; ++v)
        {
            const auto db = juce::Decibels::gainToDecibels (levels[(size_t) v], -60.0f);
            const auto blocks = juce::jlimit (0, cells, (int) std::round ((db + 48.0f) / 48.0f * (float) cells));
            s << (v > 0 ? " " : "") << (family == 1 || family == 2 ? juce::String::charToString ((juce::juce_wchar) ('A' + v)) : "V" + juce::String (v + 1)) << " ";

            for (int b = 0; b < cells; ++b)
                s << (b < blocks ? utf8 ("\xe2\x96\xae") : utf8 ("\xe2\x96\xaf"));
        }

        return s;
    }

    void Lcd::refresh()
    {
        // Le barre seguono i picchi delle voci, un po' più lente dei misuratori
        for (int v = 0; v < 4; ++v)
            levels[(size_t) v] = std::max (processor.voicePeak[(size_t) v].load (std::memory_order_relaxed), levels[(size_t) v] * 0.9f);

        const auto now = line2() + processor.parameters.getParameter ("model")->getCurrentValueAsText()
                       + processor.parameters.getParameter ("clock")->getCurrentValueAsText()
                       + processor.parameters.getParameter ("play_mode")->getCurrentValueAsText()
                       + processor.parameters.getParameter ("chips")->getCurrentValueAsText()
                       + processor.parameters.getParameter ("chip")->getCurrentValueAsText()
                       + processor.parameters.getParameter ("ay_model")->getCurrentValueAsText()
                       + processor.parameters.getParameter ("ay_clock")->getCurrentValueAsText()
                       + processor.parameters.getParameter ("pa_model")->getCurrentValueAsText()
                       + processor.parameters.getParameter ("pa_clock")->getCurrentValueAsText()
                       + processor.parameters.getParameter ("pk_clock")->getCurrentValueAsText()
                       + processor.parameters.getParameter ("pk_layout")->getCurrentValueAsText();

        if (now != shown)
        {
            shown = now;
            repaint();
        }
    }

    void Lcd::paint (juce::Graphics& g)
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff06040c));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (line);
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        ImplantDraw::screw (g, 4.5f, r.getCentreY(), 3.2f, 30.0f);
        ImplantDraw::screw (g, r.getRight() - 4.5f, r.getCentreY(), 3.2f, 75.0f);

        const auto glass = r.reduced (10.0f, 8.0f);
        g.setColour (juce::Colour (0xff1a0f33));
        g.fillRect (glass);
        juce::ColourGradient backlight (violet.withAlpha (0.18f), 0.0f, glass.getY(), violet.withAlpha (0.04f), 0.0f, glass.getBottom(), false);
        g.setGradientFill (backlight);
        g.fillRect (glass);

        const auto is6581 = processor.parameters.getRawParameterValue ("model")->load() > 0.5f;
        const auto ntsc = processor.parameters.getRawParameterValue ("clock")->load() > 0.5f;
        g.setFont (ImplantDraw::mono (15.0f));
        g.setColour (violetLight);
        const auto mono = processor.parameters.getRawParameterValue ("play_mode")->load() < 0.5f;
        const auto count = mono ? 1 : (int) processor.parameters.getRawParameterValue ("chips")->load();
        const auto ay = std::lround (processor.parameters.getRawParameterValue ("chip")->load()) == 1;
        static const char* machines[] { "SPECTRUM 128", "AMSTRAD CPC", "MSX", "ATARI ST" };
        const auto machine = machines[juce::jlimit (0, 3, (int) processor.parameters.getRawParameterValue ("ay_clock")->load())];
        const auto ym = processor.parameters.getRawParameterValue ("ay_model")->load() > 0.5f;
        const auto paula = std::lround (processor.parameters.getRawParameterValue ("chip")->load()) == 2;
        const auto a1200 = processor.parameters.getRawParameterValue ("pa_model")->load() > 0.5f;
        const auto paulaNtsc = processor.parameters.getRawParameterValue ("pa_clock")->load() > 0.5f;
        const auto pokey = std::lround (processor.parameters.getRawParameterValue ("chip")->load()) == 3;
        const auto pokeyNtsc = processor.parameters.getRawParameterValue ("pk_clock")->load() > 0.5f;
        const auto chipText = pokey ? juce::String ("POKEY C012294") + (pokeyNtsc ? "  NTSC 1789773 Hz" : "  PAL 1773447 Hz")
                            : paula ? juce::String ("PAULA  ") + (a1200 ? "A1200" : "A500") + (paulaNtsc ? "  NTSC 3579545 Hz" : "  PAL 3546895 Hz")
                            : ay ? juce::String (ym ? "YM2149  " : "AY-3-8910  ") + machine
                                 : juce::String (is6581 ? "SID 6581R4" : "SID 8580R5") + (ntsc ? "  NTSC 1022727 Hz" : "  PAL 985248 Hz");
        g.drawText ((count > 1 ? juce::String (count) + utf8 ("\xc3\x97 ") : juce::String()) + chipText,
                    glass.withTrimmedLeft (8.0f).withHeight (21.0f), juce::Justification::centredLeft, false);
        g.setColour (violet);
        g.drawText (line2(), glass.withTrimmedLeft (8.0f).withTrimmedTop (20.0f), juce::Justification::centredLeft, false);
    }

    // ---------------- Scope ----------------

    Scope::Scope (ImplantProcessor& p) : processor (p)
    {
        setOpaque (true);
    }

    void Scope::refresh()
    {
        const auto write = processor.scopeWrite.load (std::memory_order_acquire);

        if (write == lastWrite)
            return;

        lastWrite = write;
        constexpr int window = 960, history = window * 2;
        std::array<float, history> samples {};
        double mean = 0.0;

        for (int i = 0; i < history; ++i)
        {
            const auto index = (write - history + i + ImplantProcessor::scopeSize) % ImplantProcessor::scopeSize;
            samples[(size_t) i] = processor.scope[(size_t) index].load (std::memory_order_relaxed);
            mean += samples[(size_t) i];
        }

        mean /= history;
        float peak = 0.05f;

        for (auto& s : samples)
        {
            s -= (float) mean;
            peak = std::max (peak, std::abs (s));
        }

        // Si parte da dove il suono sale attraverso lo zero: la traccia sta ferma
        int start = 0;

        for (int i = 1; i < window; ++i)
            if (samples[(size_t) i - 1] < 0.0f && samples[(size_t) i] >= 0.0f)
            {
                start = i;
                break;
            }

        const auto area = getLocalBounds().toFloat().reduced (4.0f, 6.0f);
        const auto gain = 0.85f / peak;
        juce::Path trace;

        for (int i = 0; i < window; i += 2)
        {
            const auto x = area.getX() + area.getWidth() * (float) i / (float) window;
            const auto y = area.getCentreY() - area.getHeight() * 0.5f * gain * samples[(size_t) (start + i)];

            if (i == 0) trace.startNewSubPath (x, y);
            else        trace.lineTo (x, y);
        }

        for (size_t i = traces.size() - 1; i > 0; --i)
            traces[i] = traces[i - 1];

        traces[0] = trace;
        repaint();
    }

    void Scope::paint (juce::Graphics& g)
    {
        auto r = getLocalBounds().toFloat();
        g.fillAll (juce::Colour (0xff0b0912));
        g.setColour (juce::Colour (0xff040209));
        g.fillRoundedRectangle (r, 10.0f);

        g.setColour (violet.withAlpha (0.07f));

        for (int i = 1; i < 8; ++i)
            g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / 8.0f), r.getY() + 4.0f, r.getBottom() - 4.0f);

        g.setColour (violet.withAlpha (0.15f));
        g.drawHorizontalLine ((int) r.getCentreY(), r.getX() + 4.0f, r.getRight() - 4.0f);

        const float alphas[] { 1.0f, 0.22f, 0.12f, 0.07f };

        for (int i = (int) traces.size() - 1; i >= 0; --i)
        {
            if (traces[(size_t) i].isEmpty())
                continue;

            if (i == 0)
                ImplantDraw::glowStroke (g, traces[0], scopeTrace, 1.7f);
            else
            {
                g.setColour (scopeTrail.withAlpha (alphas[i]));
                g.strokePath (traces[(size_t) i], juce::PathStrokeType (1.1f));
            }
        }

        // Le righe del vetro e il riflesso curvo in alto
        g.setColour (juce::Colours::black.withAlpha (0.35f));

        for (float y = r.getY(); y < r.getBottom(); y += 3.0f)
            g.drawHorizontalLine ((int) y, r.getX(), r.getRight());

        juce::Path glare;
        glare.startNewSubPath (r.getX() + 14.0f, r.getY() + 8.0f);
        glare.quadraticTo (r.getCentreX(), r.getY() + 2.0f, r.getRight() - 14.0f, r.getY() + 8.0f);
        glare.lineTo (r.getRight() - 20.0f, r.getY() + 24.0f);
        glare.quadraticTo (r.getCentreX(), r.getY() + 16.0f, r.getX() + 20.0f, r.getY() + 24.0f);
        glare.closeSubPath();
        g.setColour (juce::Colours::white.withAlpha (0.045f));
        g.fillPath (glare);

        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
        ImplantDraw::text (g, "CHIP MIX", r.getX() + 12.0f, r.getY() + 20.0f, 9.5f, violet, juce::Justification::left, 0.16f);
    }

    // ---------------- ChipFilter ----------------

    ChipFilter::ChipFilter (ImplantProcessor& p)
        : processor (p),
          cutoff (p.parameters, "cutoff", "CUTOFF", 30.0f),
          resonance (p.parameters, "resonance", "RESONANCE", 19.0f),
          volume (p.parameters, "volume", "VOLUME", 19.0f)
    {
        cutoff.placeAt ({ 66.0f, 92.0f });
        resonance.placeAt ({ 152.0f, 80.0f });
        volume.placeAt ({ 220.0f, 80.0f });

        // Il cutoff in Hz, secondo il modello del chip nel cassetto
        cutoff.setValueText ([this] (double value)
        {
            const auto model = processor.parameters.getRawParameterValue ("model")->load() > 0.5f ? SidModel::mos6581 : SidModel::mos8580;
            const auto hz = SidFilter::cutoffHz (model, (uint16_t) juce::roundToInt (value));
            return hz < 1000.0 ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz / 1000.0, 1) + " kHz";
        });

        for (auto* k : { &cutoff, &resonance, &volume })
            addAndMakeVisible (*k);

        const std::pair<const char*, const char*> modes[] { { "lowpass", "LOW" }, { "bandpass", "BAND" }, { "highpass", "HIGH" }, { "voice3off", "3 OFF" } };

        for (int i = 0; i < 4; ++i)
        {
            auto* b = buttons.add (new LedButton (p.parameters, modes[i].first, modes[i].second));
            b->setBounds (268, 36 + i * 31, 58, 27);
            addAndMakeVisible (b);
        }

        // Le voci che passano dal filtro: tre luci, si accendono e spengono col clic
        for (int v = 0; v < 3; ++v)
        {
            const auto id = ImplantParams::voiceId (v, "filter");
            auto* light = voicesIn.add (new ImplantWidgets::Light (violet, [this, id] { return processor.parameters.getRawParameterValue (id)->load(); },
                                                                   "V" + juce::String (v + 1), true));
            light->setBounds (196 + v * 26 - 30, 148 - 18, 60, 46);
            light->setInterceptsMouseClicks (true, false);
            light->setTooltip ("Voice " + juce::String (v + 1) + " through the chip filter");
            light->onClick = [this, id]
            {
                auto* param = processor.parameters.getParameter (id);
                param->beginChangeGesture();
                param->setValueNotifyingHost (param->getValue() > 0.5f ? 0.0f : 1.0f);
                param->endChangeGesture();
            };
            addAndMakeVisible (light);
        }
    }

    void ChipFilter::refresh()
    {
        for (auto* light : voicesIn)
            light->refresh();
    }

    void ChipFilter::paint (juce::Graphics& g)
    {
        ImplantDraw::text (g, "VOICES IN", 104.0f, 152.0f, 10.0f, textDim, juce::Justification::left, 0.1f);
    }
}
