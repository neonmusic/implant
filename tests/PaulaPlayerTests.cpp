// Test del player di Paula, attraverso il plugin intero (Fase 4, consegna 2): la nota giusta e niente anticipo, le note
// alte sulle forme corte, il volume a gradini sui fotogrammi, lo stereo che arriva all'uscita (e la larghezza; il SID
// resta uguale a sinistra e a destra), un campione caricato alla sua altezza col Do centrale, il colpo senza loop che
// finisce e il loop che continua, un WAV col loop letto dal file, il campione salvato con lo stato, LAYER e VOICE (4
// canali per chip), il dithering. Scrive i WAV da ascoltare.

#include "../src/plugin/ImplantProcessor.h"
#include "TestAudio.h"
#include "TestCheck.h"

namespace
{
    static constexpr int block = 512;

    void set (ImplantProcessor& p, const juce::String& id, float plain)
    {
        auto* param = p.parameters.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
    }

    std::unique_ptr<ImplantProcessor> makePaula (double rate, int mode, int chips = 4)
    {
        auto p = std::make_unique<ImplantProcessor>();
        set (*p, "chip", 2.0f);
        set (*p, "play_mode", (float) mode);
        set (*p, "chips", (float) chips);
        p->prepareToPlay (rate, block);
        return p;
    }

    // Una sequenza di eventi (campione, nota > 0 on, < 0 off); raccoglie l'uscita e le uscite del chip
    struct Played { std::vector<float> left, right, voice1, osc1, env1; };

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
            out.right.insert (out.right.end(), buffer.getReadPointer (1), buffer.getReadPointer (1) + block);
            out.voice1.insert (out.voice1.end(), chips.voiceOutput (0), chips.voiceOutput (0) + block);
            out.osc1.insert (out.osc1.end(), chips.oscillatorOutput (0), chips.oscillatorOutput (0) + block);
            out.env1.insert (out.env1.end(), chips.envelopeOutput (0), chips.envelopeOutput (0) + block);
        }

        return out;
    }

    // I giri al secondo: il tempo fra la prima e l'ultima salita (con un po' di isteresi: i gradini a 8 bit, passati dal
    // filtro anti-sporco, fanno piccole onde vicino allo zero che non devono contare)
    double frequencyOf (const std::vector<float>& x, double rate, size_t from, size_t to)
    {
        double mean = 0.0, peak = 0.0;

        for (size_t n = from; n < to; ++n)
            mean += x[n];

        mean /= (double) (to - from);

        for (size_t n = from; n < to; ++n)
            peak = std::max (peak, std::abs (x[n] - mean));

        const auto band = 0.2 * peak;
        bool low = false;
        int crossings = 0;
        size_t first = 0, last = 0;

        for (size_t n = from; n < to; ++n)
        {
            if (x[n] - mean < -band)
                low = true;
            else if (low && x[n] - mean > band)
            {
                low = false;
                (crossings == 0 ? first : last) = n;
                ++crossings;
            }
        }

        return crossings > 1 ? (crossings - 1) / ((double) (last - first) / rate) : 0.0;
    }

    double rms (const std::vector<float>& x, size_t from, size_t to)
    {
        double sum = 0.0;

        for (size_t n = from; n < std::min (to, x.size()); ++n)
            sum += (double) x[n] * x[n];

        return std::sqrt (sum / (double) std::max<size_t> (1, std::min (to, x.size()) - from));
    }

    // Un suono di prova: un seno, o un rumore che si spegne
    std::vector<float> sine (double hz, double seconds, double rate, float amplitude = 0.8f)
    {
        std::vector<float> x ((size_t) (seconds * rate));

        for (size_t n = 0; n < x.size(); ++n)
            x[n] = amplitude * (float) std::sin (2.0 * ChipDsp::pi * hz * (double) n / rate);

        return x;
    }

    // Un pad di prova da caricare: tre denti di sega un po' stonati che si aprono, col loop sull'ultimo secondo
    std::vector<float> pad (double rate)
    {
        std::vector<float> x ((size_t) (2.0 * rate));
        const double notes[] { 261.63, 329.63, 392.0, 523.25 };

        for (size_t n = 0; n < x.size(); ++n)
        {
            const auto t = (double) n / rate;
            double sum = 0.0;

            for (int i = 0; i < 4; ++i)
                for (const auto detune : { 0.997, 1.003 })
                {
                    const auto phase = std::fmod (t * notes[i] * detune, 1.0);
                    sum += (1.0 - 2.0 * phase) * 0.12;
                }

            x[n] = (float) (sum * std::min (1.0, t * 4.0));
        }

        return x;
    }

    void wavesFor (ImplantProcessor& p, int channel, int wave)
    {
        set (p, ImplantParams::paulaVoiceId (channel, "wave"), (float) wave);
    }
}

