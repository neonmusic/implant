// Test di Paula: la velocità giusta del campione (PAL e NTSC), i gradini senza interpolazione, il volume lineare, lo
// stereo fisso, il giro col loop alla ProTracker e le interruzioni, il limite del DMA, i dati scritti a mano, il DMA che
// si ferma, i modi attach, i filtri della scheda (A500, A1200, LED), i registri a byte, quanto costa.
// Scrive i WAV da ascoltare.

#include "../src/chips/paula/PaulaChip.h"
#include "TestAudio.h"
#include "TestCheck.h"

#include <chrono>
#include <cmath>

namespace
{
    static constexpr double rate = 48000.0;
    static constexpr int block = 512;

    // Dove stanno i campioni nella chip RAM
    static constexpr uint32_t silence = 0x0000, square = 0x0100, saw = 0x0200, pulse = 0x0300, sine = 0x0400, fast = 0x0500;
    static constexpr uint32_t blockA = 0x1000, blockB = 0x2000, volumes = 0x3000;
    static constexpr uint32_t kick = 0x10000, snare = 0x20000, hat = 0x30000;

    std::vector<int8_t> wave (int length, double (*shape) (double))
    {
        std::vector<int8_t> out ((size_t) length);

        for (int i = 0; i < length; ++i)
            out[(size_t) i] = (int8_t) std::clamp ((int) std::lround (127.0 * shape ((double) i / length)), -128, 127);

        return out;
    }

    // Una batteria campionata a 8 bit, a 16574 Hz (il Do-3 di ProTracker, periodo 214)
    std::vector<int8_t> drum (int which)
    {
        static constexpr double drumRate = 16574.0;
        const auto seconds = which == 0 ? 0.30 : which == 1 ? 0.22 : 0.06;
        std::vector<int8_t> out ((size_t) (seconds * drumRate) & ~(size_t) 1);
        uint32_t noise = 0x1234567;
        double previous = 0.0;

        for (size_t n = 0; n < out.size(); ++n)
        {
            const auto t = (double) n / drumRate;
            noise = noise * 1664525u + 1013904223u;
            const auto white = (double) (noise >> 8) / (double) (1u << 24) * 2.0 - 1.0;
            double x = 0.0;

            if (which == 0)
                x = std::sin (2.0 * ChipDsp::pi * (48.0 * t + 140.0 * (1.0 - std::exp (-t * 35.0)) / 35.0)) * std::exp (-t * 10.0);
            else if (which == 1)
                x = (0.7 * white + 0.5 * std::sin (2.0 * ChipDsp::pi * 185.0 * t)) * std::exp (-t * 18.0);
            else
                x = (white - previous) * 0.6 * std::exp (-t * 60.0);

            previous = white;
            out[n] = (int8_t) std::clamp ((int) std::lround (x * 127.0), -128, 127);
        }

        return out;
    }

    void load (PaulaChip& chip)
    {
        const std::vector<int8_t> zero (2, 0);
        chip.loadMemory (silence, zero.data(), zero.size());

        const auto sq = wave (32, [] (double p) { return p < 0.5 ? 1.0 : -1.0; });
        const auto sw = wave (32, [] (double p) { return 1.0 - 2.0 * p; });
        const auto pu = wave (32, [] (double p) { return p < 0.25 ? 1.0 : -1.0; });
        const auto si = wave (32, [] (double p) { return std::sin (2.0 * ChipDsp::pi * p); });
        const auto fa = wave (4, [] (double p) { return std::sin (2.0 * ChipDsp::pi * p); });
        chip.loadMemory (square, sq.data(), sq.size());
        chip.loadMemory (saw, sw.data(), sw.size());
        chip.loadMemory (pulse, pu.data(), pu.size());
        chip.loadMemory (sine, si.data(), si.size());
        chip.loadMemory (fast, fa.data(), fa.size());

        const std::vector<int8_t> a (64, 100), b (32, -50);
        chip.loadMemory (blockA, a.data(), a.size());
        chip.loadMemory (blockB, b.data(), b.size());

        // Per il modo attach: volumi a parole, 64 e 0
        const std::vector<int8_t> v { 0, 64, 0, 0, 0, 64, 0, 0 };
        chip.loadMemory (volumes, v.data(), v.size());

        const auto k = drum (0), s = drum (1), h = drum (2);
        chip.loadMemory (kick, k.data(), k.size());
        chip.loadMemory (snare, s.data(), s.size());
        chip.loadMemory (hat, h.data(), h.size());
    }

