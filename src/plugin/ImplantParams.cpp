#include "ImplantParams.h"
#include "../chips/sid/SidFilter.h"
#include "PaulaSamples.h"
#include "PlayerTricks.h"
#include "PokeyPlayer.h"

namespace ImplantParams
{
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout (const Patchbay& patch)
    {
        using namespace juce;
        AudioProcessorValueTreeState::ParameterLayout layout;

        auto addBool = [&layout] (const String& id, const String& name, bool value)
        {
            layout.add (std::make_unique<AudioParameterBool> (ParameterID (id, 1), name, value));
        };

        auto addInt = [&layout] (const String& id, const String& name, int low, int high, int value, std::function<String (int)> text = {})
        {
            auto attributes = AudioParameterIntAttributes();

            if (text)
                attributes = attributes.withStringFromValueFunction ([text] (int v, int) { return text (v); });

            layout.add (std::make_unique<AudioParameterInt> (ParameterID (id, 1), name, low, high, value, attributes));
        };

        auto addChoice = [&layout] (const String& id, const String& name, const StringArray& choices, int value)
        {
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID (id, 1), name, choices, value));
        };

        // Le tre voci. Di serie suona la voce 1 (impulso a metà, attack corto, decay e release medi)
        for (int v = 0; v < 3; ++v)
        {
            const auto name = "Voice " + String (v + 1) + " ";
            addBool (voiceId (v, "on"), name + "on", v == 0);
            addBool (voiceId (v, "triangle"), name + "triangle", false);
            addBool (voiceId (v, "sawtooth"), name + "sawtooth", v != 0);
            addBool (voiceId (v, "pulse"), name + "pulse", v == 0);
            addBool (voiceId (v, "noise"), name + "noise", false);
            addInt (voiceId (v, "pulse_width"), name + "pulse width", 0, 4095, 2048,
                    [] (int w) { return String (w * 100.0 / 4096.0, 1) + "%"; });
            addInt (voiceId (v, "transpose"), name + "transpose", -24, 24, 0, [] (int st) { return (st > 0 ? "+" : "") + String (st) + " st"; });
            addInt (voiceId (v, "fine"), name + "fine", -100, 100, v == 1 ? 7 : 0, [] (int c) { return (c > 0 ? "+" : "") + String (c) + " cent"; });
            addChoice (voiceId (v, "attack"), name + "attack", attackTimes(), 0);
            addChoice (voiceId (v, "decay"), name + "decay", decayTimes(), 9);
            addInt (voiceId (v, "sustain"), name + "sustain", 0, 15, 10);
            addChoice (voiceId (v, "release"), name + "release", decayTimes(), 9);
            addBool (voiceId (v, "sync"), name + "sync", false);
            addBool (voiceId (v, "ring"), name + "ring", false);
            addBool (voiceId (v, "filter"), name + "filter", false);
            addBool (voiceId (v, "keys"), name + "follows keys", true);
        }

        // Come suonano le note (Fase 2): MONO una nota con le tre voci; LAYER una nota per chip, con le tre voci a strati;
        // VOICE una nota per voce. E quanti chip ci sono
        addChoice ("play_mode", "Play mode", { "Mono", "Layer", "Voice" }, 1);
        addInt ("chips", "Chips", 1, SidBank::maxChips, 4, [] (int n) { return String (n) + (n == 1 ? " chip" : " chips"); });

        // Il chip
        addChoice ("model", "Chip model", { "SID 8580", "SID 6581" }, 0);
        addChoice ("clock", "Chip clock", { "PAL", "NTSC" }, 0);
        addInt ("cutoff", "Chip filter cutoff", 0, 2047, 2047);
        addInt ("resonance", "Chip filter resonance", 0, 15, 0);
        addBool ("lowpass", "Chip filter low", true);
        addBool ("bandpass", "Chip filter band", false);
        addBool ("highpass", "Chip filter high", false);
        addInt ("volume", "Chip volume", 0, 15, 15);
        addBool ("voice3off", "Voice 3 off", false);
        addBool ("authentic_adsr", "Authentic ADSR", true);
        addBool ("hard_restart", "Hard restart", true);

        // Il chip nel cassettino
        addChoice ("chip", "Chip", { "SID", "AY", "Paula", "POKEY" }, 0);

        // L'AY (Fase 3): le tre voci. Di serie suona la voce 1, quadra, con un inviluppo da lead dello Spectrum
        auto addMs = [&layout] (const String& id, const String& name, float maximum, float value)
        {
            NormalisableRange<float> range (0.0f, maximum);
            range.setSkewForCentre (maximum * 0.1f);
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID (id, 1), name, range, value,
                AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                {
                    return v < 1000.0f ? String (roundToInt (v)) + " ms" : String (v / 1000.0f, 2) + " s";
                })));
        };

        for (int v = 0; v < 3; ++v)
        {
            const auto name = "AY voice " + String (v + 1) + " ";
            addBool (ayVoiceId (v, "on"), name + "on", v == 0);
            addBool (ayVoiceId (v, "tone"), name + "tone", true);
            addBool (ayVoiceId (v, "noise"), name + "noise", false);
            addBool (ayVoiceId (v, "buzz"), name + "buzz", false);
            addInt (ayVoiceId (v, "transpose"), name + "transpose", -24, 24, 0, [] (int st) { return (st > 0 ? "+" : "") + String (st) + " st"; });
            addInt (ayVoiceId (v, "fine"), name + "fine", -100, 100, 0, [] (int c) { return (c > 0 ? "+" : "") + String (c) + " cent"; });
            addInt (ayVoiceId (v, "volume"), name + "volume", 0, 15, 15);
            addMs (ayVoiceId (v, "attack"), name + "attack", 3000.0f, 0.0f);
            addMs (ayVoiceId (v, "decay"), name + "decay", 5000.0f, 400.0f);
            addInt (ayVoiceId (v, "sustain"), name + "sustain", 0, 15, 10);
            addMs (ayVoiceId (v, "release"), name + "release", 5000.0f, 300.0f);
            addBool (ayVoiceId (v, "keys"), name + "follows keys", true);
        }

        addChoice ("ay_model", "AY model", { "AY-3-8910", "YM2149" }, 0);
        addChoice ("ay_clock", "AY machine", { "ZX Spectrum 128", "Amstrad CPC", "MSX", "Atari ST" }, 0);
        addInt ("ay_noise", "AY noise period", 0, 31, 8);
        addChoice ("ay_shape", "AY buzz shape", ayShapes(), 8);
        addInt ("ay_buzz_octave", "AY buzz octave", -2, 2, 0, [] (int o) { return (o > 0 ? "+" : "") + String (o) + " oct"; });
        addChoice ("ay_frame_rate", "AY player frames", { "50 Hz", "60 Hz" }, 0);

        // Paula (Fase 4): i quattro canali. Di serie suona il canale A, la quadra a 8 bit, con un inviluppo da tracker
        auto waves = PaulaSamples::waveNames();
        waves.add ("Sample");
        const int defaultWaves[] { 0, 3, 1, PaulaSamples::numWaves() };

        for (int v = 0; v < 4; ++v)
        {
            const auto name = "Paula channel " + String::charToString ((juce_wchar) ('A' + v)) + " ";
            addBool (paulaVoiceId (v, "on"), name + "on", v == 0);
            addChoice (paulaVoiceId (v, "wave"), name + "wave", waves, defaultWaves[v]);
            addInt (paulaVoiceId (v, "transpose"), name + "transpose", -24, 24, 0, [] (int st) { return (st > 0 ? "+" : "") + String (st) + " st"; });
            addInt (paulaVoiceId (v, "fine"), name + "fine", -100, 100, 0, [] (int c) { return (c > 0 ? "+" : "") + String (c) + " cent"; });
            addInt (paulaVoiceId (v, "volume"), name + "volume", 0, 64, 64);
            addMs (paulaVoiceId (v, "attack"), name + "attack", 3000.0f, 0.0f);
            addMs (paulaVoiceId (v, "decay"), name + "decay", 5000.0f, 400.0f);
            addInt (paulaVoiceId (v, "sustain"), name + "sustain", 0, 64, 40);
            addMs (paulaVoiceId (v, "release"), name + "release", 5000.0f, 300.0f);
            addBool (paulaVoiceId (v, "keys"), name + "follows keys", true);
        }

        addChoice ("pa_model", "Paula machine", { "Amiga 500", "Amiga 1200" }, 0);
        addChoice ("pa_clock", "Paula clock", { "PAL", "NTSC" }, 0);
        addBool ("pa_led", "Paula LED filter", false);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID ("pa_width", 1), "Paula stereo width", NormalisableRange<float> (0.0f, 1.0f), 1.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                                                           {
                                                               return String (roundToInt (v * 100.0f)) + "%";
                                                           })));

        // POKEY: le quattro voci. Di serie suona la voce 1, il tono puro, con un inviluppo da RMT
        for (int v = 0; v < 4; ++v)
        {
            const auto name = "POKEY voice " + String (v + 1) + " ";
            addBool (pokeyVoiceId (v, "on"), name + "on", v == 0);
            addChoice (pokeyVoiceId (v, "distortion"), name + "distortion", PokeyPlayer::distortionNames(), 0);
            addInt (pokeyVoiceId (v, "transpose"), name + "transpose", -24, 24, 0, [] (int st) { return (st > 0 ? "+" : "") + String (st) + " st"; });
            addInt (pokeyVoiceId (v, "fine"), name + "fine", -100, 100, 0, [] (int c) { return (c > 0 ? "+" : "") + String (c) + " cent"; });
            addInt (pokeyVoiceId (v, "volume"), name + "volume", 0, 15, 12);
            addMs (pokeyVoiceId (v, "attack"), name + "attack", 3000.0f, 0.0f);
            addMs (pokeyVoiceId (v, "decay"), name + "decay", 5000.0f, 400.0f);
            addInt (pokeyVoiceId (v, "sustain"), name + "sustain", 0, 15, 10);
            addMs (pokeyVoiceId (v, "release"), name + "release", 5000.0f, 300.0f);
            addBool (pokeyVoiceId (v, "keys"), name + "follows keys", true);
        }

        addChoice ("pk_layout", "POKEY layout", { "4 x 8-bit", "2 x 16-bit", "16-bit + 2 x 8-bit", "2 x 8-bit + filter" }, 2);
        addChoice ("pk_clock", "POKEY machine", { "PAL", "NTSC" }, 0);
        addChoice ("pk_base", "POKEY 8-bit clock", { "64 kHz", "15 kHz" }, 0);
        addBool ("pk_poly9", "POKEY 9-bit noise", false);
        addInt ("pk_filter_shift", "POKEY filter shift", -16, 16, 1, [] (int s) { return (s > 0 ? "+" : "") + String (s); });

        // I trucchi da player (vedi PlayerTricks): per ogni voce di ogni chip, e per tutto il chip
        auto semitones = [] (int st) { return (st > 0 ? "+" : "") + String (st) + " st"; };
        auto frames = [] (int f) { return f == 0 ? String ("Off") : String (f) + (f == 1 ? " frame" : " frames"); };

        auto addTricks = [&] (const String& prefix, const String& name, bool noiseHit, bool pwm)
        {
            addInt (prefix + "vibrato", name + "vibrato", 0, 100, 0, [] (int c) { return c == 0 ? String ("Off") : String (c) + " cent"; });
            addInt (prefix + "slide", name + "slide", -48, 48, 0, semitones);
            addMs (prefix + "slide_time", name + "slide time", 2000.0f, 120.0f);

            if (noiseHit)
                addInt (prefix + "noise_hit", name + "noise hit", 0, 6, 0, frames);

            addBool (prefix + "arp", name + "arpeggio", true);

            if (pwm)
            {
                addInt (prefix + "pwm", name + "PWM depth", 0, 2048, 0);
                layout.add (std::make_unique<AudioParameterFloat> (ParameterID (prefix + "pwm_rate", 1), name + "PWM rate",
                                                                   NormalisableRange<float> (0.05f, 10.0f, 0.0f, 0.4f), 1.0f,
                                                                   AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " Hz"; })));
            }
        };

        for (int v = 0; v < 3; ++v)
            addTricks (voiceId (v, ""), "Voice " + String (v + 1) + " ", true, true);

        for (int v = 0; v < 3; ++v)
            addTricks (ayVoiceId (v, ""), "AY voice " + String (v + 1) + " ", true, false);

        for (int v = 0; v < 4; ++v)
            addTricks (paulaVoiceId (v, ""), "Paula channel " + String::charToString ((juce_wchar) ('A' + v)) + " ", false, false);

        for (int v = 0; v < 4; ++v)
            addTricks (pokeyVoiceId (v, ""), "POKEY voice " + String (v + 1) + " ", true, false);

        StringArray chords;

        for (int c = 0; c < PlayerTricks::chordCount; ++c)
            chords.add (PlayerTricks::chordNames()[c]);

        addChoice ("arp_chord", "Arpeggio chord", chords, 0);
        addInt ("arp_speed", "Arpeggio speed", 1, 8, 1, frames);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID ("vibrato_rate", 1), "Vibrato rate", NormalisableRange<float> (0.5f, 12.0f, 0.0f, 0.6f), 5.5f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " Hz"; })));
        addMs ("vibrato_delay", "Vibrato delay", 1500.0f, 200.0f);
        addMs ("glide", "Glide", 2000.0f, 0.0f);
        addInt ("filter_sweep", "Filter sweep", -2047, 2047, 0, [] (int v) { return (v > 0 ? "+" : "") + String (v); });
        addMs ("filter_sweep_time", "Filter sweep time", 3000.0f, 300.0f);

        // Il plugin
        addBool ("safe_output", "Safe Output", true);
        addInt ("bend_range", "Pitch bend range", 0, 24, 2, [] (int st) { return String (st) + " st"; });

        // La patchbay
        for (int m = 0; m < Patchbay::moduleCount; ++m)
        {
            const auto& module = patch.module (m);

            for (int p = 0; p < module.numParams(); ++p)
            {
                const auto info = module.param (p);
                const auto id = patchId (module, p);
                const auto name = String (module.name()) + " " + info.name;

                if (info.choices != nullptr)
                {
                    StringArray choices;

                    for (int c = 0; c < info.numChoices; ++c)
                        choices.add (info.choices[c]);

                    addChoice (id, name, choices, (int) info.defaultValue);
                    continue;
                }

                NormalisableRange<float> range (info.minimum, info.maximum);

                if (info.logarithmic)
                    range.setSkewForCentre (std::sqrt (info.minimum * info.maximum));

                // Il valore scritto come lo si legge: 2.0 kHz, 300 ms, +12 st, 60%
                const String unit = info.unit;
                const auto bipolar = info.minimum < 0.0f;
                auto text = [unit, bipolar] (float v, int) -> String
                {
                    if (unit == "Hz")  return v < 1000.0f ? String (roundToInt (v)) + " Hz" : String (v / 1000.0f, 1) + " kHz";
                    if (unit == "ms")  return v < 1000.0f ? String (roundToInt (v)) + " ms" : String (v / 1000.0f, 2) + " s";
                    if (unit == "st")  return (v > 0.005f ? "+" : "") + String (v, std::abs (v - std::round (v)) < 0.005f ? 0 : 2) + " st";
                    if (unit == "oct") return String (v, 2) + " oct";
                    return (bipolar && v > 0.005f ? "+" : "") + String (roundToInt (v * 100.0f)) + "%";
                };

                layout.add (std::make_unique<AudioParameterFloat> (ParameterID (id, 1), name, range, info.defaultValue,
                                                                   AudioParameterFloatAttributes().withStringFromValueFunction (text)));
            }
        }

        return layout;
    }
}
