// Test dell'AY-3-8910 / YM2149: la quadra alla frequenza giusta per ogni macchina, i volumi logaritmici, l'uscita solo
// positiva, il mixer (anche il trucco dei campioni col volume), il rumore, le 16 forme dell'inviluppo, l'YM coi suoi
// 32 gradini nello stesso tempo, quanto costa. Scrive i WAV da ascoltare.

#include "../src/chips/ay/AyChip.h"
#include "TestAudio.h"
#include "TestCheck.h"

#include <chrono>
#include <set>

namespace
{
    static constexpr double rate = 48000.0;
    static constexpr int block = 512;

    void tone (AyChip& chip, int channel, double hz)
    {
        const auto period = AyClock::toneFor (hz, chip.getClock());
        chip.writeRegister ((uint8_t) (channel * 2), (uint8_t) (period & 0xff));
        chip.writeRegister ((uint8_t) (channel * 2 + 1), (uint8_t) (period >> 8));
    }

    // Uscite di qualche secondo
    struct Take { std::vector<float> voice[3], osc[3], mix; };

    Take record (AyChip& chip, double seconds, double sampleRate = rate)
    {
        Take out;
        const auto total = (int) (seconds * sampleRate);

        for (int done = 0; done < total; done += block)
        {
            const auto n = std::min (block, total - done);
            chip.process (0, n);

            for (int c = 0; c < 3; ++c)
            {
                out.voice[c].insert (out.voice[c].end(), chip.voiceOutput (c), chip.voiceOutput (c) + n);
                out.osc[c].insert (out.osc[c].end(), chip.oscillatorOutput (c), chip.oscillatorOutput (c) + n);
            }

            out.mix.insert (out.mix.end(), chip.mixOutput(), chip.mixOutput() + n);
        }

        return out;
    }

    double frequencyOf (const std::vector<float>& x, double sampleRate = rate)
    {
        const auto skip = (size_t) (sampleRate * 0.1);
        double mean = 0.0;

        for (size_t n = skip; n < x.size(); ++n)
            mean += x[n];

        mean /= (double) (x.size() - skip);
        int crossings = 0;

        for (size_t n = skip + 1; n < x.size(); ++n)
            if (x[n - 1] < mean && x[n] >= mean)
                ++crossings;

        return crossings / ((double) (x.size() - skip) / sampleRate);
    }

    // La sequenza dei livelli dell'inviluppo (senza ripetizioni) per i primi tre giri
    std::vector<int> envelopeSequence (AyModel model, int shape)
    {
        AyChip chip;
        chip.setModel (model);
        chip.prepare (rate, 1);
        chip.writeRegister (11, 10);
        chip.writeRegister (12, 0);
        chip.writeRegister (13, (uint8_t) shape);
        std::vector<int> seq { chip.envelopeStep() };

        for (int s = 0; s < (int) (rate * 0.02); ++s)
        {
            chip.process (0, 1);

            if (chip.envelopeStep() != seq.back())
                seq.push_back (chip.envelopeStep());
        }

        return seq;
    }

    // Quello che dice la tabella del datasheet: si parte salendo (ATT) o scendendo; a fine giro: senza CONT a zero
    // e fermo; con HOLD fermo sull'ultimo livello (il contrario se ALT); con ALT si cambia verso; se no si ricomincia
    std::vector<int> expectedSequence (int shape, int steps)
    {
        const auto cont = (shape & 8) != 0, att = (shape & 4) != 0, alt = (shape & 2) != 0, hold = (shape & 1) != 0;
        std::vector<int> seq;
        auto up = att;
        auto push = [&seq] (int level) { if (seq.empty() || seq.back() != level) seq.push_back (level); };

        for (int cycle = 0; cycle < 3; ++cycle)
        {
            for (int s = 0; s < steps; ++s)
                push (up ? s : steps - 1 - s);

            if (! cont)               { push (0); break; }
            if (hold)                 { push (up != alt ? steps - 1 : 0); break; }
            if (alt)                  up = ! up;
        }

        return seq;
    }
}

