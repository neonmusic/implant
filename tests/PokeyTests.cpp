// Test di POKEY: i contatori polinomiali (lunghezza, la sequenza a 4 bit registrata sul chip vero), le frequenze a 64 kHz,
// 15 kHz, 1,79 MHz e a 16 bit (NTSC e PAL), l'uscita solo positiva, il volume e il "solo volume", la saturazione del
// piedino, le distorsioni (il 5 bit che lascia passare metà dei giri, il rumore), il filtro passa-alto, STIMER e SKCTL,
// quanto costa. Scrive i WAV da ascoltare.

#include "../src/chips/pokey/PokeyChip.h"
#include "TestAudio.h"
#include "TestCheck.h"

#include <chrono>
#include <cmath>

namespace
{
    static constexpr double rate = 48000.0;
    static constexpr int block = 512;

    struct Take { std::vector<float> voice[4], osc[4], mix; };

    Take record (PokeyChip& chip, double seconds, double sampleRate = rate)
    {
        Take out;
        const auto total = (int) (seconds * sampleRate);

        for (int done = 0; done < total; done += block)
        {
            const auto n = std::min (block, total - done);
            chip.process (0, n);

            for (int c = 0; c < 4; ++c)
            {
                out.voice[c].insert (out.voice[c].end(), chip.voiceOutput (c), chip.voiceOutput (c) + n);
                out.osc[c].insert (out.osc[c].end(), chip.oscillatorOutput (c), chip.oscillatorOutput (c) + n);
            }

            out.mix.insert (out.mix.end(), chip.mixOutput(), chip.mixOutput() + n);
        }

        return out;
    }

    double meanOf (const std::vector<float>& x, size_t skip)
    {
        double mean = 0.0;

        for (size_t n = skip; n < x.size(); ++n)
            mean += x[n];

        return mean / (double) (x.size() - skip);
    }

    double frequencyOf (const std::vector<float>& x, double sampleRate = rate)
    {
        const auto skip = (size_t) (sampleRate * 0.1);
        const auto mean = meanOf (x, skip);
        int crossings = 0;

        for (size_t n = skip + 1; n < x.size(); ++n)
            if (x[n - 1] < mean && x[n] >= mean)
                ++crossings;

        return crossings / ((double) (x.size() - skip) / sampleRate);
    }

    double acRms (const std::vector<float>& x)
    {
        const auto skip = (size_t) (rate * 0.1);
        const auto mean = meanOf (x, skip);
        double sum = 0.0;

        for (size_t n = skip; n < x.size(); ++n)
            sum += (x[n] - mean) * (x[n] - mean);

        return std::sqrt (sum / (double) (x.size() - skip));
    }

    bool near (double a, double b, double tolerance) { return std::abs (a - b) <= tolerance * b; }

    PokeyChip& setUp (PokeyChip& chip, double clock = PokeyClock::ntsc, double sampleRate = rate)
    {
        chip.setClock (clock);
        chip.prepare (sampleRate, block);
        return chip;
    }

    void write (PokeyChip& chip, uint8_t address, int value) { chip.writeRegister (address, (uint8_t) value); }
}