    void setChannel (PaulaChip& chip, int ch, uint32_t address, uint32_t bytes, int period, int volume)
    {
        const auto base = PaulaRegister::channel (ch);
        chip.writeWord ((uint16_t) (base + PaulaRegister::lch), (uint16_t) (address >> 16));
        chip.writeWord ((uint16_t) (base + PaulaRegister::lcl), (uint16_t) (address & 0xffff));
        chip.writeWord ((uint16_t) (base + PaulaRegister::len), (uint16_t) (bytes / 2));
        chip.writeWord ((uint16_t) (base + PaulaRegister::per), (uint16_t) period);
        chip.writeWord ((uint16_t) (base + PaulaRegister::vol), (uint16_t) volume);
    }

    void dmaOn (PaulaChip& chip, int ch)
    {
        chip.writeWord (PaulaRegister::dmacon, (uint16_t) (PaulaRegister::set | PaulaRegister::dmaEnable | (1 << ch)));
    }

    void dmaOff (PaulaChip& chip, int ch)
    {
        chip.writeWord (PaulaRegister::dmacon, (uint16_t) (1 << ch));
    }

    // Un campione in loop su un canale
    void play (PaulaChip& chip, int ch, uint32_t address, uint32_t bytes, int period, int volume = 64)
    {
        setChannel (chip, ch, address, bytes, period, volume);
        dmaOn (chip, ch);
    }

    // Una nota alla ProTracker: il campione dall'inizio, poi il loop (o il silenzio, per un colpo solo)
    void trigger (PaulaChip& chip, int ch, uint32_t address, uint32_t bytes, int period, int volume, uint32_t loop, uint32_t loopBytes)
    {
        dmaOff (chip, ch);
        setChannel (chip, ch, address, bytes, period, volume);
        dmaOn (chip, ch);
        const auto base = PaulaRegister::channel (ch);
        chip.writeWord ((uint16_t) (base + PaulaRegister::lch), (uint16_t) (loop >> 16));
        chip.writeWord ((uint16_t) (base + PaulaRegister::lcl), (uint16_t) (loop & 0xffff));
        chip.writeWord ((uint16_t) (base + PaulaRegister::len), (uint16_t) (loopBytes / 2));
    }

    struct Take { std::vector<float> voice[4], osc[4], env[4], left, right, mix; };

    Take recordSamples (PaulaChip& chip, int total)
    {
        Take out;

        for (int done = 0; done < total; done += block)
        {
            const auto n = std::min (block, total - done);
            chip.process (0, n);

            for (int c = 0; c < 4; ++c)
            {
                out.voice[c].insert (out.voice[c].end(), chip.voiceOutput (c), chip.voiceOutput (c) + n);
                out.osc[c].insert (out.osc[c].end(), chip.oscillatorOutput (c), chip.oscillatorOutput (c) + n);
                out.env[c].insert (out.env[c].end(), chip.envelopeOutput (c), chip.envelopeOutput (c) + n);
            }

            out.left.insert (out.left.end(), chip.mixLeftOutput(), chip.mixLeftOutput() + n);
            out.right.insert (out.right.end(), chip.mixRightOutput(), chip.mixRightOutput() + n);
            out.mix.insert (out.mix.end(), chip.mixOutput(), chip.mixOutput() + n);
        }

        return out;
    }

