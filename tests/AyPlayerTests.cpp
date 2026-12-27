// Test del player dell'AY, attraverso il plugin intero (Fase 3, consegna 2): la nota giusta e niente anticipo, il volume
// che cambia solo sui fotogrammi (50 al secondo), il release, il buzz alla frequenza della nota, LAYER e VOICE sui
// registri dei chip, le note in tempo, il cambio di chip mentre suona. Scrive i WAV da ascoltare.

#include "../src/plugin/ImplantProcessor.h"
#include "TestAudio.h"
#include "TestCheck.h"

namespace
{
    static constexpr int block = 512;

    void set (ImplantProcessor& p, const char* id, float plain)
    {
        auto* param = p.parameters.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
    }

    std::unique_ptr<ImplantProcessor> makeAy (double rate, int mode, int chips = 4)
    {
        auto p = std::make_unique<ImplantProcessor>();
        set (*p, "chip", 1.0f);
        set (*p, "play_mode", (float) mode);
        set (*p, "chips", (float) chips);
        p->prepareToPlay (rate, block);
        return p;
    }

    // Una sequenza di eventi (campione, nota > 0 on, < 0 off); raccoglie l'uscita sinistra e le uscite del chip
    struct Played { std::vector<float> left, voice1, osc1, env1; };

    Played play (ImplantProcessor& p, double rate, double seconds, const std::vector<std::pair<int, int>>& events)
    {
        Played out;
        juce::AudioBuffer<float> buffer (2, block);
        const auto total = (int) (seconds * rate);

        for (int done = 0; done < total; done += block)
        {
            juce::MidiBuffer midi;

            for (const auto& [at, note] : events)
                if (at >= done && at < done + block)
                    midi.addEvent (note > 0 ? juce::MidiMessage::noteOn (1, note, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, -note), at - done);

            buffer.clear();
            p.processBlock (buffer, midi);
            const auto& chips = p.getChips();
            out.left.insert (out.left.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + block);
            out.voice1.insert (out.voice1.end(), chips.voiceOutput (0), chips.voiceOutput (0) + block);
            out.osc1.insert (out.osc1.end(), chips.oscillatorOutput (0), chips.oscillatorOutput (0) + block);
            out.env1.insert (out.env1.end(), chips.envelopeOutput (0), chips.envelopeOutput (0) + block);
        }

        return out;
    }

    double frequencyOf (const std::vector<float>& x, double rate, size_t from, size_t to)
    {
        double mean = 0.0;

        for (size_t n = from; n < to; ++n)
            mean += x[n];

        mean /= (double) (to - from);
        int crossings = 0;

        for (size_t n = from + 1; n < to; ++n)
            if (x[n - 1] < mean && x[n] >= mean)
                ++crossings;

        return crossings / ((double) (to - from) / rate);
    }
}

