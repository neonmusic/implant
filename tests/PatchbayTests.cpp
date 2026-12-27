// Test della patchbay: senza cavi il chip esce com'è; un cavo sostituisce il collegamento di base e toglierlo lo
// rimette; una presa tiene un cavo solo; un cavo di modulazione cambia un parametro mentre suona; il Mult copia;
// i giri chiusi si trovano e non esplodono; la tastiera muove inviluppo e oscillatore; cambiare i cavi mentre
// suona non rompe niente; quanto costa. Scrive anche i WAV da ascoltare.

#include "../src/chips/sid/SidChip.h"
#include "../src/patch/Patchbay.h"
#include "TestAudio.h"
#include "TestCheck.h"

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <thread>

namespace
{
    static constexpr int block = 512;
    using Jack = Patchbay::Jack;

    // Un chip e la sua patchbay, come nel plugin: prima il chip calcola il blocco, poi la patchbay
    struct Rig
    {
        explicit Rig (double sampleRate = 48000.0) : rate (sampleRate)
        {
            chip.prepare (rate, block);
            chip.writeRegister (0x18, 0x0f);
            patch.prepare (rate, block);
            patch.setChip (&chip);
        }

        void playVoice (int voice, uint8_t wave, double hz, uint16_t pulseWidth = 0x800)
        {
            const auto base = (uint8_t) (voice * 7);
            const auto freq = SidClock::registerFor (hz, chip.getClock());
            chip.writeRegister (base + 0, (uint8_t) (freq & 0xff));
            chip.writeRegister (base + 1, (uint8_t) (freq >> 8));
            chip.writeRegister (base + 2, (uint8_t) (pulseWidth & 0xff));
            chip.writeRegister (base + 3, (uint8_t) (pulseWidth >> 8));
            chip.writeRegister (base + 5, 0x00);
            chip.writeRegister (base + 6, 0xf0);
            chip.writeRegister (base + 4, (uint8_t) (wave | SidOscillator::gate));
        }

        // keys (tempo in secondi) → gate, pitch; si chiama per ogni campione
        void run (double seconds, std::function<std::pair<float, float> (double)> keys = {})
        {
            const auto total = (int) (seconds * rate);
            std::vector<float> l ((size_t) block), r ((size_t) block);

            for (int done = 0; done < total; done += block)
            {
                const auto n = std::min (block, total - done);
                chip.process (0, n);

                for (int s = 0; s < n; ++s)
                {
                    const auto [gate, pitch] = keys ? keys ((done + s) / rate) : std::pair { 0.0f, 0.0f };
                    patch.keysGate()[s] = gate;
                    patch.keysPitch()[s] = pitch;
                    patch.keysVelocity()[s] = gate;
                }

                patch.process (n, l.data(), r.data());
                mix.insert (mix.end(), chip.mixOutput(), chip.mixOutput() + n);
                left.insert (left.end(), l.begin(), l.begin() + n);
                right.insert (right.end(), r.begin(), r.begin() + n);
            }
        }

        void clear() { mix.clear(); left.clear(); right.clear(); }

        double rate;
        SidChip chip;
        Patchbay patch;
        std::vector<float> mix, left, right;
    };

    double rms (const std::vector<float>& x, size_t from, size_t to)
    {
        double sum = 0.0;

        for (size_t n = from; n < to; ++n)
            sum += (double) x[n] * x[n];

        return std::sqrt (sum / (double) std::max<size_t> (1, to - from));
    }

    double frequencyOf (const std::vector<float>& x, double rate)
    {
        const auto skip = (size_t) (rate * 0.1);
        int crossings = 0;

        for (size_t n = skip + 1; n < x.size(); ++n)
            if (x[n - 1] < 0.0f && x[n] >= 0.0f)
                ++crossings;

        return crossings / ((double) (x.size() - skip) / rate);
    }

    bool allFinite (const std::vector<float>& x, float limit)
    {
        return std::all_of (x.begin(), x.end(), [limit] (float v) { return std::isfinite (v) && std::abs (v) <= limit; });
    }

    // Il volume a finestre di 10 ms: quanto cambia (il più alto diviso il più basso)
    double swing (const std::vector<float>& x, double rate, size_t from)
    {
        const auto window = (size_t) (rate * 0.01);
        double low = 1e9, high = 0.0;

        for (size_t start = from; start + window <= x.size(); start += window)
        {
            const auto level = rms (x, start, start + window);
            low = std::min (low, level);
            high = std::max (high, level);
        }

        return high / std::max (low, 1e-9);
    }
}

