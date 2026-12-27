// Test dell'inviluppo SID: i tempi di attack, decay e release sono quelli del datasheet, il sustain si ferma al
// livello giusto, il release resta a zero, il passo da tanti cicli è uguale a quello ciclo per ciclo, il bug
// dell'ADSR c'è (e si spegne). Scrive anche i WAV da ascoltare.

#include "../src/chips/sid/SidEnvelope.h"
#include "../src/chips/sid/SidOscillator.h"
#include "TestAudio.h"
#include "TestCheck.h"

namespace
{
    static constexpr double pal = SidClock::pal;

    // I tempi del datasheet (clock a 1 MHz), in ms: attack; decay e release sono tre volte tanto
    static constexpr double attackMs[16] { 2, 8, 16, 24, 38, 56, 68, 80, 100, 250, 500, 800, 1000, 3000, 5000, 8000 };

    // Cicli finché la condizione diventa vera (al massimo limit)
    template <typename Condition>
    int cyclesUntil (SidEnvelope& envelope, Condition&& condition, int limit = 40000000)
    {
        int cycles = 0;

        while (! condition() && cycles < limit)
        {
            envelope.clock();
            ++cycles;
        }

        return cycles;
    }

    // Una nota: frequenza (0 = pausa) e durata in secondi
    struct Note { double hz; double seconds; };

    // Una voce semplice (oscillatore × inviluppo) che suona le note una dopo l'altra; il gate si chiude a gateFraction
    std::vector<float> playNotes (uint8_t wave, uint8_t attackDecay, uint8_t sustainRelease, const std::vector<Note>& notes,
                                  double gateFraction, uint16_t pulseWidth = 0x800)
    {
        double total = 0.0;

        for (const auto& note : notes)
            total += note.seconds;

        SidOscillator osc;
        SidEnvelope env;
        osc.setPulseWidth (pulseWidth);
        osc.setControl (wave);
        env.setAttackDecay (attackDecay);
        env.setSustainRelease (sustainRelease);

        size_t index = 0;
        int cycle = 0, noteStart = 0;

        return TestAudio::render (total + 0.5, pal, [&]
        {
            if (index < notes.size())
            {
                const auto noteCycles = (int) (notes[index].seconds * pal);
                const auto position = cycle - noteStart;

                if (position == 0 && notes[index].hz > 0.0)
                {
                    osc.setFrequency (SidClock::registerFor (notes[index].hz, pal));
                    env.setGate (true);
                }

                if (position == (int) (noteCycles * gateFraction))
                    env.setGate (false);

                if (position + 1 >= noteCycles)
                {
                    ++index;
                    noteStart = cycle + 1;
                }
            }

            ++cycle;
            osc.clock();
            env.clock();
            return ((float) osc.output() - 2048.0f) / 2048.0f * (float) env.output() / 255.0f * 0.5f;
        });
    }
}

