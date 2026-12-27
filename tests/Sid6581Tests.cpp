// Test del 6581 contro l'8580, stesso motore: il cutoff storto, la distorsione del filtro spinto (pulito a volume
// basso, armoniche pari), la continua delle voci, i campioni a 4 bit dal registro del volume. Scrive i WAV di
// confronto: la stessa musica sui due modelli.

#include "../src/chips/sid/SidChip.h"
#include "TestAudio.h"
#include "TestCheck.h"

#include <memory>

namespace
{
    static constexpr int block = 512;

    std::unique_ptr<SidChip> makeChip (SidModel model, double sampleRate)
    {
        auto chip = std::make_unique<SidChip>();
        chip->setModel (model);
        chip->prepare (sampleRate, block);
        chip->writeRegister (0x18, 0x0f);
        return chip;
    }

    void playVoice (SidChip& chip, int voice, uint8_t wave, double hz, uint16_t pulseWidth = 0x800, uint8_t sustainRelease = 0xf0)
    {
        const auto base = (uint8_t) (voice * 7);
        const auto freq = SidClock::registerFor (hz, chip.getClock());
        chip.writeRegister (base + 0, (uint8_t) (freq & 0xff));
        chip.writeRegister (base + 1, (uint8_t) (freq >> 8));
        chip.writeRegister (base + 2, (uint8_t) (pulseWidth & 0xff));
        chip.writeRegister (base + 3, (uint8_t) (pulseWidth >> 8));
        chip.writeRegister (base + 5, 0x00);
        chip.writeRegister (base + 6, sustainRelease);
        chip.writeRegister (base + 4, (uint8_t) (wave | SidOscillator::gate));
    }

    std::vector<float> recordMix (SidChip& chip, double sampleRate, double seconds, std::vector<float>* voice1 = nullptr, std::vector<float>* osc1 = nullptr)
    {
        std::vector<float> mix;
        const auto total = (int) (seconds * sampleRate);

        for (int done = 0; done < total; done += block)
        {
            const auto count = std::min (block, total - done);
            chip.process (0, count);
            mix.insert (mix.end(), chip.mixOutput(), chip.mixOutput() + count);

            if (voice1 != nullptr) voice1->insert (voice1->end(), chip.voiceOutput (0), chip.voiceOutput (0) + count);
            if (osc1 != nullptr)   osc1->insert (osc1->end(), chip.oscillatorOutput (0), chip.oscillatorOutput (0) + count);
        }

        return mix;
    }

    double mean (const std::vector<float>& x, size_t from)
    {
        double sum = 0.0;

        for (size_t n = from; n < x.size(); ++n)
            sum += x[n];

        return sum / (double) (x.size() - from);
    }

    // Quanto suona, senza la continua
    double rms (const std::vector<float>& x, size_t from)
    {
        const auto m = mean (x, from);
        double sum = 0.0;

        for (size_t n = from; n < x.size(); ++n)
            sum += (x[n] - m) * (x[n] - m);

        return std::sqrt (sum / (double) (x.size() - from));
    }

    // Un seno nel filtro (passa-basso aperto): quanta distorsione (THD) e quanta seconda armonica esce
    struct Distortion { double thd, second; };

    Distortion distortionOf (SidModel model, float amplitude)
    {
        static constexpr double internal = 192000.0, hz = 200.0, twoPi = 2.0 * ChipDsp::pi;
        SidFilter filter;
        filter.setModel (model);
        filter.setSampleRate (internal);
        filter.setCutoff (0x7ff);
        filter.setModes (true, false, false);

        const auto settle = (int) (internal * 0.05), length = (int) (internal * 0.2); // 40 periodi interi
        std::vector<double> out ((size_t) length);

        for (int n = 0; n < settle + length; ++n)
        {
            const auto y = filter.process (amplitude * (float) std::sin (twoPi * hz * n / internal));

            if (n >= settle)
                out[(size_t) (n - settle)] = y;
        }

        // La parte che è ancora il seno di partenza (fondamentale), e quello che resta
        auto project = [&] (double f, double& s, double& c)
        {
            s = c = 0.0;

            for (int n = 0; n < length; ++n)
            {
                const auto t = (double) (n + settle) / internal;
                s += out[(size_t) n] * std::sin (twoPi * f * t);
                c += out[(size_t) n] * std::cos (twoPi * f * t);
            }

            s *= 2.0 / length;
            c *= 2.0 / length;
        };

        double s1, c1, s2, c2;
        project (hz, s1, c1);
        project (2.0 * hz, s2, c2);

        double mean = 0.0;

        for (const auto y : out)
            mean += y;

        mean /= length;
        double residual = 0.0;

        for (int n = 0; n < length; ++n)
        {
            const auto t = (double) (n + settle) / internal;
            const auto r = out[(size_t) n] - mean - s1 * std::sin (twoPi * hz * t) - c1 * std::cos (twoPi * hz * t);
            residual += r * r;
        }

        const auto fundamental = std::sqrt (s1 * s1 + c1 * c1);
        return { std::sqrt (2.0 * residual / length) / fundamental, std::sqrt (s2 * s2 + c2 * c2) / fundamental };
    }
}

