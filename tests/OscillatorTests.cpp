// Test dell'oscillatore SID: frequenza giusta, forme d'onda piene (0…4095), larghezza dell'impulso, rumore vivo,
// test bit, sync e ring; il passo da tanti cicli dà lo stesso risultato di quello ciclo per ciclo; quanto costa.
// Scrive anche i WAV da ascoltare.

#include "../src/chips/sid/SidOscillator.h"
#include "TestAudio.h"
#include "TestCheck.h"

#include <algorithm>
#include <chrono>
#include <set>

namespace
{
    static constexpr double pal = SidClock::pal;

    float toAudio (uint16_t out) { return ((float) out - 2048.0f) / 2048.0f * 0.5f; }

    // Una forma d'onda sola, a una frequenza
    std::vector<float> renderWave (uint8_t wave, double hz, uint16_t pulseWidth, double seconds)
    {
        SidOscillator osc;
        osc.setFrequency (SidClock::registerFor (hz, pal));
        osc.setPulseWidth (pulseWidth);
        osc.setControl (wave);

        return TestAudio::render (seconds, pal, [&osc] { osc.clock(); return toAudio (osc.output()); });
    }

    // Quante volte il dente di sega ricomincia: un salto in giù di più di metà dell'altezza (1.0), guardando due
    // campioni indietro, perché la media dei cicli può dividere il salto tra due campioni
    int countWraps (const std::vector<float>& samples)
    {
        int wraps = 0;

        for (size_t n = 2; n < samples.size(); ++n)
            if (samples[n - 2] - samples[n] > 0.5f)
            {
                ++wraps;
                n += 2; // lo stesso salto non si conta due volte
            }

        return wraps;
    }
}

