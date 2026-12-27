// Test del tempo (2026-12-26, Franco: "in loop a un certo punto va fuori tempo"): un loop di note come col
// sequencer, a cavallo dei blocchi; quando parte ogni nota rispetto a quando è stata suonata (più i 16 campioni del
// ritardo dei chip). Il bug dell'ADSR del chip vero ritarda le note fino a 33 ms; senza, partono in tempo.

#include "../src/plugin/ImplantProcessor.h"
#include "TestCheck.h"

namespace
{
    struct Onsets { double average = 0.0, worst = 0.0; int found = 0; };

    // Note di 100 ms ogni 250 ms; blocchi di 441 campioni (non tornano mai pari col loop). Ritardo misurato dal
    // note on (più il ritardo dei chip) al primo campione in cui l'inviluppo della voce 1 risale
    Onsets measure (bool authentic, int release, bool hardRestart, int mode = 0)
    {
        ImplantProcessor p;
        auto set = [&p] (const char* id, float plain) { auto* q = p.parameters.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (plain)); };
        set ("authentic_adsr", authentic ? 1.0f : 0.0f);
        set ("v1_release", (float) release);
        set ("play_mode", (float) mode);
        set ("hard_restart", hardRestart ? 1.0f : 0.0f);
        set ("safe_output", 0.0f);
        static constexpr double rate = 48000.0;
        static constexpr int block = 441, step = 12000, length = 4800, notes = 24;
        p.prepareToPlay (rate, block);

        std::vector<float> env; // l'inviluppo della voce 1, come esce dal chip (ritardato dei 16 campioni)
        juce::AudioBuffer<float> buffer (2, block);

        for (int done = 0; done < step * notes + step; done += block)
        {
            juce::MidiBuffer midi;

            for (int n = 0; n < notes; ++n)
            {
                const auto on = n * step + 3000, off = on + length;
                if (on >= done && on < done + block)   midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), on - done);
                if (off >= done && off < done + block) midi.addEvent (juce::MidiMessage::noteOff (1, 60), off - done);
            }

            buffer.clear();
            p.processBlock (buffer, midi);
            const auto* e = p.getChips().envelopeOutput (0);
            env.insert (env.end(), e, e + block);
        }

        // La nota parte quando l'inviluppo ricomincia a salire
        Onsets result;

        for (int n = 1; n < notes; ++n)
        {
            const auto on = n * step + 3000 + p.getLatencySamples();

            for (int s = on - 200; s < on + 4000; ++s)
                if (env[(size_t) s] > env[(size_t) (s - 1)] + 0.001f)
                {
                    const auto ms = (s - on) / rate * 1000.0;
                    result.average += ms;
                    result.worst = std::max (result.worst, std::abs (ms));
                    ++result.found;
                    break;
                }
        }

        result.average /= std::max (1, result.found);
        return result;
    }
}

void runTimingTests()
{
    std::cout << "\nTempo delle note\n";

    const auto clean = measure (false, 9, false), bugShort = measure (true, 0, false), bug = measure (true, 9, false);
    check (clean.found == 23 && clean.worst < 1.0, "Authentic ADSR spento, release 750 ms: le note partono in tempo (ritardo medio "
           + juce::String (clean.average, 2) + " ms, peggiore " + juce::String (clean.worst, 2) + " ms)");
    check (bugShort.found == 23 && bugShort.worst < 1.0, "Authentic ADSR acceso, release corto: in tempo (peggiore " + juce::String (bugShort.worst, 2) + " ms)");
    check (bug.average > 20.0, "Authentic ADSR acceso, release 750 ms, senza Hard restart: le note arrivano tardi come nel chip vero (in media "
           + juce::String (bug.average, 1) + " ms)");

    // Hard restart: come i programmi del C64, le note tornano in tempo (rispetto al ritardo dichiarato alla DAW)
    const auto fixed = measure (true, 9, true), fixedLayer = measure (true, 9, true, 1);
    check (fixed.found == 23 && fixed.worst < 1.0 && fixedLayer.found == 23 && fixedLayer.worst < 1.0,
           "Authentic ADSR acceso + Hard restart: le note partono in tempo, MONO (peggiore " + juce::String (fixed.worst, 2)
           + " ms) e LAYER (peggiore " + juce::String (fixedLayer.worst, 2) + " ms)");
}