void runAyTests()
{
    std::cout << "\nAY-3-8910 / YM2149\n";

    {
        // La quadra: 440 Hz su ogni macchina
        juce::String heard;
        bool all = true;

        for (const auto& [name, clock] : { std::pair { "Spectrum", AyClock::spectrum }, std::pair { "CPC", AyClock::cpc },
                                           std::pair { "MSX", AyClock::msx }, std::pair { "Atari ST", AyClock::atariSt } })
        {
            AyChip chip;
            chip.setClock (clock);
            chip.prepare (rate, block);
            tone (chip, 0, 440.0);
            chip.writeRegister (7, 0x3e); // quadra A accesa
            chip.writeRegister (8, 15);
            const auto expected = clock / (16.0 * AyClock::toneFor (440.0, clock));
            const auto hz = frequencyOf (record (chip, 2.0).osc[0]);
            all = all && std::abs (hz - expected) < 0.5;
            heard << (heard.isEmpty() ? "" : ", ") << name << " " << juce::String (hz, 1);
        }

        check (all, "quadra a 440 Hz su ogni macchina (" + heard + " Hz)");
    }

    {
        // L'uscita è solo positiva: la quadra va da 0 al suo volume; la media è a metà (la continua resta)
        AyChip chip;
        chip.prepare (rate, block);
        tone (chip, 0, 220.0);
        chip.writeRegister (7, 0x3e);
        chip.writeRegister (8, 15);
        const auto voice = record (chip, 1.0).voice[0];
        const auto [low, high] = std::minmax_element (voice.begin() + 4800, voice.end());
        double mean = 0.0;

        for (size_t n = 4800; n < voice.size(); ++n)
            mean += voice[n];

        mean /= (double) (voice.size() - 4800);
        check (*low > -0.15f && *high > 0.9f && std::abs (mean - 0.5) < 0.02, juce::String::fromUTF8 ("uscita solo positiva come sul piedino: da ")
               + juce::String (*low, 2) + " a " + juce::String (*high, 2) + ", media " + juce::String (mean, 2));
    }

    {
        // I volumi: logaritmici e in salita; AY 15 = 1; YM a 1,5 dB l'uno
        bool rising = true;

        for (int i = 1; i < 16; ++i)
            rising = rising && AyChip::ayVolume (i) > AyChip::ayVolume (i - 1);

        for (int i = 1; i < 32; ++i)
            rising = rising && AyChip::ymVolume (i) > AyChip::ymVolume (i - 1);

        const auto ymStep = 20.0 * std::log10 (AyChip::ymVolume (20) / AyChip::ymVolume (19));
        const auto ayStep = 20.0 * std::log10 (AyChip::ayVolume (15) / AyChip::ayVolume (7)) / 8.0;
        check (rising && std::abs (AyChip::ayVolume (15) - 1.0f) < 1e-6f && AyChip::ayVolume (0) <= 0.0f && std::abs (ymStep - 1.5) < 0.01,
               "volumi logaritmici: AY circa " + juce::String (ayStep, 1) + " dB a gradino, YM " + juce::String (ymStep, 2) + " dB");
    }

    {
        // Mixer tutto spento: il canale dà il suo volume fisso (il trucco dei campioni scritti nel volume)
        AyChip chip;
        chip.prepare (rate, block);
        chip.writeRegister (7, 0x3f);
        chip.writeRegister (8, 12);
        const auto voice = record (chip, 0.3).voice[0];
        check (std::abs (voice.back() - AyChip::ayVolume (12)) < 0.001f, juce::String::fromUTF8 ("mixer spento: il canale dà il volume fisso (")
               + juce::String (voice.back(), 3) + juce::String::fromUTF8 (" = livello 12), così il volume può suonare campioni"));
    }

    {
        // Il rumore: tanti valori, e più il periodo è corto più è fitto
        auto noiseRate = [] (int period)
        {
            AyChip chip;
            chip.prepare (rate, block);
            chip.writeRegister (6, (uint8_t) period);
            chip.writeRegister (7, 0x37); // rumore su A, quadra spenta
            chip.writeRegister (8, 15);
            return frequencyOf (record (chip, 1.0).voice[0]);
        };

        const auto fine = noiseRate (1), coarse = noiseRate (31);
        check (fine > coarse * 4.0, "rumore: periodo 1 fitto (" + juce::String (juce::roundToInt (fine)) + " passaggi/s), periodo 31 rado ("
               + juce::String (juce::roundToInt (coarse)) + ")");
    }

    {
        // Le 16 forme dell'inviluppo, AY (16 gradini) e YM (32)
        bool all = true;
        juce::String wrong;

        for (const auto model : { AyModel::ay8910, AyModel::ym2149 })
            for (int shape = 0; shape < 16; ++shape)
            {
                const auto steps = model == AyModel::ym2149 ? 32 : 16;
                const auto got = envelopeSequence (model, shape), want = expectedSequence (shape, steps);
                const auto same = got.size() >= want.size() && std::equal (want.begin(), want.end(), got.begin());

                if (! same)
                {
                    all = false;
                    wrong << (model == AyModel::ym2149 ? " YM" : " AY") << juce::String (shape);
                }
            }

        const auto saw = envelopeSequence (AyModel::ay8910, 0x0b);
        check (all, "le 16 forme dell'inviluppo come nel datasheet, AY e YM" + (wrong.isEmpty() ? juce::String() : " (sbagliate:" + wrong + ")"));
        check (saw.back() == 15, "forma 0x0B: scende e poi resta in alto (" + juce::String (saw.back()) + ")");
    }

    {
        // Il giro dell'inviluppo dura 256 × periodo colpi di clock, per l'AY e per l'YM
        auto cycleSeconds = [] (AyModel model)
        {
            AyChip chip;
            chip.setModel (model);
            chip.prepare (rate, 1);
            const auto period = AyClock::envelopeFor (110.0, chip.getClock());
            chip.writeRegister (11, (uint8_t) (period & 0xff));
            chip.writeRegister (12, (uint8_t) (period >> 8));
            chip.writeRegister (13, 0x08); // dente di sega che si ripete
            int wraps = 0, previous = chip.envelopeStep();

            for (int s = 0; s < (int) rate; ++s)
            {
                chip.process (0, 1);

                if (chip.envelopeStep() > previous + 2)
                    ++wraps;

                previous = chip.envelopeStep();
            }

            return (double) wraps;
        };

        const auto ay = cycleSeconds (AyModel::ay8910), ym = cycleSeconds (AyModel::ym2149);
        check (std::abs (ay - 110.0) <= 1.0 && std::abs (ym - 110.0) <= 1.0, "inviluppo a 110 giri al secondo: AY " + juce::String (ay, 0)
               + ", YM " + juce::String (ym, 0) + " (il basso buzz)");
    }

    {
        // Quanto costa un AY con tre canali e il rumore
        AyChip chip;
        chip.prepare (rate, block);
        tone (chip, 0, 110.0); tone (chip, 1, 220.0); tone (chip, 2, 330.0);
        chip.writeRegister (6, 5);
        chip.writeRegister (7, 0x30);
        chip.writeRegister (8, 15); chip.writeRegister (9, 0x10); chip.writeRegister (10, 12);
        chip.writeRegister (11, 50); chip.writeRegister (13, 0x0e);
        const auto start = std::chrono::steady_clock::now();

        for (int done = 0; done < (int) (rate * 10.0); done += block)
            chip.process (0, block);

        const auto ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
        std::cout << "  costo, un AY per 10 secondi: " << juce::roundToInt (ms) << " ms (" << juce::String (ms / 100.0, 2) << "% di un core)\n";
        check (ms < 1000.0, "un AY costa meno del 10% di un core");
    }

    {
        // Da ascoltare (44.1 kHz). Il condensatore della scheda toglie la continua, come sul computer vero
        static constexpr double wavRate = TestAudio::sampleRate;
        bool written = true;
        auto save = [&written] (const juce::String& name, std::vector<float> samples, float gain)
        {
            for (auto& s : samples)
                s *= gain;

            written = TestAudio::writeWav (name, TestAudio::c64Output (samples)) && written;
        };

        // Una quadra a 440 Hz
        {
            AyChip chip;
            chip.prepare (wavRate, block);
            tone (chip, 0, 440.0);
            chip.writeRegister (7, 0x3e);
            chip.writeRegister (8, 13);
            save ("ay-01-square-440", record (chip, 2.0, wavRate).voice[0], 0.6f);
        }

        // Un accordo sui tre canali
        {
            AyChip chip;
            chip.prepare (wavRate, block);
            tone (chip, 0, 261.6); tone (chip, 1, 329.6); tone (chip, 2, 392.0);
            chip.writeRegister (7, 0x38);
            chip.writeRegister (8, 12); chip.writeRegister (9, 11); chip.writeRegister (10, 11);
            save ("ay-02-chord", record (chip, 2.5, wavRate).mix, 1.4f);
        }

        // Il rumore, che si apre
        {
            AyChip chip;
            chip.prepare (wavRate, block);
            chip.writeRegister (7, 0x37);
            chip.writeRegister (8, 13);
            std::vector<float> samples;

            for (int p = 31; p >= 1; p -= 2)
            {
                chip.writeRegister (6, (uint8_t) p);
                const auto part = record (chip, 0.15, wavRate).voice[0];
                samples.insert (samples.end(), part.begin(), part.end());
            }

            save ("ay-03-noise-opening", samples, 0.6f);
        }

        // Il basso buzz dello Spectrum: l'inviluppo a dente di sega alla frequenza della nota, poi con la quadra sopra
        for (const auto model : { AyModel::ay8910, AyModel::ym2149 })
        {
            AyChip chip;
            chip.setModel (model);
            chip.prepare (wavRate, block);
            std::vector<float> samples;
            const double notes[] { 55.0, 55.0, 65.4, 49.0 };

            for (int bar = 0; bar < 2; ++bar)
                for (const auto hz : notes)
                {
                    const auto period = AyClock::envelopeFor (hz, chip.getClock());
                    chip.writeRegister (11, (uint8_t) (period & 0xff));
                    chip.writeRegister (12, (uint8_t) (period >> 8));
                    tone (chip, 0, hz);
                    chip.writeRegister (7, bar == 0 ? 0x3f : 0x3e); // prima solo l'inviluppo, poi con la quadra
                    chip.writeRegister (8, 0x10);
                    chip.writeRegister (13, 0x08);
                    const auto part = record (chip, 0.4, wavRate).voice[0];
                    samples.insert (samples.end(), part.begin(), part.end());
                }

            save (model == AyModel::ym2149 ? "ay-04-buzz-bass-ym2149" : "ay-04-buzz-bass-ay8910", samples, 0.7f);
        }

        // Un arpeggio come nei giochi dello Spectrum: Do-Mi-Sol a ogni fotogramma (50 Hz), il volume che scende
        {
            AyChip chip;
            chip.prepare (wavRate, block);
            chip.writeRegister (7, 0x3e);
            std::vector<float> samples;
            const double chords[][3] { { 261.6, 329.6, 392.0 }, { 220.0, 261.6, 329.6 }, { 174.6, 220.0, 261.6 }, { 196.0, 246.9, 293.7 } };
            const auto frame = (int) (wavRate / 50.0);

            for (const auto& chord : chords)
                for (int f = 0; f < 25; ++f)
                {
                    tone (chip, 0, chord[f % 3] * 2.0);
                    chip.writeRegister (8, (uint8_t) std::max (4, 14 - f / 3));

                    // Un fotogramma (882 campioni) a pezzi: il chip lavora al massimo un blocco preparato alla volta
                    for (int done = 0; done < frame; done += block)
                    {
                        const auto n = std::min (block, frame - done);
                        chip.process (0, n);
                        samples.insert (samples.end(), chip.voiceOutput (0), chip.voiceOutput (0) + n);
                    }
                }

            save ("ay-05-spectrum-arpeggio", samples, 0.6f);
        }

        // Una cassa campionata a 4 bit, suonata scrivendo il volume (mixer spento), sopra l'inviluppo a triangolo
        {
            AyChip chip;
            chip.prepare (wavRate, block);
            chip.writeRegister (7, 0x3f);
            const auto envPeriod = AyClock::envelopeFor (55.0, chip.getClock());
            chip.writeRegister (11, (uint8_t) (envPeriod & 0xff));
            chip.writeRegister (12, (uint8_t) (envPeriod >> 8));
            chip.writeRegister (9, 0x10);
            chip.writeRegister (13, 0x0e);
            std::vector<float> samples;
            const auto beat = (int) (wavRate * 0.5);
            double due = 0.0;

            for (int n = 0; n < (int) (wavRate * 4.0); ++n)
            {
                due += 8000.0 / wavRate;

                if (due >= 1.0)
                {
                    due -= 1.0;
                    const auto t = (double) (n % beat) / wavRate;
                    const auto kick = std::sin (2.0 * 3.14159265 * (50.0 * t + 120.0 * (1.0 - std::exp (-t * 30.0)) / 30.0)) * std::exp (-t * 9.0);
                    chip.writeRegister (8, (uint8_t) juce::jlimit (0, 15, juce::roundToInt (7.5 + 7.5 * kick)));
                }

                chip.process (0, 1);
                samples.push_back (chip.mixOutput()[0]);
            }

            save ("ay-06-digi-kick-and-triangle-bass", samples, 1.6f);
        }

        check (written, "WAV da ascoltare scritti in " + TestAudio::folder().getFullPathName());
    }
}