    Take record (PaulaChip& chip, double seconds, double sampleRate = rate)
    {
        return recordSamples (chip, (int) std::lround (seconds * sampleRate));
    }

    double frequencyOf (const std::vector<float>& x)
    {
        const auto skip = (size_t) (rate * 0.1);
        int crossings = 0;

        for (size_t n = skip + 1; n < x.size(); ++n)
            if (x[n - 1] < 0.0f && x[n] >= 0.0f)
                ++crossings;

        return crossings / ((double) (x.size() - skip) / rate);
    }

    // Quanto c'è di una frequenza (ampiezza), dopo i primi 0,1 s
    double levelAt (const std::vector<float>& x, double hz)
    {
        const auto skip = (size_t) (rate * 0.1);
        double re = 0.0, im = 0.0;

        for (size_t n = skip; n < x.size(); ++n)
        {
            const auto phase = 2.0 * ChipDsp::pi * hz * (double) n / rate;
            re += x[n] * std::cos (phase);
            im += x[n] * std::sin (phase);
        }

        return 2.0 * std::sqrt (re * re + im * im) / (double) (x.size() - skip);
    }

    double peak (const std::vector<float>& x, size_t from = 0)
    {
        double p = 0.0;

        for (size_t n = from; n < x.size(); ++n)
            p = std::max (p, (double) std::abs (x[n]));

        return p;
    }

    double db (double ratio) { return 20.0 * std::log10 (std::max (ratio, 1.0e-12)); }

    PaulaChip& fresh (PaulaChip& chip, PaulaModel model = PaulaModel::a500)
    {
        chip.setModel (model);
        chip.prepare (rate, block);
        load (chip);
        return chip;
    }
}

