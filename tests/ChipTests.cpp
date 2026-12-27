// Test del SID intero: le tre voci escono separate e alla loro frequenza, il mix è la loro somma, la voce 3 spenta
// si comporta come nel chip, sync e ring passano dai registri, il filtro 8580 taglia dove deve, il filtro anti-sporco
// lascia passare l'udibile e ferma il resto, quanto costa. Scrive anche i WAV da ascoltare (le voci una per una).

#include "../src/chips/sid/SidChip.h"
#include "TestAudio.h"
#include "TestCheck.h"

#include <chrono>
#include <memory>
#include <set>
#include <tuple>

namespace
{
    static constexpr double rate = 48000.0;
    static constexpr int block = 512;

    // Un SID pronto: volume al massimo, nessun filtro
    std::unique_ptr<SidChip> makeChip (double sampleRate = rate)
    {
        auto chip = std::make_unique<SidChip>();
        chip->prepare (sampleRate, block);
        chip->writeRegister (0x18, 0x0f);
        return chip;
    }

    // Una voce che suona: forma d'onda, frequenza, attack/decay veloci e sustain pieno
    void playVoice (SidChip& chip, int voice, uint8_t wave, double hz, uint16_t pulseWidth = 0x800)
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

    // Le uscite di un certo numero di secondi, raccolte blocco per blocco
    struct Recording
    {
        std::vector<float> voice[3], osc[3], env[3], mix;
    };

    Recording record (SidChip& chip, double seconds)
    {
        Recording out;
        const auto total = (int) (seconds * rate);

        for (int done = 0; done < total; done += block)
        {
            const auto count = std::min (block, total - done);
            chip.process (0, count);

            for (int v = 0; v < 3; ++v)
            {
                out.voice[v].insert (out.voice[v].end(), chip.voiceOutput (v), chip.voiceOutput (v) + count);
                out.osc[v].insert (out.osc[v].end(), chip.oscillatorOutput (v), chip.oscillatorOutput (v) + count);
                out.env[v].insert (out.env[v].end(), chip.envelopeOutput (v), chip.envelopeOutput (v) + count);
            }

            out.mix.insert (out.mix.end(), chip.mixOutput(), chip.mixOutput() + count);
        }

        return out;
    }

    // Frequenza da quante volte il suono sale attraverso lo zero (saltando il primo quarto di secondo)
    double frequencyOf (const std::vector<float>& samples, double sampleRate = rate)
    {
        const auto skip = (size_t) (sampleRate * 0.25);
        int crossings = 0;

        for (size_t n = skip + 1; n < samples.size(); ++n)
            if (samples[n - 1] < 0.0f && samples[n] >= 0.0f)
                ++crossings;

        return crossings / ((double) (samples.size() - skip) / sampleRate);
    }

    // Quanto suona, senza la continua (le uscite del chip la portano, come il piedino vero)
    double rms (const std::vector<float>& samples, size_t from = 0)
    {
        const auto count = (double) std::max<size_t> (1, samples.size() - from);
        double mean = 0.0, sum = 0.0;

        for (size_t n = from; n < samples.size(); ++n)
            mean += samples[n];

        mean /= count;

        for (size_t n = from; n < samples.size(); ++n)
            sum += (samples[n] - mean) * (samples[n] - mean);

        return std::sqrt (sum / count);
    }

    // Il guadagno di un filtro per un seno a quella frequenza (a regime)
    template <typename Process>
    double gainAt (double hz, double sampleRate, Process&& process)
    {
        const auto settle = (int) (sampleRate * 0.1), length = (int) (sampleRate * 0.2);
        double sumIn = 0.0, sumOut = 0.0;

        for (int n = 0; n < settle + length; ++n)
        {
            const auto x = (float) std::sin (2.0 * ChipDsp::pi * hz * n / sampleRate);
            const auto y = process (x);

            if (n >= settle)
            {
                sumIn += (double) x * x;
                sumOut += (double) y * y;
            }
        }

        return std::sqrt (sumOut / sumIn);
    }