void runAyPlayerTests()
{
    std::cout << "\nPlayer dell'AY\n";
    static constexpr double rate = 48000.0;

    {
        // La nota giusta (La 440), e niente anticipo: l'AY non ha il bug dell'ADSR
        auto p = makeAy (rate, 0);
        const auto out = play (*p, rate, 1.0, { { 100, 69 } });
        const auto hz = frequencyOf (out.osc1, rate, 4800, out.osc1.size());
        check (p->playsAy() && std::abs (hz - 440.0) < 1.0 && p->getLatencySamples() == 16,
               "AY: il La suona a " + juce::String (hz, 1) + " Hz; ritardo detto alla DAW " + juce::String (p->getLatencySamples()) + " campioni (niente anticipo)");
    }

    {
        // Il volume cambia solo sui fotogrammi (ogni 960 campioni a 48 kHz), e il release lo porta a zero
        auto p = makeAy (rate, 0);
        set (*p, "ay1_attack", 200.0f);
        set (*p, "ay1_release", 300.0f);
        const auto out = play (*p, rate, 1.5, { { 1000, 60 }, { 30000, -60 } });
        std::vector<int> changes;

        for (size_t n = 1; n < out.env1.size(); ++n)
            if (std::abs (out.env1[n] - out.env1[n - 1]) > 1.0e-6f)
                changes.push_back ((int) n);

        bool onFrames = changes.size() > 5;

        for (size_t i = 1; i < changes.size(); ++i)
            onFrames = onFrames && (changes[i] - changes[i - 1]) % 960 == 0;

        const auto silentAfter = out.env1.back() <= 0.0f;
        check (onFrames && silentAfter, "volume a gradini sui fotogrammi (50 al secondo, " + juce::String ((int) changes.size())
               + " gradini) e il release arriva a zero");
    }

    {
        // Il buzz: il canale usa l'inviluppo hardware, che gira alla frequenza della nota (La grave, 55 Hz)
        auto p = makeAy (rate, 0);
        set (*p, "ay1_tone", 0.0f);
        set (*p, "ay1_buzz", 1.0f);
        const auto out = play (*p, rate, 1.0, { { 100, 33 } });
        const auto hz = frequencyOf (out.voice1, rate, 4800, out.voice1.size());
        check (std::abs (hz - 55.0) < 1.0, "buzz: il basso suona alla frequenza della nota (" + juce::String (hz, 1) + " Hz, atteso 55)");
    }

    {
        // LAYER, 4 chip: tre note su tre chip (i periodi nei registri)
        auto p = makeAy (rate, 1, 4);
        play (*p, rate, 0.2, { { 100, 60 }, { 101, 64 }, { 102, 67 } });
        auto periodOf = [&p] (int chip, int voice) { const auto& c = p->getAyPlayer().bank().chip (chip);
                                                     return c.readRegister ((uint8_t) (voice * 2)) | (c.readRegister ((uint8_t) (voice * 2 + 1)) << 8); };
        const auto clock = AyClock::spectrum;
        const auto ok = periodOf (0, 0) == AyClock::toneFor (261.63, clock) && periodOf (1, 0) == AyClock::toneFor (329.63, clock)
                     && periodOf (2, 0) == AyClock::toneFor (392.0, clock) && p->slotGate (0) && p->slotGate (1) && p->slotGate (2);
        check (ok, "LAYER: Do, Mi, Sol su tre chip AY");

        // VOICE, 2 chip, tre canali accesi: sei note su sei canali
        auto q = makeAy (rate, 2, 2);
        set (*q, "ay2_on", 1.0f);
        set (*q, "ay3_on", 1.0f);
        play (*q, rate, 0.2, { { 100, 60 }, { 101, 62 }, { 102, 64 }, { 103, 65 }, { 104, 67 }, { 105, 69 } });
        bool six = true;

        for (int s = 0; s < 6; ++s)
            six = six && q->slotGate (s);

        check (six, "VOICE: sei note su sei canali (due chip AY)");
    }

    {
        // Le note in tempo: un loop di note, l'inviluppo del canale sale nel campione giusto (più i 16 del chip)
        auto p = makeAy (rate, 0);
        std::vector<std::pair<int, int>> events;

        for (int n = 0; n < 12; ++n)
        {
            events.push_back ({ 3000 + n * 12000, 60 });
            events.push_back ({ 3000 + n * 12000 + 4800, -60 });
        }

        set (*p, "ay1_release", 0.0f);
        const auto out = play (*p, rate, 13 * 0.25, events);
        double worst = 0.0;
        int found = 0;

        for (int n = 1; n < 12; ++n)
        {
            const auto on = 3000 + n * 12000 + p->getLatencySamples();

            for (int s = on - 200; s < on + 2000; ++s)
                if (out.env1[(size_t) s] > out.env1[(size_t) (s - 1)] + 0.001f)
                {
                    worst = std::max (worst, std::abs ((s - on) / rate * 1000.0));
                    ++found;
                    break;
                }
        }

        check (found == 11 && worst < 0.1, "le note dell'AY partono in tempo (peggiore " + juce::String (worst, 2) + " ms)");
    }

    {
        // Cambiare chip mentre suona: le note si chiudono, il ritardo detto alla DAW torna quello del SID (con Hard restart)
        auto p = makeAy (rate, 0);
        play (*p, rate, 0.2, { { 100, 60 } });
        set (*p, "chip", 0.0f);
        play (*p, rate, 0.1, {});
        check (! p->playsAy() && p->getLatencySamples() == 16 + 1920, juce::String::fromUTF8 ("cambio di chip mentre suona: torna il SID, il ritardo è di nuovo ")
               + juce::String (p->getLatencySamples()) + " campioni");
    }

    {
        // Da ascoltare: dal plugin intero, a 44.1 kHz (con la patchbay di serie: il chip com'è, condensatore del C64)
        static constexpr double wavRate = TestAudio::sampleRate;
        const auto beat = (int) (wavRate * 0.125);
        bool written = true;
        auto save = [&written] (const juce::String& name, const std::vector<float>& left) { written = TestAudio::writeWav (name, left) && written; };
        auto melody = [beat] (std::initializer_list<int> notes, int length)
        {
            std::vector<std::pair<int, int>> events;
            int at = 100;

            for (const auto n : notes)
            {
                if (n > 0)
                {
                    events.push_back ({ at, n });
                    events.push_back ({ at + beat * length - 200, -n });
                }

                at += beat * length;
            }

            return events;
        };

        // Un lead stile Spectrum: quadra, decay veloce, sustain medio
        {
            auto p = makeAy (wavRate, 0);
            set (*p, "ay1_decay", 250.0f);
            set (*p, "ay1_sustain", 8.0f);
            set (*p, "ay1_release", 150.0f);
            save ("player-01-ay-lead", play (*p, wavRate, 4.2, melody ({ 72, 74, 76, 79, 76, 74, 72, 0, 67, 71, 74, 79, 77, 76, 74, 72 }, 2)).left);
        }

        // Il basso buzz che cammina
        {
            auto p = makeAy (wavRate, 0);
            set (*p, "ay1_tone", 0.0f);
            set (*p, "ay1_buzz", 1.0f);
            set (*p, "ay1_release", 0.0f);
            save ("player-02-ay-buzz-bassline", play (*p, wavRate, 4.2, melody ({ 33, 33, 45, 33, 31, 31, 43, 31, 29, 29, 41, 29, 31, 31, 43, 35 }, 2)).left);
        }

        // Accordi in LAYER (4 chip): quadra più una quadra un'ottava sopra, più piano
        {
            auto p = makeAy (wavRate, 1, 4);
            set (*p, "ay2_on", 1.0f);
            set (*p, "ay2_transpose", 12.0f);
            set (*p, "ay2_volume", 9.0f);
            set (*p, "ay1_attack", 40.0f);
            set (*p, "ay1_release", 400.0f);
            set (*p, "ay2_release", 400.0f);
            std::vector<std::pair<int, int>> events;
            const int chords[][3] { { 60, 64, 67 }, { 57, 60, 64 }, { 53, 57, 60 }, { 55, 59, 62 } };

            for (int c = 0; c < 4; ++c)
                for (const auto n : chords[c])
                {
                    events.push_back ({ 100 + c * beat * 8, n });
                    events.push_back ({ 100 + c * beat * 8 + beat * 7, -n });
                }

            save ("player-03-ay-layer-chords", play (*p, wavRate, 4.6, events).left);
        }

        // Batteria col rumore: decay corto, sustain a zero
        {
            auto p = makeAy (wavRate, 0);
            set (*p, "ay1_tone", 0.0f);
            set (*p, "ay1_noise", 1.0f);
            set (*p, "ay1_decay", 120.0f);
            set (*p, "ay1_sustain", 0.0f);
            set (*p, "ay1_release", 0.0f);
            set (*p, "ay_noise", 3.0f);
            save ("player-04-ay-noise-hats", play (*p, wavRate, 2.2, melody ({ 60, 60, 60, 60, 60, 60, 60, 60, 60, 60, 60, 60, 60, 60, 60, 60 }, 1)).left);
        }

        // YM2149 (Atari ST): basso buzz più quadra due ottave sopra, sulla stessa nota
        {
            auto p = makeAy (wavRate, 0);
            set (*p, "ay_model", 1.0f);
            set (*p, "ay_clock", 3.0f);
            set (*p, "ay1_tone", 0.0f);
            set (*p, "ay1_buzz", 1.0f);
            set (*p, "ay2_on", 1.0f);
            set (*p, "ay2_transpose", 24.0f);
            set (*p, "ay2_volume", 11.0f);
            set (*p, "ay2_decay", 300.0f);
            set (*p, "ay2_sustain", 6.0f);
            save ("player-05-ym-buzz-and-lead", play (*p, wavRate, 4.2, melody ({ 36, 39, 43, 46, 41, 44, 48, 51, 38, 41, 45, 48, 43, 47, 50, 55 }, 2)).left);
        }

        check (written, "WAV del player scritti in " + TestAudio::folder().getFullPathName());
    }
}