void runPatchbayTests()
{
    std::cout << "\nPatchbay\n";

    {
        // Senza cavi il chip esce com'è: Output = Chip mix con il condensatore della scheda del C64, Right = Left
        Rig rig;
        rig.playVoice (0, SidOscillator::sawtooth, 110.0);
        rig.playVoice (1, SidOscillator::pulse, 220.0, 0x300);
        rig.run (1.0);
        ChipDsp::DcBlocker capacitor;
        capacitor.prepare (rig.rate);
        double worst = 0.0;

        for (size_t n = 0; n < rig.mix.size(); ++n)
            worst = std::max (worst, (double) std::abs (rig.left[n] - capacitor.process (rig.mix[n])));

        check (worst < 1e-6 && rig.left == rig.right, "senza cavi: esce il chip com'è (Chip mix e condensatore del C64), Right = Left");
    }

    {
        // Un cavo sostituisce il collegamento di base; toglierlo lo rimette
        Rig rig;
        rig.playVoice (0, SidOscillator::sawtooth, 220.0);
        rig.run (0.5);
        const auto plain = rms (rig.left, 4800, rig.left.size());
        rig.clear();

        rig.patch.connect ({ Patchbay::vca, 0 }, { Patchbay::output, 0 }); // Chip mix → Filter (2 kHz) → VCA → Output
        rig.run (0.5);
        const auto filtered = rms (rig.left, 4800, rig.left.size());
        const auto rightFollows = rig.left == rig.right;
        rig.clear();

        rig.patch.disconnectInput ({ Patchbay::output, 0 });
        rig.run (0.5);
        const auto back = rms (rig.left, 4800, rig.left.size());

        check (filtered < plain * 0.95 && rightFollows && std::abs (back - plain) < plain * 0.01,
               juce::String::fromUTF8 ("un cavo in Output sostituisce il chip diretto con Filter → VCA (") + juce::String (plain, 3) + juce::String::fromUTF8 (" → ") + juce::String (filtered, 3)
               + "); Right segue Left; tolto il cavo torna il chip (" + juce::String (back, 3) + ")");
    }

    {
        // Una presa, un cavo: un secondo cavo nello stesso ingresso o dalla stessa uscita prende il posto del primo
        Patchbay patch;
        patch.connect ({ Patchbay::lfo, 0 }, { Patchbay::filter, 1 });
        patch.connect ({ Patchbay::oscillator, 0 }, { Patchbay::filter, 1 });
        const auto oneOnInput = patch.cables().size() == 1 && patch.cables()[0].from == Jack { Patchbay::oscillator, 0 };
        patch.connect ({ Patchbay::oscillator, 0 }, { Patchbay::vca, 1 });
        const auto oneOnOutput = patch.cables().size() == 1 && patch.cables()[0].to == Jack { Patchbay::vca, 1 };
        const auto refused = ! patch.connect ({ Patchbay::output, 0 }, { Patchbay::vca, 1 }) && ! patch.connect ({ Patchbay::lfo, 0 }, { Patchbay::chip, 0 });
        check (oneOnInput && oneOnOutput && refused, "una presa, un cavo (ingressi e uscite); niente cavi da un ingresso o verso un'uscita");
    }

    {
        // Criterio 3 della Fase 1: un cavo di modulazione cambia un parametro mentre suona.
        // LFO a 2 Hz → cutoff del Filter: il volume dopo il filtro va su e giù; senza il cavo resta fermo
        auto measure = [] (bool withCable)
        {
            Rig rig;
            rig.playVoice (0, SidOscillator::sawtooth, 110.0);
            rig.patch.connect ({ Patchbay::vca, 0 }, { Patchbay::output, 0 });
            rig.patch.module (Patchbay::filter).setParam (Patch::FilterModule::cutoff, 800.0f);
            rig.patch.module (Patchbay::filter).setParam (Patch::FilterModule::modAmount, 0.5f);
            rig.patch.module (Patchbay::lfo).setParam (Patch::LfoModule::rate, 2.0f);

            if (withCable)
                rig.patch.connect ({ Patchbay::lfo, 0 }, { Patchbay::filter, 1 });

            rig.run (2.0);
            return swing (rig.left, rig.rate, 4800);
        };

        const auto moving = measure (true), still = measure (false);
        check (moving > 1.8 && still < 1.2, juce::String::fromUTF8 ("cavo di modulazione LFO → cutoff: il suono cambia mentre suona (volume che varia ")
               + juce::String (moving, 1) + " volte; senza cavo " + juce::String (still, 2) + ")");
    }

    {
        // Mult: una voce del chip in due posti
        Rig rig;
        rig.playVoice (0, SidOscillator::triangle, 220.0);
        rig.playVoice (1, SidOscillator::sawtooth, 330.0);
        rig.patch.connect ({ Patchbay::chip, 0 }, { Patchbay::mult, 0 });
        rig.patch.connect ({ Patchbay::mult, 0 }, { Patchbay::output, 0 });
        rig.patch.connect ({ Patchbay::mult, 1 }, { Patchbay::output, 1 });
        rig.run (1.0);
        check (rig.left == rig.right && std::abs (frequencyOf (rig.left, rig.rate) - 220.0) < 1.0,
               "Mult: Voice 1 da sola, copiata su Left e Right (" + juce::String (frequencyOf (rig.left, rig.rate), 1) + " Hz)");
    }

    {
        // Giri chiusi: il chip entra nel Filter (base), Filter Low → VCA (base), e il cavo VCA → cutoff del Filter
        // chiude il giro. Si trova, suona, e con risonanza alta e modulazione forte non esplode (i moduli si piegano
        // ai loro limiti)
        Rig rig;
        rig.playVoice (0, SidOscillator::sawtooth, 110.0);
        rig.patch.connect ({ Patchbay::vca, 0 }, { Patchbay::filter, 1 });
        rig.patch.connect ({ Patchbay::filter, 1 }, { Patchbay::output, 0 });
        rig.patch.module (Patchbay::filter).setParam (Patch::FilterModule::resonance, 0.95f);
        rig.patch.module (Patchbay::filter).setParam (Patch::FilterModule::modAmount, 1.0f);
        const auto loops = rig.patch.feedbackConnections();
        rig.run (3.0);
        const auto found = loops.size() == 1 && loops[0].to == Jack { Patchbay::filter, 1 } && ! loops[0].normal;
        const auto sounding = rms (rig.left, 4800, rig.left.size());

        // E un modulo che si legge da solo
        rig.patch.connect ({ Patchbay::mult, 0 }, { Patchbay::mult, 0 });
        const auto self = rig.patch.feedbackConnections().size() == 2;
        rig.run (1.0);

        check (found && self && sounding > 0.01 && allFinite (rig.left, 4.0f), juce::String::fromUTF8 ("giri chiusi trovati (VCA → cutoff del Filter, "
               "Mult su sé stesso): il giro suona (") + juce::String (sounding, 3) + "), con 16 campioni di ritardo, e resta nei limiti");
    }

    {
        // La tastiera: Keys Gate → Envelope → VCA (CV), Keys Pitch → Oscillator
        Rig rig;
        rig.playVoice (0, SidOscillator::sawtooth, 110.0);
        auto& vcaModule = rig.patch.module (Patchbay::vca);
        vcaModule.setParam (Patch::VcaModule::levelParam, 0.0f);
        rig.patch.connect ({ Patchbay::envelope, 0 }, { Patchbay::vca, 1 });
        rig.patch.connect ({ Patchbay::vca, 0 }, { Patchbay::output, 0 });
        rig.patch.module (Patchbay::filter).setParam (Patch::FilterModule::cutoff, 20000.0f);
        rig.patch.module (Patchbay::envelope).setParam (Patch::EnvelopeModule::release, 50.0f);
        rig.run (1.0, [] (double t) { return std::pair { t > 0.2 && t < 0.6 ? 1.0f : 0.0f, 0.0f }; });
        const auto during = rms (rig.left, (size_t) (rig.rate * 0.3), (size_t) (rig.rate * 0.6));
        const auto after = rms (rig.left, (size_t) (rig.rate * 0.8), (size_t) (rig.rate * 1.0));
        const auto before = rms (rig.left, (size_t) (rig.rate * 0.05), (size_t) (rig.rate * 0.2));
        check (during > 0.1 && after < 0.001 && before < 0.001, juce::String::fromUTF8 ("Keys Gate → Envelope → VCA: suona solo col tasto giù (")
               + juce::String (during, 3) + ", dopo " + juce::String (after, 5) + ")");

        Rig osc;
        osc.chip.writeRegister (0x18, 0x00);
        osc.patch.connect ({ Patchbay::oscillator, 0 }, { Patchbay::output, 0 });
        osc.run (1.0, [] (double) { return std::pair { 1.0f, 0.0f }; });
        const auto c4 = frequencyOf (osc.left, osc.rate);
        osc.clear();
        osc.run (1.0, [] (double) { return std::pair { 1.0f, 1.0f }; });
        const auto c5 = frequencyOf (osc.left, osc.rate);
        check (std::abs (c4 - 261.63) < 1.0 && std::abs (c5 - 523.25) < 1.5, juce::String::fromUTF8 ("Keys Pitch → Oscillator: 0 = Do centrale (") + juce::String (c4, 1)
               + " Hz), 1 = un'ottava sopra (" + juce::String (c5, 1) + " Hz)");
    }

    {
        // L'inviluppo della patchbay: attack di 10 ms arriva a 1 in 10 ms
        Patch::EnvelopeModule env;
        env.prepare (48000.0);
        env.resetParams();
        env.setParam (Patch::EnvelopeModule::attack, 10.0f);
        env.setParam (Patch::EnvelopeModule::sustain, 1.0f);
        float gate[Patch::subBlock], value[Patch::subBlock];
        std::fill (std::begin (gate), std::end (gate), 1.0f);
        const float* in[] { gate };
        float* outs[] { value };
        int samples = 0;

        while (samples < 48000)
        {
            env.process (in, outs, Patch::subBlock);
            const auto hit = std::find_if (std::begin (value), std::end (value), [] (float v) { return v >= 1.0f; });

            if (hit != std::end (value))
            {
                samples += (int) (hit - std::begin (value));
                break;
            }

            samples += Patch::subBlock;
        }

        check (std::abs (samples / 48.0 - 10.0) < 0.5, "Envelope: attack di 10 ms arriva in cima in " + juce::String (samples / 48.0, 2) + " ms");
    }

    {
        // Cambiare i cavi mentre suona: un altro thread attacca e stacca 3000 volte, il suono resta sano
        Rig rig;
        rig.playVoice (0, SidOscillator::sawtooth, 110.0);
        std::atomic<bool> running { true };
        std::thread hands ([&rig, &running]
        {
            int i = 0;

            while (running.load() && i < 3000)
            {
                rig.patch.connect ({ i % 2 == 0 ? Patchbay::vca : Patchbay::lfo, 0 }, { Patchbay::output, 0 });
                rig.patch.connect ({ Patchbay::filter, i % 3 }, { Patchbay::vca, 0 });
                rig.patch.disconnectInput ({ Patchbay::output, 0 });
                ++i;
            }
        });

        rig.run (5.0);
        running.store (false);
        hands.join();
        check (allFinite (rig.left, 4.0f) && rig.left.size() == (size_t) (rig.rate * 5.0), "cavi cambiati da un altro thread mentre suona: nessun problema");
    }

    {
        // Quanto costa la patchbay (senza il chip): tutti i moduli, qualche cavo, 10 secondi
        Rig rig;
        rig.patch.connect ({ Patchbay::lfo, 0 }, { Patchbay::filter, 1 });
        rig.patch.connect ({ Patchbay::vca, 0 }, { Patchbay::output, 0 });
        rig.patch.connect ({ Patchbay::oscillator, 0 }, { Patchbay::mult, 0 });
        std::vector<float> l ((size_t) block), r ((size_t) block);
        const auto start = std::chrono::steady_clock::now();

        for (int done = 0; done < (int) (rig.rate * 10.0); done += block)
            rig.patch.process (block, l.data(), r.data());

        const auto ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
        std::cout << "  costo, la patchbay per 10 secondi: " << juce::roundToInt (ms) << " ms (" << juce::String (ms / 100.0, 2) << "% di un core)\n";
        check (ms < 1000.0, "la patchbay costa meno del 10% di un core");
    }

    {
        // Da ascoltare
        bool written = true;

        // L'LFO muove il filtro della patchbay su un basso del chip
        {
            Rig rig (TestAudio::sampleRate);
            rig.playVoice (0, SidOscillator::sawtooth, 55.0);
            rig.playVoice (1, SidOscillator::pulse, 110.0, 0x400);
            rig.patch.connect ({ Patchbay::vca, 0 }, { Patchbay::output, 0 });
            rig.patch.connect ({ Patchbay::lfo, 0 }, { Patchbay::filter, 1 });
            rig.patch.module (Patchbay::filter).setParam (Patch::FilterModule::cutoff, 700.0f);
            rig.patch.module (Patchbay::filter).setParam (Patch::FilterModule::resonance, 0.7f);
            rig.patch.module (Patchbay::filter).setParam (Patch::FilterModule::modAmount, 0.5f);
            rig.patch.module (Patchbay::lfo).setParam (Patch::LfoModule::rate, 3.0f);
            rig.run (5.0);
            for (auto& s : rig.left) s *= 0.5f;
            written = TestAudio::writeWav ("patch-01-lfo-filter", rig.left) && written;
        }

        // Un accordo del chip che suona solo col tasto: Keys → Envelope → VCA
        {
            Rig rig (TestAudio::sampleRate);
            rig.playVoice (0, SidOscillator::sawtooth, 130.81);
            rig.playVoice (1, SidOscillator::pulse, 155.56, 0x600);
            rig.playVoice (2, SidOscillator::triangle, 196.0);
            rig.patch.module (Patchbay::vca).setParam (Patch::VcaModule::levelParam, 0.0f);
            rig.patch.connect ({ Patchbay::envelope, 0 }, { Patchbay::vca, 1 });
            rig.patch.connect ({ Patchbay::vca, 0 }, { Patchbay::output, 0 });
            rig.patch.module (Patchbay::filter).setParam (Patch::FilterModule::modAmount, 0.6f); // anche il cutoff segue l'inviluppo
            rig.patch.module (Patchbay::filter).setParam (Patch::FilterModule::cutoff, 400.0f);
            rig.patch.module (Patchbay::envelope).setParam (Patch::EnvelopeModule::decay, 250.0f);
            rig.patch.module (Patchbay::envelope).setParam (Patch::EnvelopeModule::sustain, 0.3f);
            rig.run (4.0, [] (double t) { return std::pair { std::fmod (t, 0.5) < 0.25 ? 1.0f : 0.0f, 0.0f }; });
            for (auto& s : rig.left) s *= 0.6f;
            written = TestAudio::writeWav ("patch-02-keys-envelope-vca", rig.left) && written;
        }

        // Un giro chiuso sul chip: Chip mix → Filter → VCA → di nuovo nel cutoff del Filter (il filtro che si muove
        // col suono che esce da lui stesso), risonante; l'LFO muove il volume del giro
        {
            Rig rig (TestAudio::sampleRate);
            rig.playVoice (0, SidOscillator::pulse, 82.41, 0x300);
            rig.patch.connect ({ Patchbay::vca, 0 }, { Patchbay::filter, 1 });
            rig.patch.connect ({ Patchbay::filter, 1 }, { Patchbay::output, 0 });
            rig.patch.connect ({ Patchbay::lfo, 0 }, { Patchbay::vca, 1 });
            rig.patch.module (Patchbay::filter).setParam (Patch::FilterModule::cutoff, 900.0f);
            rig.patch.module (Patchbay::filter).setParam (Patch::FilterModule::resonance, 0.8f);
            rig.patch.module (Patchbay::filter).setParam (Patch::FilterModule::modAmount, 0.6f);
            rig.patch.module (Patchbay::lfo).setParam (Patch::LfoModule::rate, 0.4f);
            rig.patch.module (Patchbay::vca).setParam (Patch::VcaModule::levelParam, 0.5f);
            rig.patch.module (Patchbay::vca).setParam (Patch::VcaModule::cvAmount, 0.5f);
            rig.run (5.0);
            for (auto& s : rig.left) s *= 0.9f;
            written = TestAudio::writeWav ("patch-03-feedback-loop", rig.left) && written;
        }

        // L'oscillatore 3 del chip fa FM sull'oscillatore della patchbay
        {
            Rig rig (TestAudio::sampleRate);
            rig.playVoice (2, SidOscillator::triangle, 3.0);
            rig.chip.writeRegister (0x18, 0x8f); // la voce 3 fa solo da modulazione
            rig.patch.connect ({ Patchbay::chip, 5 }, { Patchbay::oscillator, 1 }); // Osc 3 → FM
            rig.patch.connect ({ Patchbay::oscillator, 0 }, { Patchbay::output, 0 });
            rig.patch.module (Patchbay::oscillator).setParam (Patch::OscillatorModule::fmAmount, 1.0f);
            rig.patch.module (Patchbay::oscillator).setParam (Patch::OscillatorModule::wave, 3.0f);
            rig.run (4.0, [] (double) { return std::pair { 1.0f, -1.0f }; });
            for (auto& s : rig.left) s *= 0.3f;
            written = TestAudio::writeWav ("patch-04-chip-osc3-fm", rig.left) && written;
        }

        check (written, "WAV da ascoltare scritti in " + TestAudio::folder().getFullPathName());
    }
}