    double db (double gain) { return 20.0 * std::log10 (std::max (gain, 1e-9)); }
}

void runChipTests()
{
    std::cout << "\nSID intero (8580)\n";

    {
        // Tre voci, tre forme, tre frequenze: ogni uscita ha la sua
        auto chip = makeChip();
        playVoice (*chip, 0, SidOscillator::sawtooth, 220.0);
        playVoice (*chip, 1, SidOscillator::pulse, 330.0);
        playVoice (*chip, 2, SidOscillator::triangle, 550.0);
        const auto out = record (*chip, 2.0);
        const double expected[] { 220.0, 330.0, 550.0 };
        bool all = true;
        juce::String heard;

        for (int v = 0; v < 3; ++v)
        {
            const auto hz = frequencyOf (out.voice[v]);
            all = all && std::abs (hz - expected[v]) < 1.0;
            heard << (v > 0 ? ", " : "") << juce::String (hz, 1);
        }

        check (all, "tre voci separate, ognuna alla sua frequenza (" + heard + " Hz)");

        // Il mix senza filtro è la somma delle tre voci (divisa per tre), più la piccola continua del mixer 8580
        // (0,05 voci). Dopo mezzo secondo, quando il filtro anti-sporco è partito
        double worst = 0.0;

        for (size_t n = (size_t) (rate * 0.5); n < out.mix.size(); ++n)
            worst = std::max (worst, (double) std::abs (out.mix[n] - (out.voice[0][n] + out.voice[1][n] + out.voice[2][n] + 0.05f) / 3.0f));

        check (worst < 0.001, "Chip mix senza filtro: la somma delle voci (differenza massima " + juce::String (worst, 5) + ")");

        // Env: l'inviluppo come modulazione, pieno con sustain al massimo
        check (out.env[0].back() > 0.999f && out.env[1].back() > 0.999f, "Env: le voci col gate aperto e sustain pieno stanno a 1");
    }

    {
        // Verifica 1: il filtro del chip non tocca Voice, Osc ed Env (stanno prima), e non dipende da quello che viene
        // dopo. Le stesse note con il filtro spento e con il filtro acceso su tutte le voci, risonante e in movimento.
        auto play = [] (bool filterOn)
        {
            auto chip = makeChip();
            playVoice (*chip, 0, SidOscillator::sawtooth, 110.0);
            playVoice (*chip, 1, SidOscillator::pulse, 220.0, 0x300);
            playVoice (*chip, 2, SidOscillator::noise, 2000.0);

            if (filterOn)
            {
                chip->writeRegister (0x17, 0xf7);
                chip->writeRegister (0x18, 0x7f);
            }

            Recording out;

            for (int b = 0; b < 100; ++b)
            {
                if (filterOn)
                    chip->writeRegister (0x16, (uint8_t) (b * 2));

                chip->process (0, block);

                for (int v = 0; v < 3; ++v)
                {
                    out.voice[v].insert (out.voice[v].end(), chip->voiceOutput (v), chip->voiceOutput (v) + block);
                    out.osc[v].insert (out.osc[v].end(), chip->oscillatorOutput (v), chip->oscillatorOutput (v) + block);
                    out.env[v].insert (out.env[v].end(), chip->envelopeOutput (v), chip->envelopeOutput (v) + block);
                }
            }

            return out;
        };

        const auto off = play (false), on = play (true);
        bool identical = true;

        for (int v = 0; v < 3; ++v)
            identical = identical && off.voice[v] == on.voice[v] && off.osc[v] == on.osc[v] && off.env[v] == on.env[v];

        check (identical, "verifica 1: il filtro del chip non tocca Voice, Osc ed Env (identiche, bit per bit, filtro acceso o spento)");

        // Voci nel filtro ma nessun modo acceso: nel chip vero non si sentono
        auto chip = makeChip();
        playVoice (*chip, 0, SidOscillator::sawtooth, 110.0);
        chip->writeRegister (0x17, 0x01);
        const auto silent = record (*chip, 0.5);
        check (rms (silent.mix, 4800) < 0.001 && rms (silent.voice[0], 4800) > 0.2, "voce nel filtro senza modo acceso: il mix tace, come nel chip; Voice 1 suona");
    }

    {
        // Verifica 2: Voice, Osc ed Env sono uscite separate, usabili insieme. Voice = Osc × Env, campione per campione;
        // a gate chiuso Voice ed Env vanno a zero mentre Osc continua (per usarlo come oscillatore libero)
        auto chip = makeChip();
        playVoice (*chip, 0, SidOscillator::sawtooth, 220.0);
        chip->writeRegister (6, 0xf8); // release 8: 300 ms
        auto sustain = record (*chip, 0.5);
        chip->writeRegister (4, SidOscillator::sawtooth); // gate chiuso
        auto release = record (*chip, 0.15);
        auto after = record (*chip, 1.0);
        double sustainError = 0.0, releaseError = 0.0;

        for (size_t n = 4800; n < sustain.voice[0].size(); ++n)
            sustainError = std::max (sustainError, (double) std::abs (sustain.voice[0][n] - sustain.osc[0][n] * sustain.env[0][n]));

        for (size_t n = 0; n < release.voice[0].size(); ++n)
            releaseError = std::max (releaseError, (double) std::abs (release.voice[0][n] - release.osc[0][n] * release.env[0][n]));

        check (sustainError < 0.0001 && releaseError < 0.02, juce::String::fromUTF8 ("verifica 2: Voice = Osc × Env campione per campione (scarto ")
               + juce::String (sustainError, 5) + " col suono fermo, " + juce::String (releaseError, 4) + " mentre scende)");

        const auto half = after.voice[0].size() / 2;
        check (rms (after.osc[0], half) > 0.5 && rms (after.voice[0], half) < 0.0001 && after.env[0].back() < 0.0001f,
               "verifica 2: a gate chiuso Voice ed Env tacciono, Osc continua (" + juce::String (rms (after.osc[0], half), 2) + ")");
    }

    {
        // Verifica 3: il filtro anti-sporco è a fase lineare e tutte le uscite hanno lo stesso ritardo. Un impulso
        // sempre alto (larghezza 0) fa Osc fermo a 1 e Voice = Env: l'attack deve passare il 50% nello stesso campione.
        auto chip = makeChip();
        playVoice (*chip, 0, SidOscillator::pulse, 220.0, 0x000);
        chip->writeRegister (5, 0x20);                 // attack 2: 16 ms
        chip->writeRegister (4, SidOscillator::pulse); // gate chiuso: tutto fermo
        record (*chip, 0.5);
        chip->writeRegister (4, SidOscillator::pulse | SidOscillator::gate);
        const auto out = record (*chip, 0.1);

        auto firstAbove = [] (const std::vector<float>& x, float level)
        {
            for (size_t n = 0; n < x.size(); ++n)
                if (x[n] > level)
                    return (int) n;

            return -1;
        };

        const auto voiceHalf = firstAbove (out.voice[0], 0.5f), envHalf = firstAbove (out.env[0], 0.5f), envStart = firstAbove (out.env[0], 0.0f);
        double oscMin = 1.0;

        for (const auto x : out.osc[0])
            oscMin = std::min (oscMin, (double) x);

        check (std::abs (voiceHalf - envHalf) <= 1 && oscMin > 0.99, "verifica 3: Voice ed Env passano il 50% insieme (campioni "
               + juce::String (voiceHalf) + " e " + juce::String (envHalf) + "), Osc fermo a 1");
        check (chip->latencySamples() == 16 && envStart >= 16 && envStart <= 21, "verifica 3: ritardo di tutte le uscite "
               + juce::String (chip->latencySamples()) + " campioni (" + juce::String (chip->latencySamples() / rate * 1000.0, 2)
               + " ms, da dire alla DAW); Env parte al campione " + juce::String (envStart));
    }

    {
        // Una voce col gate chiuso tace sulla sua uscita, le altre suonano
        auto chip = makeChip();
        playVoice (*chip, 0, SidOscillator::sawtooth, 220.0);
        playVoice (*chip, 1, SidOscillator::sawtooth, 330.0);
        chip->writeRegister (7 + 4, SidOscillator::sawtooth); // gate chiuso sulla voce 2
        const auto out = record (*chip, 1.0);
        const auto half = out.voice[1].size() / 2;
        check (rms (out.voice[0], half) > 0.2 && rms (out.voice[1], half) < 0.001, "le uscite sono indipendenti: la voce 2 chiusa tace, la 1 suona");
    }

    {
        // Voce 3 spenta: sparisce dal mix ma la sua uscita resta (per usarla come modulazione)
        auto chip = makeChip();
        playVoice (*chip, 2, SidOscillator::triangle, 440.0);
        chip->writeRegister (0x18, 0x8f);
        auto out = record (*chip, 1.0);
        check (rms (out.mix, 4800) < 0.001 && rms (out.voice[2], 4800) > 0.2, "voce 3 spenta: fuori dal mix, la sua uscita Voice 3 resta");

        // Nel chip vero il "3 off" non vale se la voce 3 passa dal filtro
        chip->writeRegister (0x17, 0x04);
        chip->writeRegister (0x18, 0x9f); // passa-basso, 3 off, volume pieno
        chip->writeRegister (0x16, 0xff);
        out = record (*chip, 1.0);
        check (rms (out.mix, 4800) > 0.05, "voce 3 spenta ma nel filtro: si sente, come nel chip vero");
    }

    {
        // Sync dai registri: la voce 1 segue la 3 e prende il suo periodo
        auto chip = makeChip();
        playVoice (*chip, 2, SidOscillator::triangle, 100.0);
        chip->writeRegister (0x18, 0x8f); // la 3 fa solo da sorgente
        playVoice (*chip, 0, (uint8_t) (SidOscillator::sawtooth | SidOscillator::sync), 345.0);
        const auto out = record (*chip, 2.0);

        // Il suono si ripete ogni 1/100 di secondo: confronto un periodo col successivo
        const auto period = (size_t) (rate / (SidClock::registerFor (100.0, chip->getClock()) * chip->getClock() / 16777216.0) + 0.5);
        double diff = 0.0, level = 0.0;

        for (size_t n = 24000; n < 24000 + period; ++n)
        {
            diff += std::abs (out.voice[0][n] - out.voice[0][n + period]);
            level += std::abs (out.voice[0][n]);
        }

        check (diff / level < 0.05, "sync dai registri: la voce 1 si ripete al periodo della voce 3 (scarto " + juce::String (diff / level * 100.0, 1) + "%)");
    }

    {
        // Ring dai registri e lettura dell'oscillatore 3
        auto chip = makeChip();
        playVoice (*chip, 2, SidOscillator::triangle, 331.0);
        playVoice (*chip, 0, (uint8_t) (SidOscillator::triangle | SidOscillator::ring), 220.0);
        auto ringOut = record (*chip, 0.5);
        auto plain = makeChip();
        playVoice (*plain, 0, SidOscillator::triangle, 220.0);
        auto plainOut = record (*plain, 0.5);
        double diff = 0.0;

        for (size_t n = 0; n < ringOut.voice[0].size(); ++n)
            diff += std::abs (ringOut.voice[0][n] - plainOut.voice[0][n]);

        check (diff / (double) ringOut.voice[0].size() > 0.1, "ring dai registri: la voce 1 cambia con la voce 3");

        std::set<int> values;

        for (int i = 0; i < 200; ++i)
        {
            chip->process (0, 7);
            values.insert (chip->readRegister (0x1b));
        }

        check (values.size() > 50 && chip->readRegister (0x1c) == 255, "lettura: 0x1b segue l'oscillatore 3, 0x1c l'inviluppo 3");
    }

    {
        // Il filtro 8580 da solo: cutoff a 1 kHz
        SidFilter filter;
        const auto internal = rate * 4.0;
        filter.setSampleRate (internal);
        const auto reg = (uint16_t) ((1000.0 - 30.0) / 5.8 + 0.5);
        filter.setCutoff (reg);
        filter.setResonance (0);

        auto measure = [&] (bool low, bool band, bool high, double hz)
        {
            filter.setModes (low, band, high);
            filter.reset();
            return db (gainAt (hz, internal, [&filter] (float x) { return filter.process (x); }));
        };

        const auto lpLow = measure (true, false, false, 100.0), lpHigh = measure (true, false, false, 10000.0);
        check (std::abs (lpLow) < 0.5 && lpHigh < -35.0, "passa-basso a " + juce::String (filter.cutoffHz(), 0) + " Hz: 100 Hz passa ("
               + juce::String (lpLow, 1) + " dB), 10 kHz giù di " + juce::String (juce::roundToInt (-lpHigh)) + " dB (12 dB per ottava)");

        const auto hpLow = measure (false, false, true, 100.0), hpHigh = measure (false, false, true, 10000.0);
        check (hpLow < -35.0 && std::abs (hpHigh) < 0.5, juce::String::fromUTF8 ("passa-alto: 100 Hz giù di ") + juce::String (juce::roundToInt (-hpLow)) + " dB, 10 kHz passa");

        const auto bpCentre = measure (false, true, false, filter.cutoffHz()), bpFar = measure (false, true, false, 10000.0);
        check (bpCentre > bpFar + 15.0, "passa-banda: al cutoff " + juce::String (bpCentre, 1) + " dB, lontano " + juce::String (bpFar, 1) + " dB");

        const auto notch = measure (true, false, true, filter.cutoffHz());
        check (notch < -20.0, juce::String::fromUTF8 ("basso + alto = notch: al cutoff giù di ") + juce::String (juce::roundToInt (-notch)) + " dB");

        filter.setResonance (15);
        const auto resonant = measure (true, false, false, filter.cutoffHz());
        filter.setResonance (0);
        const auto flat = measure (true, false, false, filter.cutoffHz());
        check (resonant > flat + 6.0, "risonanza al massimo: al cutoff " + juce::String (resonant - flat, 1) + juce::String::fromUTF8 (" dB in più (Q ") + juce::String (0.707 + 1.0, 2) + ")");

        filter.setCutoff (0x7ff);
        check (std::abs (filter.cutoffHz() - 11902.6) < 1.0 && [&] { filter.setCutoff (0); return std::abs (filter.cutoffHz() - 30.0) < 1e-9; }(),
               "cutoff 8580: da 30 Hz a " + juce::String (juce::roundToInt (30.0 + 0x7ff * 5.8)) + " Hz");
    }

    {
        // Il filtro anti-sporco: l'udibile passa, quello che ricadrebbe sotto i 20 kHz no
        auto through = [] (double hz)
        {
            ChipDsp::Decimator4 decimator;
            const auto internal = 44100.0 * 4.0;
            const auto settle = 2000, length = 20000;
            double sumOut = 0.0;

            for (int n = 0; n < settle + length; ++n)
            {
                for (int k = 0; k < 4; ++k)
                    decimator.push ((float) std::sin (2.0 * ChipDsp::pi * hz * (n * 4 + k) / internal));

                if (n >= settle)
                    sumOut += (double) decimator.output() * decimator.output();
            }

            return db (std::sqrt (sumOut / length) * std::sqrt (2.0));
        };

        const auto pass1k = through (1000.0), pass15k = through (15000.0), stop = through (30000.0), stopFar = through (60000.0);
        check (std::abs (pass1k) < 0.1 && std::abs (pass15k) < 1.0, "anti-sporco: 1 kHz e 15 kHz passano (" + juce::String (pass1k, 2) + ", " + juce::String (pass15k, 2) + " dB)");
        check (stop < -70.0 && stopFar < -70.0, "anti-sporco: 30 e 60 kHz fermati (" + juce::String (juce::roundToInt (stop)) + ", " + juce::String (juce::roundToInt (stopFar)) + " dB)");
    }

    {
        // Quanto costa: un SID con le tre voci accese e il filtro, 10 secondi a 48 kHz
        auto chip = makeChip();
        playVoice (*chip, 0, SidOscillator::sawtooth, 110.0);
        playVoice (*chip, 1, SidOscillator::pulse, 220.0);
        playVoice (*chip, 2, SidOscillator::noise, 3000.0);
        chip->writeRegister (0x17, 0xf7);
        chip->writeRegister (0x16, 0x40);
        chip->writeRegister (0x18, 0x1f);
        const auto start = std::chrono::steady_clock::now();

        for (int done = 0; done < (int) (rate * 10.0); done += block)
            chip->process (0, block);

        const auto ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
        std::cout << "  costo, un SID intero per 10 secondi: " << juce::roundToInt (ms) << " ms (" << juce::String (ms / 100.0, 2) << "% di un core)\n";
        check (ms < 2000.0, "un SID intero costa meno del 20% di un core");
    }

    {
        // Da ascoltare, a 44.1 kHz: le tre voci una per una e il mix; la classica spazzata del filtro; la risonanza
        bool written = true;
        static constexpr double wavRate = TestAudio::sampleRate;

        {
            auto chip = makeChip (wavRate);
            playVoice (*chip, 0, SidOscillator::sawtooth, 110.0);
            playVoice (*chip, 1, SidOscillator::pulse, 164.81, 0x400);
            playVoice (*chip, 2, SidOscillator::triangle, 220.0);
            std::vector<float> voice[3], mix;
            const auto total = (int) (wavRate * 3.0);

            for (int done = 0; done < total; done += block)
            {
                const auto count = std::min (block, total - done);
                chip->process (0, count);

                for (int v = 0; v < 3; ++v)
                    voice[v].insert (voice[v].end(), chip->voiceOutput (v), chip->voiceOutput (v) + count);

                mix.insert (mix.end(), chip->mixOutput(), chip->mixOutput() + count);
            }

            // A metà volume: con la continua tolta un impulso stretto va oltre 1 da un lato
            for (auto* samples : { &voice[0], &voice[1], &voice[2], &mix })
                for (auto& s : *samples)
                    s *= 0.5f;

            written = TestAudio::writeWav ("chip-01-voice-1-sawtooth", voice[0]) && written;
            written = TestAudio::writeWav ("chip-02-voice-2-pulse", voice[1]) && written;
            written = TestAudio::writeWav ("chip-03-voice-3-triangle", voice[2]) && written;
            written = TestAudio::writeWav ("chip-04-mix", TestAudio::c64Output (mix)) && written;
        }

        // Spazzata del passa-basso su un basso a dente di sega, e una del passa-banda con risonanza piena
        for (const auto& [name, modeBits, resonance] : { std::tuple { "chip-05-lowpass-sweep", 0x10, 0x8 },
                                                         std::tuple { "chip-06-bandpass-resonance", 0x20, 0xf } })
        {
            auto chip = makeChip (wavRate);
            playVoice (*chip, 0, SidOscillator::sawtooth, 55.0);
            playVoice (*chip, 1, SidOscillator::pulse, 110.25, 0x600);
            chip->writeRegister (0x17, (uint8_t) ((resonance << 4) | 0x03));
            chip->writeRegister (0x18, (uint8_t) (modeBits | 0x0f));
            std::vector<float> samples;
            const auto total = (int) (wavRate * 6.0);

            for (int done = 0; done < total; done += 64)
            {
                // Su e giù: 6 secondi, il cutoff sale e riscende
                const auto t = (double) done / total;
                const auto cutoff = (uint16_t) (2047.0 * std::pow (std::sin (ChipDsp::pi * t), 2.0));
                chip->writeRegister (0x15, (uint8_t) (cutoff & 0x07));
                chip->writeRegister (0x16, (uint8_t) (cutoff >> 3));
                chip->process (0, 64);
                samples.insert (samples.end(), chip->mixOutput(), chip->mixOutput() + 64);
            }

            for (auto& s : samples)
                s *= 0.5f;

            written = TestAudio::writeWav (name, TestAudio::c64Output (samples)) && written;
        }

        check (written, "WAV da ascoltare scritti in " + TestAudio::folder().getFullPathName());
    }
}