void runEnvelopeTests()
{
    std::cout << "\nInviluppo SID\n";

    {
        // Attack: da 0 a 255, per ognuno dei 16 valori, contro il datasheet (cicli a 1 MHz = microsecondi)
        bool allClose = true;
        juce::String worst;
        double worstError = 0.0;

        for (int a = 0; a < 16; ++a)
        {
            SidEnvelope env;
            env.reset();
            env.setAttackDecay ((uint8_t) (a << 4));
            env.setSustainRelease (0xf0);
            env.setGate (true);
            const auto ms = cyclesUntil (env, [&env] { return env.output() == 255; }) / 1000.0;
            const auto error = std::abs (ms / attackMs[a] - 1.0);

            if (error > worstError)
            {
                worstError = error;
                worst = juce::String (a) + ": " + juce::String (ms, 2) + " ms invece di " + juce::String (attackMs[a], 0);
            }

            allClose = allClose && error < 0.2;
        }

        check (allClose, juce::String::fromUTF8 ("attack, 16 valori come il datasheet (il più lontano, ") + worst + ")");
    }

    {
        // Release: da 255 a 0, a curva, circa tre volte l'attack
        bool allClose = true;
        juce::String worst;
        double worstError = 0.0;

        for (int r = 0; r < 16; ++r)
        {
            SidEnvelope env;
            env.reset();
            env.setAttackDecay (0x00);
            env.setSustainRelease ((uint8_t) (0xf0 | r));
            env.setGate (true);
            cyclesUntil (env, [&env] { return env.output() == 255; });
            env.setGate (false);
            const auto ms = cyclesUntil (env, [&env] { return env.output() == 0; }) / 1000.0;
            const auto error = std::abs (ms / (attackMs[r] * 3.0) - 1.0);

            if (error > worstError)
            {
                worstError = error;
                worst = juce::String (r) + ": " + juce::String (ms, 1) + " ms invece di " + juce::String (attackMs[r] * 3.0, 0);
            }

            allClose = allClose && error < 0.2;
        }

        check (allClose, juce::String::fromUTF8 ("release, 16 valori come il datasheet (il più lontano, ") + worst + ")");
    }

    {
        // Decay: la stessa curva, e si ferma al sustain
        SidEnvelope env;
        env.reset();
        env.setAttackDecay (0x08);
        env.setSustainRelease (0x00);
        env.setGate (true);
        cyclesUntil (env, [&env] { return env.output() == 255; });
        const auto ms = cyclesUntil (env, [&env] { return env.output() == 0; }) / 1000.0;
        check (std::abs (ms / 300.0 - 1.0) < 0.2, "decay 8 fino a zero: " + juce::String (ms, 1) + " ms (datasheet 300)");
    }

    {
        // Sustain: 16 livelli, valore × 17
        bool all = true;

        for (int s = 0; s < 16; ++s)
        {
            SidEnvelope env;
            env.reset();
            env.setAttackDecay (0x00);
            env.setSustainRelease ((uint8_t) (s << 4));
            env.setGate (true);

            for (int c = 0; c < 100000; ++c)
                env.clock();

            all = all && env.output() == s * 17 && env.getStage() == SidEnvelope::Stage::decaySustain;
        }

        check (all, "sustain: si ferma a valore × 17 per tutti i 16 valori");
    }

    {
        // Release fino a zero e lì resta. Poi un gate aperto e chiuso subito: Authentic ADSR fa il giro a 255 come
        // il chip vero (un colpo a volume pieno); spento, resta a zero
        auto tap = [] (bool authentic, int& restMax)
        {
            SidEnvelope env;
            env.reset();
            env.setAuthentic (authentic);
            env.setAttackDecay (0x00);
            env.setSustainRelease (0xf0);
            env.setGate (true);
            cyclesUntil (env, [&env] { return env.output() == 255; });
            env.setGate (false);
            cyclesUntil (env, [&env] { return env.output() == 0; });
            restMax = 0;

            for (int c = 0; c < 200000; ++c)
            {
                env.clock();
                restMax = std::max (restMax, (int) env.output());
            }

            env.setGate (true);
            env.setGate (false);
            int tapMax = 0;

            for (int c = 0; c < 200000; ++c)
            {
                env.clock();
                tapMax = std::max (tapMax, (int) env.output());
            }

            return tapMax;
        };

        int restAuthentic = 0, restClean = 0;
        const auto authentic = tap (true, restAuthentic), clean = tap (false, restClean);
        check (restAuthentic == 0 && restClean == 0, "release: arrivato a zero, resta a zero");
        check (authentic == 255 && clean == 0, "gate aperto e chiuso subito: Authentic ADSR salta a " + juce::String (authentic)
               + " come il chip vero; spento resta a " + juce::String (clean));
    }

    {
        // Tanti cicli in un colpo: uguale a ciclo per ciclo, con registri e gate che cambiano
        SidEnvelope one, many;
        one.reset();
        many.reset();
        juce::Random random (7);
        bool same = true;

        for (int block = 0; block < 200000; ++block)
        {
            if (random.nextInt (500) == 0)
            {
                const auto ad = (uint8_t) random.nextInt (256), sr = (uint8_t) random.nextInt (256);
                one.setAttackDecay (ad);
                many.setAttackDecay (ad);
                one.setSustainRelease (sr);
                many.setSustainRelease (sr);
            }

            if (random.nextInt (300) == 0)
            {
                const auto gate = random.nextBool();
                one.setGate (gate);
                many.setGate (gate);
            }

            const auto cycles = (uint32_t) (1 + random.nextInt (64));

            for (uint32_t c = 0; c < cycles; ++c)
                one.clock();

            many.clock (cycles);
            same = same && one.output() == many.output();
        }

        check (same, "tanti cicli in un colpo: uguale a ciclo per ciclo, con registri e gate che cambiano");
    }

    {
        // Il bug dell'ADSR: il contatore è a 500 (decay lento), il release più veloce ha periodo 9: deve fare il giro
        auto firstStepAfterRelease = [] (bool authentic)
        {
            SidEnvelope env;
            env.reset();
            env.setAuthentic (authentic);
            env.setAttackDecay (0x09);   // decay 977 cicli per passo
            env.setSustainRelease (0xf0); // sustain al massimo: dopo l'attack il livello resta a 255
            env.setGate (true);
            cyclesUntil (env, [&env] { return env.output() == 255; });

            for (int c = 0; c < 500; ++c)
                env.clock();

            env.setGate (false);
            return cyclesUntil (env, [&env] { return env.output() < 255; });
        };

        const auto withBug = firstStepAfterRelease (true), without = firstStepAfterRelease (false);
        check (withBug > 30000 && without <= 9, "bug dell'ADSR: il release parte dopo " + juce::String (withBug)
               + " cicli (" + juce::String (withBug / 985.0, 1) + " ms); senza il bug dopo " + juce::String (without));
    }

    {
        // Sustain al massimo (livello 255), gate chiuso e riaperto subito: il chip vero gira a 0 e resta muto
        // (verificato su ENV3); senza Authentic ADSR il suono continua
        auto legato = [] (bool authentic)
        {
            SidEnvelope env;
            env.setAuthentic (authentic);
            env.setAttackDecay (0x00);
            env.setSustainRelease (0xf0);
            env.setGate (true);
            env.clock (20000);
            const auto before = env.output();
            env.setGate (false);
            env.setGate (true);
            env.clock (20000);
            return std::pair<int, int> { before, env.output() };
        };

        const auto [realBefore, realAfter] = legato (true);
        const auto [cleanBefore, cleanAfter] = legato (false);
        check (realBefore == 255 && realAfter == 0, "attack che riparte da 255: col chip vero gira a 0 e si ferma (" + juce::String (realAfter) + ")");
        check (cleanBefore == 255 && cleanAfter == 255, "senza Authentic ADSR resta a 255 (" + juce::String (cleanAfter) + ")");
    }

    {
        // Da ascoltare
        const std::vector<Note> melody { { 392, 0.15 }, { 523.25, 0.15 }, { 659.25, 0.15 }, { 783.99, 0.15 }, { 659.25, 0.15 },
                                         { 523.25, 0.15 }, { 587.33, 0.3 }, { 0, 0.15 }, { 392, 0.15 }, { 493.88, 0.15 },
                                         { 587.33, 0.15 }, { 783.99, 0.45 } };
        const std::vector<Note> chord { { 130.81, 2.0 }, { 0, 0.3 }, { 174.61, 2.0 }, { 0, 1.2 } }; // la pausa finale: il release lento
        const std::vector<Note> drums { { 1200, 0.25 }, { 3500, 0.125 }, { 3500, 0.125 }, { 1200, 0.25 }, { 3500, 0.125 },
                                        { 3500, 0.125 }, { 1200, 0.25 }, { 3500, 0.125 }, { 1200, 0.125 }, { 3500, 0.25 } };

        bool written = true;
        written = TestAudio::writeWav ("env-01-pulse-melody", playNotes (SidOscillator::pulse, 0x09, 0x84, melody, 0.7, 0x600)) && written;
        written = TestAudio::writeWav ("env-02-slow-pad", playNotes (SidOscillator::triangle | SidOscillator::sawtooth, 0xaa, 0xaa, chord, 0.75)) && written;
        written = TestAudio::writeWav ("env-03-noise-drums", playNotes (SidOscillator::noise, 0x06, 0x05, drums, 0.2)) && written;
        written = TestAudio::writeWav ("env-04-sawtooth-pluck", playNotes (SidOscillator::sawtooth, 0x08, 0x08, { { 110, 0.6 }, { 82.41, 0.6 }, { 98, 0.6 } }, 0.15)) && written;
        check (written, "WAV da ascoltare scritti in " + TestAudio::folder().getFullPathName());
    }
}