void runPaulaPlayerTests()
{
    std::cout << "\nPlayer di Paula\n";
    static constexpr double rate = 48000.0;
    const auto sampleWave = PaulaSamples::numWaves();

    {
        // La nota giusta (La 440, quadra di 32 campioni: periodo 252), e niente anticipo
        auto p = makePaula (rate, 0);
        const auto out = play (*p, rate, 1.0, { { 100, 69 } });
        const auto hz = frequencyOf (out.osc1, rate, 4800, out.osc1.size());
        check (p->playsPaula() && std::abs (hz - 440.0) < 1.0 && p->getLatencySamples() == 16 && p->getPaulaPlayer().period (0, 0) == 252,
               "Paula: il La suona a " + juce::String (hz, 1) + " Hz (periodo " + juce::String (p->getPaulaPlayer().period (0, 0))
               + "); ritardo detto alla DAW " + juce::String (p->getLatencySamples()) + " campioni");
    }

    {
        // Le note alte: col DMA un campione dura almeno 113 colpi, quindi il Do 7 (2093 Hz) suona la forma di 8 campioni
        auto p = makePaula (rate, 0);
        const auto out = play (*p, rate, 1.0, { { 100, 96 } });
        const auto hz = frequencyOf (out.osc1, rate, 4800, out.osc1.size());
        check (std::abs (hz - 2093.0) < 6.0 && p->getPaulaPlayer().period (0, 0) >= 113,
               "nota alta (Do 7) sulla forma corta: " + juce::String (hz, 1) + " Hz, periodo " + juce::String (p->getPaulaPlayer().period (0, 0)));
    }

    {
        // Il volume cambia solo sui fotogrammi (ogni 960 campioni a 48 kHz), e il release lo porta a zero
        auto p = makePaula (rate, 0);
        set (*p, "pa1_attack", 200.0f);
        set (*p, "pa1_release", 300.0f);
        const auto out = play (*p, rate, 1.5, { { 1000, 60 }, { 30000, -60 } });
        std::vector<int> changes;

        for (size_t n = 1; n < out.env1.size(); ++n)
            if (std::abs (out.env1[n] - out.env1[n - 1]) > 1.0e-6f)
                changes.push_back ((int) n);

        bool onFrames = changes.size() > 5;

        for (size_t i = 1; i < changes.size(); ++i)
            onFrames = onFrames && (changes[i] - changes[i - 1]) % 960 == 0;

        check (onFrames && out.env1.back() <= 0.0f, "volume a gradini sui fotogrammi (50 al secondo, " + juce::String ((int) changes.size())
               + " gradini) e il release arriva a zero");
    }

    {
        // Lo stereo arriva all'uscita senza cavi: il canale A solo a sinistra; con la larghezza a metà un po' anche a destra
        auto p = makePaula (rate, 0);
        auto out = play (*p, rate, 0.5, { { 100, 60 } });
        const auto left = rms (out.left, 4800, out.left.size()), right = rms (out.right, 4800, out.right.size());
        set (*p, "pa_width", 0.5f);
        out = play (*p, rate, 0.5, {});
        const auto halfRight = rms (out.right, 4800, out.right.size()) / rms (out.left, 4800, out.left.size());
        check (left > 0.05 && right < left * 0.001 && std::abs (halfRight - 1.0 / 3.0) < 0.02,
               "stereo di Paula all'uscita: canale A a sinistra (destra " + juce::String (juce::Decibels::gainToDecibels (right / left), 0)
               + " dB); larghezza 50%: la destra prende " + juce::String (halfRight, 2) + " (atteso 0,33)");

        // Il SID resta com'era: uguale a sinistra e a destra
        auto s = std::make_unique<ImplantProcessor>();
        s->prepareToPlay (rate, block);
        const auto sid = play (*s, rate, 0.3, { { 100, 60 } });
        float difference = 0.0f;

        for (size_t n = 0; n < sid.left.size(); ++n)
            difference = std::max (difference, std::abs (sid.left[n] - sid.right[n]));

        check (difference < 1.0e-6f && rms (sid.left, 4800, sid.left.size()) > 0.01, "SID: sinistra e destra uguali, come prima");
    }

    {
        // Un campione caricato: un seno a 220 Hz diventa 8 bit a 16574 Hz; il Do centrale lo suona a 220, il Sol sopra a
        // 329,6. Il Do sopra (periodo 107) non ci arriva: il DMA si ferma a 113, come sull'Amiga (416 Hz)
        auto p = makePaula (rate, 0);
        p->setPaulaSample (0, PaulaSamples::convert ("sine", sine (220.0, 2.0, 44100.0), 44100.0, 0, 0, false));
        wavesFor (*p, 0, sampleWave);
        const auto low = play (*p, rate, 0.6, { { 100, 60 }, { 28000, -60 } });
        const auto fifth = play (*p, rate, 0.6, { { 100, 67 }, { 28000, -67 } });
        const auto high = play (*p, rate, 0.6, { { 100, 72 } });
        const auto lowHz = frequencyOf (low.osc1, rate, 4800, 24000), fifthHz = frequencyOf (fifth.osc1, rate, 4800, 24000);
        const auto highHz = frequencyOf (high.osc1, rate, 4800, 24000), limitHz = 220.0 * PaulaClock::pal / 113.0 / PaulaSamples::userRate;
        check (std::abs (lowHz - 220.0) < 1.0 && std::abs (fifthHz - 329.6) < 1.5 && p->getPaulaPlayer().sampleBytes (0) == 2u * 16574u,
               "campione caricato: Do centrale " + juce::String (lowHz, 1) + " Hz, Sol sopra " + juce::String (fifthHz, 1) + " Hz ("
               + juce::String ((int) p->getPaulaPlayer().sampleBytes (0)) + " byte a 8 bit)");
        check (std::abs (highHz - limitHz) < 2.0, "Do sopra oltre il limite del DMA: suona a " + juce::String (highHz, 1) + " Hz (periodo 113, "
               + juce::String (limitHz, 1) + "), come sull'Amiga");
    }

    {
        // Senza loop è un colpo solo: finisce e tace; col loop continua
        auto p = makePaula (rate, 0);
        p->setPaulaSample (0, PaulaSamples::convert ("short", sine (440.0, 0.1, 44100.0), 44100.0, 0, 0, false));
        p->setPaulaSample (1, PaulaSamples::convert ("looped", sine (440.0, 0.1, 44100.0), 44100.0, 1102, 4410, false));
        wavesFor (*p, 0, sampleWave);
        set (*p, "pa1_sustain", 64.0f);
        const auto once = play (*p, rate, 0.6, { { 100, 60 } });
        set (*p, "pa1_on", 0.0f);
        set (*p, "pa2_on", 1.0f);
        wavesFor (*p, 1, sampleWave);
        set (*p, "pa2_sustain", 64.0f);
        const auto loop = play (*p, rate, 0.6, { { 100, -60 }, { 200, 60 } });
        check (rms (once.voice1, 1000, 4000) > 0.2 && rms (once.voice1, 14400, 28800) < 1.0e-4,
               "colpo senza loop: suona e poi tace (finisce sulla parola di silenzio)");
        check (rms (loop.right, 14400, 28800) > 0.05, "col loop il campione continua dopo la sua fine");
    }

    {
        // Un WAV col loop scritto nel file (il blocco "smpl"): letto dal file, il loop diventa quello di Paula
        const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("implant-paula-loop.wav");
        file.deleteFile();
        bool written = false;

        {
            const auto x = sine (330.0, 0.5, 44100.0);
            std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
            juce::WavAudioFormat wav;
            auto options = juce::AudioFormatWriterOptions().withSampleRate (44100.0).withNumChannels (1).withBitsPerSample (16)
                               .withMetadata ("NumSampleLoops", "1").withMetadata ("Loop0Start", "11025").withMetadata ("Loop0End", "22049")
                               .withMetadata ("Loop0Type", "0");

            if (auto writer = wav.createWriterFor (stream, options))
            {
                const float* channel = x.data();
                written = writer->writeFromFloatArrays (&channel, 1, (int) x.size());
            }
        }

        auto p = makePaula (rate, 0);
        const auto loaded = written && p->loadPaulaSample (2, file, true);
        set (*p, "pa1_on", 0.0f);
        set (*p, "pa3_on", 1.0f);
        wavesFor (*p, 2, sampleWave);
        play (*p, rate, 0.1, {});
        const auto& bytes = p->getPaulaPlayer().sampleBytes (2);
        check (loaded && p->paulaSampleName (2) == "implant-paula-loop" && bytes == 8286,
               "WAV letto dal file: \"" + p->paulaSampleName (2) + "\", " + juce::String ((int) bytes) + " byte");

        // Il campione resta con lo stato del progetto
        juce::MemoryBlock state;
        p->getStateInformation (state);
        auto q = std::make_unique<ImplantProcessor>();
        q->setStateInformation (state.getData(), (int) state.getSize());
        q->prepareToPlay (rate, block);
        const auto out = play (*q, rate, 1.0, { { 100, 60 } });
        check (q->paulaSampleName (2) == "implant-paula-loop" && q->getPaulaPlayer().sampleBytes (2) == bytes && rms (out.right, 24000, 48000) > 0.05,
               "il campione si salva col progetto e si ricarica: suona ancora, col suo loop, dopo la sua fine");
        file.deleteFile();
    }

    {
        // LAYER, 4 chip: tre note su tre chip; VOICE, 2 chip coi quattro canali accesi: otto note su otto canali
        auto p = makePaula (rate, 1, 4);
        play (*p, rate, 0.2, { { 100, 60 }, { 101, 64 }, { 102, 67 } });
        const auto& player = p->getPaulaPlayer();
        const auto clock = PaulaClock::pal;
        auto expected = [clock] (double hz) { return (int) PaulaClock::periodFor (hz * 32.0, clock); };
        check (player.period (0, 0) == expected (261.63) && player.period (1, 0) == expected (329.63) && player.period (2, 0) == expected (392.0),
               "LAYER: Do, Mi, Sol su tre Paula");

        auto q = makePaula (rate, 2, 2);

        for (int v = 1; v < 4; ++v)
            set (*q, ImplantParams::paulaVoiceId (v, "on"), 1.0f);

        std::vector<std::pair<int, int>> eight;

        for (int i = 0; i < 8; ++i)
            eight.push_back ({ 100 + i, 60 + i });

        play (*q, rate, 0.2, eight);
        bool all = true;

        for (int s = 0; s < 8; ++s)
            all = all && q->slotGate (s) && q->slotNote (s) == 60 + s;

        check (all, "VOICE: 2 Paula × 4 canali = 8 note");
    }

    {
        // Il dithering: un suono piano diventa a 8 bit diverso (rumore al posto dei gradini)
        const auto quiet = sine (220.0, 0.3, 44100.0, 0.8f);
        const auto plain = PaulaSamples::convert ("a", quiet, 44100.0, 0, 0, false);
        const auto dithered = PaulaSamples::convert ("a", quiet, 44100.0, 0, 0, true);
        int different = 0;

        for (size_t n = 0; n < plain.data.size(); ++n)
            different += plain.data[n] != dithered.data[n] ? 1 : 0;

        check (dithered.dithered && different > (int) plain.data.size() / 4, "dithering: " + juce::String (different) + " campioni su "
               + juce::String ((int) plain.data.size()) + " cambiano di un gradino");
    }

    {
        // Da ascoltare: dal plugin intero, a 44.1 kHz, in stereo (la patchbay di serie: Paula com'è)
        static constexpr double wavRate = TestAudio::sampleRate;
        bool written = true;
        auto save = [&written] (const juce::String& name, const Played& out, float gain)
        {
            auto l = out.left, r = out.right;

            for (auto& s : l) s *= gain;
            for (auto& s : r) s *= gain;

            written = TestAudio::writeWavStereo (name, l, r) && written;
        };

        auto beats = [] (double seconds) { return (int) (seconds * wavRate); };

        // Le forme di fabbrica, una dopo l'altra: un giro di quattro note su ognuna (canale A, a sinistra; larghezza 60%)
        {
            auto p = makePaula (wavRate, 0);
            set (*p, "pa_width", 0.6f);
            set (*p, "pa1_decay", 300.0f);
            Played all;

            for (int wave = 0; wave < PaulaSamples::numWaves(); ++wave)
            {
                wavesFor (*p, 0, wave);
                std::vector<std::pair<int, int>> events;
                const int notes[] { 57, 60, 64, 69 };

                for (int i = 0; i < 4; ++i)
                {
                    events.push_back ({ beats (0.18 * i) + 1, notes[i] });
                    events.push_back ({ beats (0.18 * i + 0.15), -notes[i] });
                }

                const auto part = play (*p, wavRate, 0.8, events);
                all.left.insert (all.left.end(), part.left.begin(), part.left.end());
                all.right.insert (all.right.end(), part.right.begin(), part.right.end());
            }

            save ("paula-player-01-factory-waves", all, 0.8f);
        }

        // Accordi in LAYER (4 Paula): canale A quadra a sinistra, canale B dente di sega a destra un'ottava sopra
        // Due volte: A500, e A500 col filtro LED
        for (const auto led : { false, true })
        {
            auto p = makePaula (wavRate, 1, 4);
            set (*p, "pa_led", led ? 1.0f : 0.0f);
            set (*p, "pa2_on", 1.0f);
            set (*p, "pa2_transpose", 12.0f);
            set (*p, "pa2_volume", 40.0f);
            set (*p, "pa1_decay", 1500.0f);
            set (*p, "pa2_decay", 900.0f);
            std::vector<std::pair<int, int>> events;
            const int chords[][3] { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 } };

            for (int c = 0; c < 4; ++c)
                for (const auto note : chords[c])
                {
                    events.push_back ({ beats (c * 0.9) + 1, note });
                    events.push_back ({ beats (c * 0.9 + 0.8), -note });
                }

            save (led ? "paula-player-03-chords-layer-led" : "paula-player-02-chords-layer", play (*p, wavRate, 3.8, events), 0.9f);
        }

        // Un pad campionato (tre denti di sega a 44.1 kHz) caricato sul canale A, con il loop sull'ultimo secondo, suonato
        // dalla tastiera: più si va su, più il campione corre; più si va giù, più si sentono gli 8 bit
        {
            auto p = makePaula (wavRate, 1, 4);
            p->setPaulaSample (0, PaulaSamples::convert ("pad", pad (44100.0), 44100.0, 44100, 88200, false));
            set (*p, "pa_width", 0.6f); // in cuffia: il canale A non tutto a sinistra
            wavesFor (*p, 0, sampleWave);
            set (*p, "pa1_attack", 60.0f);
            set (*p, "pa1_sustain", 52.0f);
            set (*p, "pa1_release", 600.0f);
            std::vector<std::pair<int, int>> events;
            const int melody[] { 48, 55, 60, 67, 72, 67, 60, 43 };

            for (int i = 0; i < 8; ++i)
            {
                events.push_back ({ beats (i * 0.6) + 1, melody[i] });
                events.push_back ({ beats (i * 0.6 + 0.5), -melody[i] });
            }

            save ("paula-player-04-sampled-pad", play (*p, wavRate, 5.5, events), 3.0f);
        }

        check (written, "WAV da ascoltare scritti in " + TestAudio::folder().getFullPathName());
    }
}