void runPokeyTests()
{
    std::cout << "\nPOKEY\n";

    // I contatori polinomiali: il giro più lungo possibile (il 4 e il 5 bit saltano "tutti 1": uno di meno)
    for (const auto bits : { 4, 5, 9, 17 })
    {
        const auto length = PokeyChip::polyLength (bits);
        int ones = 0;

        for (int i = 0; i < length; ++i)
            ones += PokeyChip::polyBit (bits, i) ? 1 : 0;

        bool shorter = false;

        if (bits <= 9)
            for (int period = 1; period < length && ! shorter; ++period)
                if (length % period == 0)
                {
                    bool same = true;

                    for (int i = 0; i < length && same; ++i)
                        same = PokeyChip::polyBit (bits, i) == PokeyChip::polyBit (bits, i + period);

                    shorter = same;
                }

        check (ones == (bits <= 5 ? (length - 1) / 2 : (length + 1) / 2) && ! shorter,
               "contatore a " + juce::String (bits) + " bit: giro di " + juce::String (length) + ", " + juce::String (ones) + " uni");
    }

    {
        // La sequenza a 4 bit registrata su un chip vero (Plogue, 2009): 000011101100101, a partire da un punto qualsiasi
        const juce::String recorded ("000011101100101");
        juce::String ours;

        for (int i = 0; i < 15; ++i)
            ours << (PokeyChip::polyBit (4, i) ? "1" : "0");

        check ((ours + ours).contains (recorded), "il 4 bit dà la sequenza del chip vero (" + ours + ")");
    }

    // Le frequenze del tono puro (AUDC $Ax), sull'uscita del canale
    struct Case { const char* name; double clock; int audctl; int channel; int f1; int f2; double expected; };
    const Case cases[] {
        { "64 kHz, AUDF 71 (NTSC)", PokeyClock::ntsc, 0x00, 0, 71, 0, PokeyClock::ntsc / 28.0 / (2.0 * 72.0) },
        { "64 kHz, AUDF 71 (PAL)", PokeyClock::pal, 0x00, 0, 71, 0, PokeyClock::pal / 28.0 / (2.0 * 72.0) },
        { "15 kHz, AUDF 17", PokeyClock::ntsc, Pokey::clock15, 2, 17, 0, PokeyClock::ntsc / 114.0 / (2.0 * 18.0) },
        { "1,79 MHz canale 1, AUDF 255", PokeyClock::ntsc, Pokey::fast1, 0, 255, 0, PokeyClock::ntsc / (2.0 * 259.0) },
        { "1,79 MHz canale 3, AUDF 200", PokeyClock::ntsc, Pokey::fast3, 2, 200, 0, PokeyClock::ntsc / (2.0 * 204.0) },
        { "16 bit 1+2 a 1,79 MHz (440 Hz)", PokeyClock::ntsc, Pokey::fast1 | Pokey::join12, 1, 2025 & 255, 2025 >> 8,
          PokeyClock::ntsc / (2.0 * (2025 + 7)) },
        { "16 bit 3+4 a 64 kHz (55 Hz)", PokeyClock::ntsc, Pokey::join34, 3, 580 & 255, 580 >> 8,
          PokeyClock::ntsc / 28.0 / (2.0 * 581.0) },
    };

    for (const auto& c : cases)
    {
        PokeyChip chip;
        setUp (chip, c.clock);
        write (chip, Pokey::audctl, c.audctl);
        const auto low = (c.audctl & (Pokey::join12 | Pokey::join34)) ? c.channel - 1 : c.channel;
        write (chip, Pokey::audf (low), c.f1);

        if (low != c.channel)
            write (chip, Pokey::audf (c.channel), c.f2);

        write (chip, Pokey::audc (c.channel), 0xa8);
        write (chip, Pokey::stimer, 0);
        const auto measured = frequencyOf (record (chip, 1.5).voice[c.channel]);
        const auto period = chip.periodOf (c.channel);
        check (near (measured, c.expected, 0.01) && near (c.clock / (2.0 * period), c.expected, 1.0e-6),
               juce::String::fromUTF8 (c.name) + ": " + juce::String (measured, 1) + " Hz (atteso " + juce::String (c.expected, 1) + ")");
    }

    {
        // Solo positiva, col volume: una corrente da 0 al volume
        PokeyChip chip;
        setUp (chip);
        write (chip, Pokey::audf (0), 71);
        write (chip, Pokey::audc (0), 0xa0 | 12);
        const auto take = record (chip, 0.5);
        const auto [lo, hi] = std::minmax_element (take.voice[0].begin() + 4800, take.voice[0].end());
        // (il filtro anti-sporco fa un piccolo rimbalzo sui fronti, come ogni quadra senza sporco)
        check (*lo > -0.1f && *hi > 0.75f && *hi < 0.9f, "tono puro solo positivo, volume 12 = 0,8 (" + juce::String (*lo, 3) + " … "
                                                            + juce::String (*hi, 3) + ")");
        check (near (meanOf (take.voice[0], 4800), 0.4, 0.03), "metà del tempo acceso: media 0,4");
    }

    {
        // Solo volume: l'uscita è il volume, fermo (i campioni scritti a mano)
        PokeyChip chip;
        setUp (chip);
        write (chip, Pokey::audc (2), 0x10 | 9);
        const auto take = record (chip, 0.2);
        check (std::abs (take.voice[2].back() - 0.6f) < 0.001f && acRms (take.voice[2]) < 0.001, "solo volume: fermo a 9/15");
    }

    {
        // Il piedino: un canale a 15 fa 0,4, quattro fanno 1; la somma si schiaccia ma sale sempre
        bool rising = true;

        for (int s = 1; s <= 60; ++s)
            rising = rising && PokeyChip::pinOutput (s) > PokeyChip::pinOutput (s - 1);

        check (std::abs (PokeyChip::pinOutput (15) - 0.4f) < 1.0e-6f && std::abs (PokeyChip::pinOutput (60) - 1.0f) < 1.0e-6f && rising
                   && PokeyChip::pinOutput (0) <= 0.0f,
               "piedino: 0 → 0, un canale a 15 → 0,4, quattro → 1, sempre in salita");

        PokeyChip chip;
        setUp (chip);

        for (int c = 0; c < 4; ++c)
            write (chip, Pokey::audc (c), 0x1f);

        const auto all = record (chip, 0.1).mix.back();
        write (chip, Pokey::audc (1), 0x10);
        write (chip, Pokey::audc (2), 0x10);
        write (chip, Pokey::audc (3), 0x10);
        const auto one = record (chip, 0.1).mix.back();
        check (std::abs (all - 1.0f) < 0.001f && std::abs (one - 0.4f) < 0.001f, "Chip mix: quattro canali a 15 = 1, uno = 0,4");
    }

    {
        // Le distorsioni, contando i cambi dell'uscita rispetto al tono puro (stessi giri: 659 al secondo; AUDF 96 = 97 × 28
        // colpi, che non hanno fattori in comune con 15 e 31: così i giri leggono tutti i punti dei contatori).
        // Col 5 bit passa solo un giro ogni 16 su 31; col rumore a 17 bit l'uscita cambia una volta su due.
        const auto crossings = [] (int audc)
        {
            PokeyChip chip;
            setUp (chip);
            write (chip, Pokey::audf (0), 96);
            write (chip, Pokey::audc (0), audc | 10);
            return frequencyOf (record (chip, 4.0).voice[0]);
        };

        const auto pure = crossings (0xa0);
        const auto gated = crossings (0x20);
        const auto noise = crossings (0x80);
        const auto poly4 = crossings (0xc0);

        // Il 4 bit: quante volte sale in 15 giri del canale (ognuno 97 × 28 colpi più avanti)
        int risesPoly4 = 0;

        for (int i = 0; i < 15; ++i)
        {
            const auto now = PokeyChip::polyBit (4, i * 2716), next = PokeyChip::polyBit (4, (i + 1) * 2716);
            risesPoly4 += (! now && next) ? 1 : 0;
        }

        const auto expectedPoly4 = pure * 2.0 * risesPoly4 / 15.0;
        check (near (pure, PokeyClock::ntsc / 28.0 / 194.0, 0.01), "distorsione $A: tono puro a " + juce::String (pure, 1) + " Hz");
        check (near (gated / pure, 15.0 / 31.0, 0.03), "distorsione $2: il 5 bit lascia passare 15 giri su 31 ("
                                                         + juce::String (gated / pure, 3) + ")");
        check (near (noise / pure, 0.5, 0.06), "distorsione $8: rumore a 17 bit, cambia un giro su due (" + juce::String (noise / pure, 3) + ")");
        check (near (poly4, expectedPoly4, 0.04), "distorsione $C: il 4 bit, " + juce::String (poly4, 1) + " salite al secondo (attese "
                                                    + juce::String (expectedPoly4, 1) + ")");

        // Il 9 bit al posto del 17: rumore anche lui. A 64 kHz i giri (multipli di 28) e il suo giro di 511 hanno in comune
        // il 7, così legge solo 73 punti e suona "intonato": qui 16 bit a 1,79 MHz, 2711 colpi (primo), legge tutto
        const auto joined = [] (int audctl, int audc)
        {
            PokeyChip chip;
            setUp (chip);
            write (chip, Pokey::audctl, Pokey::fast1 | Pokey::join12 | audctl);
            write (chip, Pokey::audf (0), (2711 - 7) & 255);
            write (chip, Pokey::audf (1), (2711 - 7) >> 8);
            write (chip, Pokey::audc (1), audc);
            return frequencyOf (record (chip, 4.0).voice[1]);
        };

        const auto ratio9 = joined (Pokey::poly9, 0x8a) / joined (0, 0xaa);
        check (near (ratio9, 0.5, 0.06), "AUDCTL bit 7: il rumore a 9 bit, cambia un giro su due (" + juce::String (ratio9, 3) + ")");
    }

    {
        // Il filtro passa-alto: 1 e 3 alla stessa frequenza → il canale 1 resta fermo; 3 appena diverso → suona
        const auto filtered = [] (int f3)
        {
            PokeyChip chip;
            setUp (chip);
            write (chip, Pokey::audctl, Pokey::filter1by3);
            write (chip, Pokey::audf (0), 71);
            write (chip, Pokey::audf (2), f3);
            write (chip, Pokey::audc (0), 0xaf);
            write (chip, Pokey::stimer, 0);
            return acRms (record (chip, 1.0).voice[0]);
        };

        const auto same = filtered (71), apart = filtered (73);
        check (same < 0.02 && apart > 0.2, "filtro 1 da 3: stessa frequenza fermo (" + juce::String (same, 3) + "), diversa suona ("
                                           + juce::String (apart, 3) + ")");
    }

    {
        // STIMER: due canali con lo stesso AUDF ripartono in fase
        PokeyChip chip;
        setUp (chip);
        write (chip, Pokey::audf (0), 50);
        write (chip, Pokey::audc (0), 0xa8);
        record (chip, 0.0123);
        write (chip, Pokey::audf (1), 50);
        write (chip, Pokey::audc (1), 0xa8);
        write (chip, Pokey::stimer, 0);
        const auto take = record (chip, 0.2);
        float worst = 0.0f;

        for (size_t n = 200; n < take.voice[0].size(); ++n) // dopo il filtro anti-sporco, che ricorda il suono di prima
            worst = std::max (worst, std::abs (take.voice[0][n] - take.voice[1][n]));

        check (worst < 1.0e-5f, "STIMER: due canali uguali ripartono insieme");

        // SKCTL a zero: il chip si ferma
        write (chip, Pokey::skctl, 0);
        check (acRms (record (chip, 0.3).voice[0]) < 0.001, "SKCTL bit 0-1 a zero: il chip è fermo");
        const auto randomStill = chip.readRegister (Pokey::random);
        write (chip, Pokey::skctl, 3);
        record (chip, 0.001);
        check (randomStill != chip.readRegister (Pokey::random) || randomStill != chip.readRegister (Pokey::random),
               "SKCTL acceso: RANDOM cambia");
    }

    {
        // Saltare i colpi dove non succede niente dà lo stesso suono, campione per campione, del chip un colpo alla volta:
        // tutti i modi (64 e 15 kHz, 1,79 MHz, 16 bit, filtri, 9 bit, STIMER), cambiati mentre suona
        const auto play = [] (bool skipping)
        {
            PokeyChip chip;
            setUp (chip);
            chip.setSkipping (skipping);
            std::vector<float> all;
            const int settings[][3] { { 0x00, 0xa8, 0x2a }, { Pokey::fast1 | Pokey::filter1by3, 0x0a, 0xc6 },
                                      { Pokey::join12 | Pokey::fast1 | Pokey::poly9, 0x8c, 0x4a },
                                      { Pokey::clock15 | Pokey::join34 | Pokey::filter2by4, 0x2c, 0xa9 },
                                      { Pokey::fast3 | Pokey::join34 | Pokey::fast1, 0xaa, 0x1f } };
            int step = 0;

            for (const auto& set : settings)
            {
                write (chip, Pokey::audctl, set[0]);

                for (int c = 0; c < 4; ++c)
                {
                    write (chip, Pokey::audf (c), 17 + 37 * c + step * 11);
                    write (chip, Pokey::audc (c), c % 2 == 0 ? set[1] : set[2]);
                }

                if (step == 2)
                    write (chip, Pokey::stimer, 0);

                const auto take = record (chip, 0.15);

                for (int c = 0; c < 4; ++c)
                    all.insert (all.end(), take.voice[c].begin(), take.voice[c].end());

                all.insert (all.end(), take.mix.begin(), take.mix.end());
                ++step;
            }

            return all;
        };

        const auto fastWay = play (true), slowWay = play (false);
        float worst = 0.0f;

        for (size_t n = 0; n < fastWay.size(); ++n)
            worst = std::max (worst, std::abs (fastWay[n] - slowWay[n]));

        check (fastWay.size() == slowWay.size() && worst < 1.0e-5f, "i colpi saltati danno lo stesso suono del chip colpo per colpo (differenza "
                                                                      + juce::String (worst, 7) + ")");
    }

    {
        // Quanto costa: quattro canali che suonano (uno a 1,79 MHz), 10 secondi
        PokeyChip chip;
        setUp (chip);
        write (chip, Pokey::audctl, Pokey::fast1);

        for (int c = 0; c < 4; ++c)
        {
            write (chip, Pokey::audf (c), 40 + c * 13);
            write (chip, Pokey::audc (c), (c == 1 ? 0x80 : 0xa0) | 8);
        }

        const auto start = std::chrono::steady_clock::now();

        for (int done = 0; done < (int) (rate * 10.0); done += block)
            chip.process (0, block);

        const auto ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
        std::cout << "  costo, un POKEY per 10 secondi: " << juce::roundToInt (ms) << " ms (" << juce::String (ms / 100.0, 2) << "% di un core)\n";
        check (ms < 1000.0, "un POKEY costa meno del 10% di un core");
    }

    {
        // Da ascoltare (44.1 kHz). Il condensatore toglie la continua, come all'uscita del computer
        static constexpr double wavRate = TestAudio::sampleRate;
        bool written = true;
        auto save = [&written] (const juce::String& name, std::vector<float> samples, float gain)
        {
            for (auto& s : samples)
                s *= gain;

            written = TestAudio::writeWav (name, TestAudio::c64Output (samples)) && written;
        };

        auto append = [] (std::vector<float>& to, const std::vector<float>& part) { to.insert (to.end(), part.begin(), part.end()); };

        // Un tono puro a 64 kHz (444 Hz: la scala a 8 bit è storta)
        {
            PokeyChip chip;
            setUp (chip, PokeyClock::ntsc, wavRate);
            write (chip, Pokey::audf (0), 71);
            write (chip, Pokey::audc (0), 0xaa);
            save ("pokey-01-pure-444", record (chip, 2.0, wavRate).voice[0], 0.7f);
        }

        // Le otto distorsioni sulla stessa nota, una dopo l'altra
        {
            PokeyChip chip;
            setUp (chip, PokeyClock::ntsc, wavRate);
            std::vector<float> samples;

            for (const auto f : { 60, 20 })
                for (int d = 0; d < 8; ++d)
                {
                    write (chip, Pokey::audf (0), f);
                    write (chip, Pokey::audc (0), (d << 5) | 10);
                    append (samples, record (chip, 0.6, wavRate).voice[0]);
                }

            save ("pokey-02-distortions", samples, 0.7f);
        }

        // Il rumore a 17 bit che sale (AUDF da 255 a 0), poi lo stesso col 9 bit
        {
            PokeyChip chip;
            setUp (chip, PokeyClock::ntsc, wavRate);
            std::vector<float> samples;

            for (const auto ctl : { 0, (int) Pokey::poly9 })
            {
                write (chip, Pokey::audctl, ctl);

                for (int f = 255; f >= 0; f -= 8)
                {
                    write (chip, Pokey::audf (0), f);
                    write (chip, Pokey::audc (0), 0x8a);
                    append (samples, record (chip, 0.08, wavRate).voice[0]);
                }
            }

            save ("pokey-03-noise-sweep", samples, 0.7f);
        }

        // Il basso "a motore": 16 bit a 1,79 MHz con il 4 bit e con 5+4 (le distorsioni dei giochi)
        {
            PokeyChip chip;
            setUp (chip, PokeyClock::ntsc, wavRate);
            write (chip, Pokey::audctl, Pokey::fast1 | Pokey::join12);
            std::vector<float> samples;

            for (const auto audc : { 0xaa, 0xca, 0x4a, 0x0a })
                for (const auto hz : { 55.0, 65.4, 73.4, 49.0 })
                {
                    const auto f16 = (int) std::lround (PokeyClock::ntsc / (2.0 * hz) - 7.0);
                    write (chip, Pokey::audf (0), f16 & 255);
                    write (chip, Pokey::audf (1), f16 >> 8);
                    write (chip, Pokey::audc (1), audc);
                    append (samples, record (chip, 0.4, wavRate).voice[1]);
                }

            save ("pokey-04-bass-16bit", samples, 0.7f);
        }

        // Il filtro passa-alto: il canale 3 si sposta piano dal canale 1, il suono "phaser" dei pad Atari
        {
            PokeyChip chip;
            setUp (chip, PokeyClock::ntsc, wavRate);
            write (chip, Pokey::audctl, Pokey::filter1by3 | Pokey::fast1 | Pokey::fast3);
            write (chip, Pokey::audf (0), 200);
            write (chip, Pokey::audc (0), 0xaa);
            std::vector<float> samples;

            for (int f = 200; f <= 212; ++f)
            {
                write (chip, Pokey::audf (2), f);
                append (samples, record (chip, 0.3, wavRate).voice[0]);
            }

            save ("pokey-05-filter", samples, 0.7f);
        }

        // Un accordo di Do maggiore sui quattro canali a 8 bit (stonato come sull'Atari), dal piedino
        {
            PokeyChip chip;
            setUp (chip, PokeyClock::ntsc, wavRate);
            const double notes[] { 261.6, 329.6, 392.0, 523.3 };

            for (int c = 0; c < 4; ++c)
            {
                write (chip, Pokey::audf (c), (int) std::lround (PokeyClock::ntsc / 28.0 / (2.0 * notes[c]) - 1.0));
                write (chip, Pokey::audc (c), 0xa8);
            }

            save ("pokey-06-chord-8bit", record (chip, 2.5, wavRate).mix, 0.9f);
        }

        // Una melodia a 16 bit (intonata) con il rumore $8 come cassa a ogni battuta
        {
            PokeyChip chip;
            setUp (chip, PokeyClock::ntsc, wavRate);
            write (chip, Pokey::audctl, Pokey::fast1 | Pokey::join12);
            const double melody[] { 261.6, 311.1, 392.0, 466.2, 392.0, 311.1, 349.2, 293.7 };
            std::vector<float> samples;

            for (int i = 0; i < 16; ++i)
            {
                const auto f16 = (int) std::lround (PokeyClock::ntsc / (2.0 * melody[i % 8]) - 7.0);
                write (chip, Pokey::audf (0), f16 & 255);
                write (chip, Pokey::audf (1), f16 >> 8);
                write (chip, Pokey::audf (3), 3);

                for (int v = 10; v >= 4; v -= 2)
                {
                    write (chip, Pokey::audc (1), 0xa0 | v);
                    write (chip, Pokey::audc (3), 0x80 | (i % 2 == 0 ? std::max (0, v * 2 - 12) : 0));
                    append (samples, record (chip, 0.05, wavRate).mix);
                }
            }

            save ("pokey-07-melody-16bit", samples, 1.2f);
        }

        // "Solo volume": un'onda scritta a mano nel volume, 16 gradini (i campioni digitali dell'Atari)
        {
            PokeyChip chip;
            setUp (chip, PokeyClock::ntsc, wavRate);
            std::vector<float> samples;

            // Un campione nuovo a circa 8 kHz (la velocità dei campioni sull'Atari), tenuto fermo in mezzo
            for (int n = 0; n < (int) (1.5 * wavRate); ++n)
            {
                const auto t = std::floor (n / wavRate * 8000.0) / 8000.0;
                const auto wave = 0.5 + 0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * t) * std::exp (-t);
                write (chip, Pokey::audc (0), 0x10 | (int) std::lround (wave * 15.0));
                append (samples, record (chip, 1.0 / wavRate + 1.0e-9, wavRate).voice[0]);
            }

            save ("pokey-08-volume-only", samples, 0.7f);
        }

        check (written, "WAV di POKEY scritti in test-wav/");
    }
}