void runOscillatorTests()
{
    std::cout << "\nOscillatore SID\n";

    {
        // 220 Hz: il registro, i giri dell'accumulatore in un secondo di clock, il dente di sega ascoltato
        const auto reg = SidClock::registerFor (220.0, pal);
        const auto exact = reg * pal / 16777216.0;
        check (std::abs (exact - 220.0) < 0.05, "registro per 220 Hz: " + juce::String (reg) + " (" + juce::String (exact, 3) + " Hz)");

        SidOscillator osc;
        osc.setFrequency (reg);
        osc.setControl (SidOscillator::sawtooth);
        int rises = 0;

        for (int c = 0; c < (int) pal * 10; ++c)
        {
            osc.clock();
            rises += osc.msbRoseLastClock() ? 1 : 0;
        }

        check (std::abs (rises / 10.0 - 220.0) < 0.2, "accumulatore: " + juce::String (rises / 10.0, 1) + " giri al secondo");

        const auto saw = renderWave (SidOscillator::sawtooth, 220.0, 0, 10.0);
        const auto heard = countWraps (saw) / 10.0;
        check (std::abs (heard - 220.0) < 0.2, "dente di sega ascoltato: " + juce::String (heard, 1) + " Hz");
    }

    {
        // Forme piene: con il registro a 4096 l'accumulatore passa per ogni valore dei 12 bit alti
        SidOscillator osc;
        osc.setFrequency (4096);
        uint32_t sawMin = 4095, sawMax = 0, triMin = 4095, triMax = 0;

        for (int c = 0; c < 4096 * 3; ++c)
        {
            osc.clock();
            osc.setControl (SidOscillator::sawtooth);
            sawMin = std::min<uint32_t> (sawMin, osc.output());
            sawMax = std::max<uint32_t> (sawMax, osc.output());
            osc.setControl (SidOscillator::triangle);
            triMin = std::min<uint32_t> (triMin, osc.output());
            triMax = std::max<uint32_t> (triMax, osc.output());
        }

        check (sawMin == 0 && sawMax == 4095, "dente di sega da 0 a 4095 (" + juce::String (sawMin) + "…" + juce::String (sawMax) + ")");
        check (triMin == 0 && triMax == 4094, "triangolo da 0 a 4094 (" + juce::String (triMin) + "…" + juce::String (triMax) + ")");
    }

    {
        // Impulso: la parte alta dura (4096 - larghezza) / 4096
        for (const auto width : { 0x400, 0x800, 0xc00 })
        {
            SidOscillator osc;
            osc.setFrequency (4096);
            osc.setPulseWidth ((uint16_t) width);
            osc.setControl (SidOscillator::pulse);
            int high = 0;

            for (int c = 0; c < 4096 * 4; ++c)
            {
                osc.clock();
                high += osc.output() == 0xfff ? 1 : 0;
            }

            const auto measured = high / (4096.0 * 4.0), expected = (4096 - width) / 4096.0;
            check (std::abs (measured - expected) < 0.001, "impulso largo " + juce::String::toHexString (width) + ": alto per il "
                   + juce::String (measured * 100.0, 1) + "% (atteso " + juce::String (expected * 100.0, 1) + "%)");
        }
    }

    {
        // Rumore: tanti valori diversi, in media a metà, il registro non si ferma mai a zero
        SidOscillator osc;
        osc.setFrequency (SidClock::registerFor (2000.0, pal));
        osc.setControl (SidOscillator::noise);
        std::set<uint16_t> values;
        double sum = 0.0;
        bool stuck = false;
        const int cycles = (int) pal;

        for (int c = 0; c < cycles; ++c)
        {
            osc.clock();
            values.insert (osc.output());
            sum += osc.output();
            stuck = stuck || osc.getNoiseRegister() == 0;
        }

        const auto mean = sum / cycles;
        check (values.size() > 200 && ! stuck, "rumore: " + juce::String ((int) values.size()) + " valori diversi, il registro non si ferma");
        check (std::abs (mean - 2040.0) < 150.0, juce::String::fromUTF8 ("rumore: media a metà (") + juce::String (mean, 0) + ")");

        // Ripartire dal test bit dà sempre lo stesso rumore
        auto firstValues = [&osc]
        {
            osc.setControl (SidOscillator::test | SidOscillator::noise);
            osc.setControl (SidOscillator::noise);
            std::vector<uint16_t> out;

            for (int c = 0; c < 100000; ++c)
            {
                osc.clock();
                out.push_back (osc.output());
            }

            return out;
        };

        check (firstValues() == firstValues(), "rumore: dopo il test bit riparte uguale");
    }

    {
        // Test bit: l'accumulatore resta a zero e l'impulso è alto
        SidOscillator osc;
        osc.setFrequency (5000);
        osc.setControl (SidOscillator::sawtooth);

        for (int c = 0; c < 1000; ++c)
            osc.clock();

        osc.setControl (SidOscillator::test | SidOscillator::pulse);

        for (int c = 0; c < 1000; ++c)
            osc.clock();

        check (osc.getAccumulator() == 0 && osc.output() == 0xfff, "test bit: accumulatore fermo a zero, impulso alto");
    }

    {
        // Sync: ogni volta che la sorgente sale, l'altra riparte da zero; quindi ha il periodo della sorgente
        SidOscillator source, synced;
        synced.setSyncSource (&source);
        source.setFrequency (SidClock::registerFor (110.0, pal));
        source.setControl (SidOscillator::sawtooth);
        synced.setFrequency (SidClock::registerFor (370.0, pal));
        synced.setControl (SidOscillator::sawtooth | SidOscillator::sync);
        bool alwaysZero = true;
        int resets = 0;

        for (int c = 0; c < (int) pal; ++c)
        {
            source.clock();
            synced.clock();
            synced.applySync();

            if (source.msbRoseLastClock())
            {
                alwaysZero = alwaysZero && synced.getAccumulator() == 0;
                ++resets;
            }
        }

        check (alwaysZero && std::abs (resets - 110) <= 1, "sync: riparte da zero a ogni giro della sorgente (" + juce::String (resets) + " volte in un secondo)");
    }

    {
        // Ring: con la sorgente ferma il triangolo è quello normale; con la sorgente che gira cambia
        SidOscillator source, ringed, plain;
        ringed.setSyncSource (&source);
        ringed.setFrequency (3000);
        plain.setFrequency (3000);
        ringed.setControl (SidOscillator::triangle | SidOscillator::ring);
        plain.setControl (SidOscillator::triangle);
        bool sameWhenStill = true;

        for (int c = 0; c < 100000; ++c)
        {
            ringed.clock();
            plain.clock();
            sameWhenStill = sameWhenStill && ringed.output() == plain.output();
        }

        source.setFrequency (4500);
        int different = 0;

        for (int c = 0; c < 100000; ++c)
        {
            source.clock();
            ringed.clock();
            plain.clock();
            different += ringed.output() != plain.output() ? 1 : 0;
        }

        check (sameWhenStill && different > 10000, "ring: uguale con la sorgente ferma, diverso con la sorgente che gira");
    }

    {
        // Il passo da tanti cicli (22 o 23, quelli di un campione a 44.1 kHz) è uguale a quello ciclo per ciclo
        SidOscillator a1, a2, b1, b2; // a: sorgente col rumore, b: in sync con a
        b1.setSyncSource (&a1);
        b2.setSyncSource (&a2);

        for (auto* osc : { &a1, &a2 })
        {
            osc->setFrequency (11111);
            osc->setControl (SidOscillator::noise);
        }

        for (auto* osc : { &b1, &b2 })
        {
            osc->setFrequency (40000);
            osc->setControl (SidOscillator::sawtooth | SidOscillator::sync);
        }

        bool same = true;

        for (int block = 0; block < 50000; ++block)
        {
            const auto cycles = 22u + (block % 3 == 0 ? 1u : 0u);

            for (uint32_t c = 0; c < cycles; ++c)
            {
                a1.clock();
                b1.clock();
                b1.applySync();
            }

            a2.clock (cycles);
            b2.clock (cycles);
            b2.applySync();

            same = same && a1.getAccumulator() == a2.getAccumulator() && a1.getNoiseRegister() == a2.getNoiseRegister()
                        && b1.getAccumulator() == b2.getAccumulator();
        }

        check (same, "tanti cicli in un colpo: uguale a ciclo per ciclo (accumulatori, rumore, sync)");
    }

    {
        // Quanto costa: tre oscillatori, 10 secondi di chip, ciclo per ciclo e a passi da un campione
        SidOscillator osc[3];

        for (int v = 0; v < 3; ++v)
        {
            osc[v].setSyncSource (&osc[(v + 2) % 3]);
            osc[v].setFrequency ((uint16_t) (3000 + v * 1234));
            osc[v].setControl (SidOscillator::sawtooth | SidOscillator::triangle);
        }

        uint32_t sink = 0;
        const auto cycles = (int) (pal * 10.0);
        auto start = std::chrono::steady_clock::now();

        for (int c = 0; c < cycles; ++c)
        {
            for (auto& o : osc) o.clock();
            for (auto& o : osc) o.applySync();
            for (auto& o : osc) sink += o.output();
        }

        const auto cycleMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
        start = std::chrono::steady_clock::now();

        for (int s = 0; s < (int) (TestAudio::sampleRate * 10.0); ++s)
        {
            for (auto& o : osc) o.clock (22);
            for (auto& o : osc) o.applySync();
            for (auto& o : osc) sink += o.output();
        }

        const auto blockMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
        std::cout << "  costo, 3 oscillatori per 10 secondi: ciclo per ciclo " << juce::roundToInt (cycleMs) << " ms ("
                  << juce::String (cycleMs / 100.0, 2) << "% di un core), a passi " << juce::String (blockMs, 1) << " ms"
                  << (sink == 1 ? " " : "") << "\n";
        check (cycleMs < 10000.0, "ciclo per ciclo va più veloce del tempo reale");
    }

    {
        // Da ascoltare
        bool written = true;
        written = TestAudio::writeWav ("osc-01-sawtooth-220", renderWave (SidOscillator::sawtooth, 220.0, 0, 2.0)) && written;
        written = TestAudio::writeWav ("osc-02-triangle-220", renderWave (SidOscillator::triangle, 220.0, 0, 2.0)) && written;
        written = TestAudio::writeWav ("osc-03-pulse-25-220", renderWave (SidOscillator::pulse, 220.0, 0xc00, 2.0)) && written;
        written = TestAudio::writeWav ("osc-04-noise", renderWave (SidOscillator::noise, 4000.0, 0, 2.0)) && written;

        // Sync: la sorgente ferma a 110 Hz, l'altra sale da 110 a 1760 Hz in 4 secondi (il classico urlo del sync)
        {
            SidOscillator source, synced;
            synced.setSyncSource (&source);
            source.setFrequency (SidClock::registerFor (110.0, pal));
            source.setControl (SidOscillator::triangle);
            synced.setControl (SidOscillator::sawtooth | SidOscillator::sync);
            const auto total = (int) (pal * 4.0);
            int cycle = 0;

            written = TestAudio::writeWav ("osc-05-sync-sweep", TestAudio::render (4.0, pal, [&]
            {
                if (cycle++ % 1000 == 0)
                    synced.setFrequency (SidClock::registerFor (110.0 * std::pow (16.0, (double) cycle / total), pal));

                source.clock();
                synced.clock();
                synced.applySync();
                return toAudio (synced.output());
            })) && written;
        }

        // Ring: triangolo a 220 Hz con la sorgente a 331 Hz (campane metalliche)
        {
            SidOscillator source, ringed;
            ringed.setSyncSource (&source);
            source.setFrequency (SidClock::registerFor (331.0, pal));
            ringed.setFrequency (SidClock::registerFor (220.0, pal));
            ringed.setControl (SidOscillator::triangle | SidOscillator::ring);

            written = TestAudio::writeWav ("osc-06-ring-220-331", TestAudio::render (2.0, pal, [&]
            {
                source.clock();
                ringed.clock();
                return toAudio (ringed.output());
            })) && written;
        }

        check (written, "WAV da ascoltare scritti in " + TestAudio::folder().getFullPathName());
    }
}