void runPaulaTests()
{
    std::cout << "\nPaula (Amiga)\n";

    {
        // La velocità: un giro di 32 campioni, periodo 254 → clock / (254 × 32)
        for (const auto pal : { true, false })
        {
            const auto clock = pal ? PaulaClock::pal : PaulaClock::ntsc;
            PaulaChip chip;
            chip.setClock (clock);
            fresh (chip);
            play (chip, 0, square, 32, 254);
            const auto want = clock / (254.0 * 32.0), got = frequencyOf (record (chip, 1.0).osc[0]);
            check (std::abs (got - want) < 1.0, juce::String (pal ? "PAL" : "NTSC") + ": quadra a 32 campioni, periodo 254 → "
                   + juce::String (got, 1) + " Hz (deve essere " + juce::String (want, 1) + ")");
        }
    }

    {
        // Niente interpolazione: un seno di 32 campioni a 8 kHz (fondamentale 250 Hz) tiene la copia a 7750 Hz,
        // circa 30 dB sotto, come fa il campione tenuto fermo
        PaulaChip chip;
        fresh (chip);
        play (chip, 0, sine, 32, PaulaClock::periodFor (8000.0, chip.getClock()));
        const auto take = record (chip, 1.0).voice[0];
        const auto hz = chip.getClock() / PaulaClock::periodFor (8000.0, chip.getClock()) / 32.0;
        const auto relative = db (levelAt (take, hz * 31.0) / levelAt (take, hz));
        check (relative > -36.0 && relative < -24.0, juce::String::fromUTF8 ("gradini: la copia del seno sopra la frequenza del campione resta a ")
               + juce::String (relative, 1) + " dB (senza interpolazione, circa -30)");
    }

    {
        // Il volume è lineare, 0…64; il bit 6 vuol dire 64
        auto level = [] (int volume)
        {
            PaulaChip chip;
            fresh (chip);
            play (chip, 0, square, 32, 400, volume);
            return peak (record (chip, 0.3).voice[0], (size_t) (rate * 0.1));
        };

        const auto full = level (64), half = level (32), quarter = level (16), bit6 = level (0x45);
        check (std::abs (half / full - 0.5) < 0.01 && std::abs (quarter / full - 0.25) < 0.01,
               "volume lineare: 32 = " + juce::String (half / full, 3) + ", 16 = " + juce::String (quarter / full, 3) + " del 64");
        check (std::abs (bit6 - full) < 0.001, juce::String::fromUTF8 ("volume col bit 6 (0x45) = 64"));
    }

    {
        // Stereo fisso: 0 e 3 a sinistra, 1 e 2 a destra
        bool right = true;
        juce::String sides;

        for (int ch = 0; ch < 4; ++ch)
        {
            PaulaChip chip;
            fresh (chip, PaulaModel::a1200);
            play (chip, ch, square, 32, 400);
            const auto take = record (chip, 0.3);
            const auto l = peak (take.left, (size_t) (rate * 0.1)), r = peak (take.right, (size_t) (rate * 0.1));
            const auto onLeft = ch == 0 || ch == 3;
            right = right && (onLeft ? (l > 0.3 && r < 0.001) : (r > 0.3 && l < 0.001));
            sides << " " << ch << (l > r ? "=L" : "=R");
        }

        check (right, "stereo fisso, canali:" + sides);
    }

    {
        // Il giro alla ProTracker: parte il blocco A (64 campioni a +100), poi i registri riscritti valgono al giro
        // dopo e si ripete solo il blocco B (32 campioni a -50). Le interruzioni: alla partenza e a ogni giro
        PaulaChip chip;
        fresh (chip);
        play (chip, 0, blockA, 64, 400);
        const auto atStart = chip.takeInterrupt (0);
        const auto base = PaulaRegister::channel (0);
        chip.writeWord ((uint16_t) (base + PaulaRegister::lch), 0);
        chip.writeWord ((uint16_t) (base + PaulaRegister::lcl), (uint16_t) blockB);
        chip.writeWord ((uint16_t) (base + PaulaRegister::len), 16);

        // 64 campioni × 400 colpi = 7,2 ms
        chip.process (0, (int) (rate * 0.004));
        const auto early = chip.oscillatorOutput (0)[(int) (rate * 0.004) - 1];
        const auto afterFirst = chip.takeInterrupt (0);
        std::vector<float> later;

        for (int i = 0; i < 20; ++i)
        {
            chip.process (0, block);
            later.insert (later.end(), chip.oscillatorOutput (0), chip.oscillatorOutput (0) + block);
        }

        const auto looped = chip.takeInterrupt (0);
        bool steady = true;

        // Dai 10 ms in poi (il blocco A finisce a 7,2 ms)
        for (size_t n = (size_t) (rate * 0.006); n < later.size(); ++n)
            steady = steady && std::abs (later[n] - (-50.0f / 128.0f)) < 0.01f;

        check (atStart && ! afterFirst, "interruzione alla partenza del DMA (lì si scrive il loop)");
        check (std::abs (early - 100.0f / 128.0f) < 0.01f && steady && looped,
               "giro: prima il campione intero (" + juce::String (early * 128.0f, 0) + "), poi solo il loop (-50), con l'interruzione a ogni giro");
    }

    {
        // Il DMA non va più veloce di una parola per riga: periodo 50 suona come 113
        PaulaChip chip;
        fresh (chip);
        play (chip, 0, square, 32, 50);
        const auto want = chip.getClock() / (113.0 * 32.0), got = frequencyOf (record (chip, 1.0).osc[0]);
        check (std::abs (got - want) < 2.0, "limite del DMA: periodo 50 suona come 113 (" + juce::String (got, 0) + " Hz)");
    }

    {
        // A mano, col DMA spento: la parola scritta in AUDxDAT suona i suoi due campioni e il canale tiene l'ultimo
        PaulaChip chip;
        fresh (chip);
        const auto base = PaulaRegister::channel (2);
        chip.writeWord ((uint16_t) (base + PaulaRegister::per), 200);
        chip.writeWord ((uint16_t) (base + PaulaRegister::vol), 64);
        chip.writeWord ((uint16_t) (base + PaulaRegister::dat), 0x4060);
        chip.process (0, 64);
        const auto last = chip.oscillatorOutput (2)[63];
        check (std::abs (last - 0x60 / 128.0f) < 0.01f && chip.takeInterrupt (2),
               juce::String::fromUTF8 ("AUDxDAT a mano: suona la parola, tiene l'ultimo campione e dà l'interruzione"));
    }

    {
        // Il DMA che si ferma: il canale tiene il campione dov'era
        PaulaChip chip;
        fresh (chip);
        play (chip, 1, saw, 32, 300);
        chip.process (0, 300);
        dmaOff (chip, 1);
        chip.process (0, 400);
        const auto held = chip.oscillatorOutput (1)[399];
        bool still = true;

        for (int i = 300; i < 400; ++i)
            still = still && std::abs (chip.oscillatorOutput (1)[i] - held) < 1.0e-4f;

        check (still, "DMA spento: il canale resta fermo sull'ultimo campione (" + juce::String (held * 128.0f, 0) + ")");
    }

    {
        // Attach: il canale 0 con i suoi dati comanda il volume del canale 1 (64, 0, 64, 0… ogni 10 ms) e non suona
        PaulaChip chip;
        fresh (chip);
        play (chip, 1, square, 32, 300, 0);
        chip.writeWord (PaulaRegister::adkcon, PaulaRegister::set | 0x01); // USE0V1
        play (chip, 0, volumes, 8, 35469);
        const auto take = record (chip, 0.2);
        int high = 0, low = 0;

        for (size_t n = (size_t) (rate * 0.02); n < take.env[1].size(); ++n)
        {
            if (take.env[1][n] > 0.99f) ++high;
            if (take.env[1][n] < 0.01f) ++low;
        }

        check (high > 3000 && low > 3000 && peak (take.voice[0]) < 1.0e-6,
               "attach: il canale 0 accende e spegne il volume del canale 1 e non suona (" + juce::String (high) + " campioni a 64, "
               + juce::String (low) + " a 0)");
    }

    {
        // I filtri della scheda, a 980 Hz e a 7850 Hz (un seno di 4 campioni al periodo più corto)
        struct Board { PaulaModel model; bool led; const char* name; double wantHigh; };
        const Board boards[] { { PaulaModel::a500, false, "A500", -6.2 },
                               { PaulaModel::a1200, false, "A1200", -0.2 },
                               { PaulaModel::a500, true, "A500 + LED", -22.7 } };

        for (const auto& b : boards)
        {
            auto response = [&b] (uint32_t address, uint32_t bytes)
            {
                PaulaChip chip;
                fresh (chip, b.model);
                chip.setLedFilter (b.led);
                play (chip, 0, address, bytes, 113);
                const auto take = record (chip, 1.0);
                const auto hz = chip.getClock() / 113.0 / bytes;
                return db (levelAt (take.left, hz) / (0.5 * levelAt (take.voice[0], hz)));
            };

            const auto low = response (sine, 32), high = response (fast, 4);
            check (std::abs (low) < (b.led ? 1.0 : 0.3) && std::abs (high - b.wantHigh) < 1.0,
                   juce::String (b.name) + ": 980 Hz " + juce::String (low, 1) + " dB, 7850 Hz " + juce::String (high, 1) + " dB (dallo schema "
                   + juce::String (b.wantHigh, 1) + ")");
        }
    }

    {
        // I registri a byte (alto all'indirizzo pari, basso al dispari) fanno lo stesso delle parole
        PaulaChip words, bytes;
        fresh (words);
        fresh (bytes);
        play (words, 3, pulse, 32, 321, 40);
        const auto base = PaulaRegister::channel (3);
        auto put = [&bytes] (uint16_t address, uint16_t value)
        {
            bytes.writeRegister ((uint8_t) address, (uint8_t) (value >> 8));
            bytes.writeRegister ((uint8_t) (address + 1), (uint8_t) (value & 0xff));
        };

        put ((uint16_t) (base + PaulaRegister::lch), 0);
        put ((uint16_t) (base + PaulaRegister::lcl), (uint16_t) pulse);
        put ((uint16_t) (base + PaulaRegister::len), 16);
        put ((uint16_t) (base + PaulaRegister::per), 321);
        put ((uint16_t) (base + PaulaRegister::vol), 40);
        put (PaulaRegister::dmacon, PaulaRegister::set | PaulaRegister::dmaEnable | 0x08);
        const auto a = record (words, 0.2).voice[3], b = record (bytes, 0.2).voice[3];
        float difference = 0.0f;

        for (size_t n = 0; n < a.size(); ++n)
            difference = std::max (difference, std::abs (a[n] - b[n]));

        check (difference < 1.0e-7f && bytes.readRegister ((uint8_t) (base + PaulaRegister::per + 1)) == (321 & 0xff),
               "registri a byte uguali alle parole, e si rileggono");
    }

    {
        // Quanto costa Paula con 4 canali
        PaulaChip chip;
        fresh (chip);
        chip.setLedFilter (true);
        play (chip, 0, saw, 32, 254);
        play (chip, 1, kick, 9000, 214);
        play (chip, 2, pulse, 32, 160);
        play (chip, 3, square, 32, 508);
        const auto start = std::chrono::steady_clock::now();

        for (int done = 0; done < (int) (rate * 10.0); done += block)
            chip.process (0, block);

        const auto ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
        std::cout << "  costo, una Paula per 10 secondi: " << juce::roundToInt (ms) << " ms (" << juce::String (ms / 100.0, 2) << "% di un core)\n";
        check (ms < 1000.0, "una Paula costa meno del 10% di un core");
    }

    {
        // Da ascoltare (44.1 kHz)
        static constexpr double wavRate = TestAudio::sampleRate;
        bool written = true;
        auto stereo = [&written] (const juce::String& name, const Take& take, float gain)
        {
            auto l = take.left, r = take.right;

            for (auto& s : l) s *= gain;
            for (auto& s : r) s *= gain;

            written = TestAudio::writeWavStereo (name, l, r) && written;
        };

        auto periodForNote = [] (int midi, int bytes, double clock)
        {
            const auto hz = 440.0 * std::pow (2.0, (midi - 69) / 12.0);
            return (int) PaulaClock::periodFor (hz * bytes, clock);
        };

        // Una melodia sulla quadra a 8 bit di 32 campioni
        {
            PaulaChip chip;
            chip.setModel (PaulaModel::a500);
            chip.prepare (wavRate, block);
            load (chip);
            Take all;
            const int notes[] { 69, 72, 76, 81, 79, 76, 72, 74 };

            for (const auto note : notes)
            {
                play (chip, 0, square, 32, periodForNote (note, 32, chip.getClock()), 48);
                const auto part = record (chip, 0.25, wavRate);
                all.left.insert (all.left.end(), part.left.begin(), part.left.end());
                all.right.insert (all.right.end(), part.left.begin(), part.left.end()); // un canale solo: nel mezzo
            }

            stereo ("paula-01-square-melody", all, 1.2f);
        }

        // La stessa batteria campionata suonata a Do-1, Do-2, Do-3 (periodi 856, 428, 214): più è lenta più è sporca
        {
            PaulaChip chip;
            chip.prepare (wavRate, block);
            load (chip);
            Take all;

            for (const auto period : { 856, 428, 214 })
                for (int beat = 0; beat < 4; ++beat)
                {
                    const auto which = beat % 2 == 0 ? 0 : 1;
                    const auto address = which == 0 ? kick : snare;
                    const auto bytes = (uint32_t) drum (which).size();

                    for (int ch : { 0, 1 }) // al centro: lo stesso colpo a sinistra e a destra
                        trigger (chip, ch, address, bytes, period, 64, silence, 2);

                    const auto part = record (chip, 0.4, wavRate);
                    all.left.insert (all.left.end(), part.left.begin(), part.left.end());
                    all.right.insert (all.right.end(), part.right.begin(), part.right.end());
                }

            stereo ("paula-02-drums-at-c1-c2-c3", all, 1.6f);
        }

        // Un pezzetto alla ProTracker a 4 canali, stereo fisso: 0 basso (sinistra), 1 batteria (destra), 2 melodia
        // (destra), 3 arpeggio a ogni fotogramma (sinistra). 50 fotogrammi al secondo, 6 per riga (125 BPM).
        // Tre volte: A500, A1200, A500 col filtro LED
        struct Version { PaulaModel model; bool led; const char* name; };

        for (const auto& version : { Version { PaulaModel::a500, false, "paula-03-tracker-a500" },
                                     Version { PaulaModel::a1200, false, "paula-04-tracker-a1200" },
                                     Version { PaulaModel::a500, true, "paula-05-tracker-a500-led" } })
        {
            PaulaChip chip;
            chip.setModel (version.model);
            chip.prepare (wavRate, block);
            chip.setLedFilter (version.led);
            load (chip);

            // 64 righe: basso e batteria a ogni riga, melodia e accordi a ogni battuta
            const int roots[] { 45, 41, 48, 43 };
            const int bass[] { 0, -1, 12, 0, -1, 0, 12, -1, 0, -1, 12, 0, -1, 12, 0, 12 }; // sopra la radice, -1 = niente
            const int lead[] { 76, 0, 0, 74, 72, 0, 74, 0, 72, 0, 0, 71, 67, 0, 71, 74 };
            const int chords[][3] { { 69, 72, 76 }, { 65, 69, 72 }, { 72, 76, 79 }, { 67, 71, 74 } };
            const int beat[] { 0, 2, 2, 2, 1, 2, 2, 2, 0, 2, 0, 2, 1, 2, 2, 1 };
            const auto frame = (int) (wavRate / 50.0);
            Take all;
            int leadVolume = 0;

            for (int row = 0; row < 64; ++row)
            {
                const auto bar = row / 16, step = row % 16;

                if (bass[step] >= 0)
                    trigger (chip, 0, saw, 32, periodForNote (roots[bar] + bass[step], 32, chip.getClock()), 52, saw, 32);

                const auto which = beat[step];
                const auto address = which == 0 ? kick : which == 1 ? snare : hat;
                trigger (chip, 1, address, (uint32_t) drum (which).size(), 214, which == 2 ? 34 : 64, silence, 2);

                if (bar > 0 && lead[step] != 0)
                {
                    trigger (chip, 2, pulse, 32, periodForNote (lead[step], 32, chip.getClock()), 44, pulse, 32);
                    leadVolume = 44;
                }

                for (int f = 0; f < 6; ++f)
                {
                    // L'arpeggio (l'effetto 0xy): una nota dell'accordo a ogni fotogramma, sulla quadra
                    const auto& chord = chords[bar];
                    const auto base = PaulaRegister::channel (3);

                    if (row == 0 && f == 0)
                        play (chip, 3, square, 32, periodForNote (chord[0], 32, chip.getClock()), 22);

                    chip.writeWord ((uint16_t) (base + PaulaRegister::per), (uint16_t) periodForNote (chord[(row * 6 + f) % 3], 32, chip.getClock()));

                    // La melodia scende piano (lo slide del volume)
                    if (f > 0 && leadVolume > 8)
                        chip.writeWord ((uint16_t) (PaulaRegister::channel (2) + PaulaRegister::vol), (uint16_t) --leadVolume);

                    for (int done = 0; done < frame; done += block)
                    {
                        const auto part = recordSamples (chip, std::min (block, frame - done));
                        all.left.insert (all.left.end(), part.left.begin(), part.left.end());
                        all.right.insert (all.right.end(), part.right.begin(), part.right.end());
                    }
                }
            }

            stereo (version.name, all, 1.0f);
        }

        check (written, "WAV da ascoltare scritti in " + TestAudio::folder().getFullPathName());
    }
}