void runSid6581Tests()
{
    std::cout << "\nSID 6581 (contro l'8580)\n";

    {
        // Il cutoff: sale sempre, parte da 240 Hz circa, arriva a 18 kHz circa, e nella parte bassa si muove poco
        bool rising = true;

        for (uint16_t v = 1; v < 2048; ++v)
            rising = rising && SidFilter::cutoffHz (SidModel::mos6581, v) > SidFilter::cutoffHz (SidModel::mos6581, (uint16_t) (v - 1));

        const auto at = [] (SidModel m, uint16_t v) { return SidFilter::cutoffHz (m, v); };
        juce::String table;

        for (const auto v : { 0, 512, 1024, 1536, 2047 })
            table << (v > 0 ? ", " : "") << juce::String (v) << ": " << juce::roundToInt (at (SidModel::mos6581, (uint16_t) v));

        check (rising && at (SidModel::mos6581, 0) > 200.0 && at (SidModel::mos6581, 0) < 300.0 && at (SidModel::mos6581, 2047) > 15000.0
                      && at (SidModel::mos6581, 512) < 0.5 * at (SidModel::mos8580, 512),
               "cutoff 6581 storto, sempre in salita (" + table + " Hz; l'8580 a 512: " + juce::String (juce::roundToInt (at (SidModel::mos8580, 512))) + ")");
    }

    {
        // Distorsione: spinto forte il 6581 si sporca, con armoniche pari; a volume basso resta quasi pulito.
        // L'8580 resta pulito sempre.
        const auto loud6581 = distortionOf (SidModel::mos6581, 2.5f), quiet6581 = distortionOf (SidModel::mos6581, 0.1f);
        const auto loud8580 = distortionOf (SidModel::mos8580, 2.5f);
        check (loud6581.thd > 0.01 && loud6581.second > 0.001 && quiet6581.thd < 0.005 && loud8580.thd < 0.0001,
               "filtro spinto: 6581 distorce (" + juce::String (loud6581.thd * 100.0, 2) + "%, seconda armonica "
               + juce::String (loud6581.second * 100.0, 2) + "%), piano quasi pulito (" + juce::String (quiet6581.thd * 100.0, 3)
               + "%); 8580 pulito (" + juce::String (loud8580.thd * 100.0, 4) + "%)");
    }

    {
        // La continua delle voci: nel 6581 lo zero della forma d'onda sta in basso, la voce porta una continua;
        // Osc (la forma d'onda digitale, come OSC3) resta centrato per tutti e due
        static constexpr double rate = 48000.0;
        double voiceMean[2] {}, oscMean[2] {};
        int i = 0;

        for (const auto model : { SidModel::mos8580, SidModel::mos6581 })
        {
            auto chip = makeChip (model, rate);
            playVoice (*chip, 0, SidOscillator::triangle, 220.0);
            std::vector<float> voice, osc;
            recordMix (*chip, rate, 1.0, &voice, &osc);
            voiceMean[i] = mean (voice, 4800);
            oscMean[i] = mean (osc, 4800);
            ++i;
        }

        check (std::abs (voiceMean[0]) < 0.01 && std::abs (voiceMean[1] - (2048.0 - 0x380) / 2048.0) < 0.01
                   && std::abs (oscMean[0]) < 0.01 && std::abs (oscMean[1]) < 0.01,
               "continua di Voice: 8580 " + juce::String (voiceMean[0], 3) + ", 6581 " + juce::String (voiceMean[1], 3)
               + "; Osc centrato su tutti e due");
    }

    {
        // I campioni a 4 bit: nessuna voce, solo il volume scritto 4000 volte al secondo (un'onda quadra).
        // Nel 6581 si sente forte, nell'8580 appena
        static constexpr double rate = 48000.0;
        double level[2] {};
        int i = 0;

        for (const auto model : { SidModel::mos8580, SidModel::mos6581 })
        {
            auto chip = makeChip (model, rate);
            std::vector<float> mix;

            for (int n = 0; n < (int) rate; ++n)
            {
                if (n % 6 == 0)
                    chip->writeRegister (0x18, (n / 6) % 2 == 0 ? 0x0f : 0x00);

                chip->process (0, 1);
                mix.push_back (chip->mixOutput()[0]);
            }

            level[i++] = rms (mix, 4800);
        }

        check (level[1] > 0.1 && level[1] > 10.0 * level[0], "campioni a 4 bit dal volume: 6581 forte (" + juce::String (level[1], 3)
               + "), 8580 appena (" + juce::String (level[0], 4) + ")");
    }

    {
        auto chip = makeChip (SidModel::mos6581, 48000.0);
        check (juce::String (chip->name()) == "SID 6581" && chip->getModel() == SidModel::mos6581, "il modello si sceglie: SID 6581");
    }

    {
        // Da ascoltare: la stessa musica sui due modelli
        static constexpr double wavRate = TestAudio::sampleRate;
        bool written = true;

        for (const auto model : { SidModel::mos8580, SidModel::mos6581 })
        {
            const juce::String suffix = model == SidModel::mos8580 ? "8580" : "6581";

            // La spazzata del passa-basso su basso e impulso
            {
                auto chip = makeChip (model, wavRate);
                playVoice (*chip, 0, SidOscillator::sawtooth, 55.0);
                playVoice (*chip, 1, SidOscillator::pulse, 110.25, 0x600);
                chip->writeRegister (0x17, 0x83);
                chip->writeRegister (0x18, 0x1f);
                std::vector<float> samples;
                const auto total = (int) (wavRate * 6.0);

                for (int done = 0; done < total; done += 64)
                {
                    const auto cutoff = (uint16_t) (2047.0 * std::pow (std::sin (ChipDsp::pi * done / total), 2.0));
                    chip->writeRegister (0x15, (uint8_t) (cutoff & 0x07));
                    chip->writeRegister (0x16, (uint8_t) (cutoff >> 3));
                    chip->process (0, 64);
                    samples.insert (samples.end(), chip->mixOutput(), chip->mixOutput() + 64);
                }

                for (auto& s : samples) s *= 0.5f;
                written = TestAudio::writeWav ("cmp-01-lowpass-sweep-" + suffix, TestAudio::c64Output (samples)) && written;
            }

            // Tre voci forti nel passa-banda risonante: qui il 6581 si sporca
            {
                auto chip = makeChip (model, wavRate);
                playVoice (*chip, 0, SidOscillator::sawtooth, 110.0);
                playVoice (*chip, 1, SidOscillator::sawtooth, 164.81);
                playVoice (*chip, 2, SidOscillator::pulse, 220.0, 0x500);
                chip->writeRegister (0x17, 0xf7);
                chip->writeRegister (0x18, 0x3f); // basso + banda
                std::vector<float> samples;
                const auto total = (int) (wavRate * 5.0);

                for (int done = 0; done < total; done += 64)
                {
                    const auto cutoff = (uint16_t) (300.0 + 1500.0 * (0.5 - 0.5 * std::cos (2.0 * ChipDsp::pi * done / total)));
                    chip->writeRegister (0x15, (uint8_t) (cutoff & 0x07));
                    chip->writeRegister (0x16, (uint8_t) (cutoff >> 3));
                    chip->process (0, 64);
                    samples.insert (samples.end(), chip->mixOutput(), chip->mixOutput() + 64);
                }

                for (auto& s : samples) s *= 0.35f; // l'8580 pulito, con la risonanza, arriva oltre 2
                written = TestAudio::writeWav ("cmp-02-loud-resonant-" + suffix, TestAudio::c64Output (samples)) && written;
            }

            // Una cassa campionata a 4 bit, suonata dal registro del volume (8000 campioni al secondo), sopra un basso
            {
                auto chip = makeChip (model, wavRate);
                playVoice (*chip, 0, SidOscillator::triangle, 55.0);
                std::vector<float> samples;
                const auto total = (int) (wavRate * 4.0);
                const auto beat = (int) (wavRate * 0.5);
                double due = 0.0;

                for (int n = 0; n < total; ++n)
                {
                    due += 8000.0 / wavRate;

                    if (due >= 1.0)
                    {
                        due -= 1.0;
                        const auto t = (double) (n % beat) / wavRate;
                        const auto kick = std::sin (2.0 * ChipDsp::pi * (50.0 * t + 120.0 * (1.0 - std::exp (-t * 30.0)) / 30.0)) * std::exp (-t * 9.0);
                        const auto nibble = (uint8_t) juce::jlimit (0, 15, juce::roundToInt (7.5 + 7.5 * kick));
                        chip->writeRegister (0x18, nibble); // il volume è il campione
                    }

                    chip->process (0, 1);
                    samples.push_back (chip->mixOutput()[0] * 0.7f);
                }

                written = TestAudio::writeWav ("cmp-03-digi-kick-" + suffix, TestAudio::c64Output (samples)) && written;
            }
        }

        check (written, "WAV di confronto scritti in " + TestAudio::folder().getFullPathName());
    }
}
