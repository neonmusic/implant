#include "PaulaSamples.h"
#include "../chips/ChipDsp.h"

#include <algorithm>
#include <cmath>

namespace PaulaSamples
{
    namespace
    {
        constexpr double twoPi = 2.0 * ChipDsp::pi;

        // Le forme, da una fase 0…1 a -1…1
        double shape (int wave, double p)
        {
            switch (wave)
            {
                case 0:  return p < 0.5 ? 1.0 : -1.0;                                     // Square
                case 1:  return p < 0.25 ? 1.0 : -1.0;                                    // Pulse 25%
                case 2:  return p < 0.125 ? 1.0 : -1.0;                                   // Pulse 12%
                case 3:  return 1.0 - 2.0 * p;                                            // Saw
                case 4:  return p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p;                  // Triangle
                case 5:  return std::sin (twoPi * p);                                     // Sine
                case 6:  return (std::sin (twoPi * p) + 0.5 * std::sin (2.0 * twoPi * p)  // Organ: 8', 4', 2 2/3'
                                 + 0.35 * std::sin (3.0 * twoPi * p)) / 1.45;
                case 7:  return (std::sin (twoPi * p) + 0.45 * std::sin (3.0 * twoPi * p) // Hollow: solo le dispari
                                 + 0.2 * std::sin (5.0 * twoPi * p)) / 1.25;
                case 8:  return std::sin (twoPi * p + 2.2 * std::sin (twoPi * p))          // Vox: una vocale "a" a gradini
                                * (0.6 + 0.4 * std::cos (twoPi * p));
                case 9:  return 1.0 - 2.0 * p + (p < 0.5 ? 0.6 : -0.6);                   // Chip bass: dente di sega + quadra
                default: return 0.0;
            }
        }

        int8_t toByte (double x)
        {
            return (int8_t) std::clamp ((int) std::lround (x * 127.0), -128, 127);
        }
    }

    const juce::StringArray& waveNames()
    {
        static const juce::StringArray names { "Square", "Pulse 25%", "Pulse 12%", "Saw", "Triangle", "Sine", "Organ", "Hollow", "Vox",
                                               "Chip bass", "Noise" };
        return names;
    }

    int numWaves() { return waveNames().size(); }
    bool isNoise (int wave) { return wave == numWaves() - 1; }

    uint32_t waveAddress (int wave, int length)
    {
        if (isNoise (wave))
            return noiseAddress;

        const auto base = 0x100u + (uint32_t) wave * 0x40u;
        return length >= 32 ? base : (length >= 16 ? base + 32 : base + 48);
    }

    std::vector<int8_t> makeWave (int wave, int length)
    {
        // Disegnata a 32 campioni (in mezzo a ogni passo); le corte fanno la media dei vicini
        std::vector<double> full (32);

        for (int i = 0; i < 32; ++i)
            full[(size_t) i] = shape (wave, (i + 0.5) / 32.0);

        const auto peak = std::max (1.0e-9, std::abs (*std::max_element (full.begin(), full.end(), [] (double a, double b) { return std::abs (a) < std::abs (b); })));
        const auto group = 32 / length;
        std::vector<int8_t> out ((size_t) length);

        for (int i = 0; i < length; ++i)
        {
            double sum = 0.0;

            for (int g = 0; g < group; ++g)
                sum += full[(size_t) (i * group + g)];

            out[(size_t) i] = toByte (sum / group / peak);
        }

        return out;
    }

    std::vector<int8_t> makeNoise()
    {
        // Bianco, sempre lo stesso (un registro a scorrimento come quello dell'AY)
        std::vector<int8_t> out (noiseBytes);
        uint32_t state = 0x1ace1;

        for (auto& s : out)
        {
            int value = 0;

            for (int bit = 0; bit < 8; ++bit)
            {
                const auto next = (state ^ (state >> 3)) & 1;
                state = (state >> 1) | (next << 16);
                value = (value << 1) | (int) (state & 1);
            }

            s = (int8_t) (value - 128);
        }

        return out;
    }

    std::vector<std::pair<uint32_t, std::vector<int8_t>>> factoryMemory()
    {
        std::vector<std::pair<uint32_t, std::vector<int8_t>>> parts;
        parts.push_back ({ silence, std::vector<int8_t> (4, 0) });

        for (int w = 0; w < numWaves(); ++w)
            if (! isNoise (w))
                for (const auto length : { 32, 16, 8 })
                    parts.push_back ({ waveAddress (w, length), makeWave (w, length) });

        parts.push_back ({ noiseAddress, makeNoise() });
        return parts;
    }

    Sample convert (const juce::String& name, const std::vector<float>& sound, double soundRate, int64_t loopStart, int64_t loopEnd, bool dither)
    {
        Sample result;
        result.name = name;
        result.dithered = dither;

        if (sound.empty() || soundRate <= 0.0)
            return result;

        // Ricampionato a 16574 Hz: un sinc con finestra di Blackman, che taglia poco sotto la metà della velocità più bassa
        const auto ratio = userRate / soundRate;
        const auto cutoff = 0.45 * std::min (1.0, ratio);        // in cicli per campione del suono
        const auto halfWidth = (int) std::ceil (16.0 / (2.0 * cutoff)); // 16 passaggi per zero per lato
        const auto outCount = std::min ((size_t) maxUserBytes, (size_t) std::floor ((double) sound.size() * ratio)) & ~(size_t) 1;
        std::vector<double> resampled (outCount);
        const auto sameRate = std::abs (ratio - 1.0) < 1.0e-9; // già alla velocità di Paula: si copia com'è

        for (size_t n = 0; n < outCount && sameRate; ++n)
            resampled[n] = sound[n];

        for (size_t n = 0; n < outCount && ! sameRate; ++n)
        {
            const auto centre = (double) n / ratio;
            const auto first = (int64_t) std::floor (centre) - halfWidth + 1;
            double sum = 0.0, weights = 0.0;

            for (auto k = first; k < first + 2 * halfWidth; ++k)
            {
                const auto x = (double) k - centre;
                const auto t = x / halfWidth;

                if (std::abs (t) >= 1.0)
                    continue;

                const auto window = 0.42 + 0.5 * std::cos (ChipDsp::pi * t) + 0.08 * std::cos (2.0 * ChipDsp::pi * t);
                const auto sinc = std::abs (x) < 1.0e-9 ? 2.0 * cutoff : std::sin (twoPi * cutoff * x) / (ChipDsp::pi * x);
                const auto w = window * sinc;
                weights += w;

                if (k >= 0 && k < (int64_t) sound.size())
                    sum += w * sound[(size_t) k];
            }

            resampled[n] = weights > 0.0 ? sum / weights : 0.0;
        }

        // Al massimo (gli 8 bit sono pochi: come facevano tutti con i campioni per l'Amiga)
        double peak = 0.0;

        for (auto x : resampled)
            peak = std::max (peak, std::abs (x));

        const auto gain = peak > 1.0e-6 ? 127.0 / peak : 0.0;
        juce::Random random (0x8364);
        result.data.resize (outCount);

        for (size_t n = 0; n < outCount; ++n)
        {
            auto x = resampled[n] * gain;

            if (dither) // triangolare, un gradino
                x += (double) random.nextFloat() - (double) random.nextFloat();

            result.data[n] = (int8_t) std::clamp ((int) std::lround (x), -128, 127);
        }

        // Il loop, a parole
        if (loopEnd > loopStart && loopStart >= 0)
        {
            auto start = (uint32_t) std::llround ((double) loopStart * ratio) & ~1u;
            auto end = std::min ((uint32_t) outCount, (uint32_t) std::llround ((double) loopEnd * ratio) & ~1u);

            if (end >= start + 2)
            {
                result.loopStart = start;
                result.loopBytes = end - start;
            }
        }

        return result;
    }

    bool load (const juce::File& file, bool dither, Sample& result)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
            return false;

        // Più di quanto ci sta non serve
        const auto needed = (int64_t) std::ceil ((double) maxUserBytes / userRate * reader->sampleRate) + 64;
        const auto length = (int) std::min ((int64_t) reader->lengthInSamples, needed);
        const auto channels = (int) std::max (1u, reader->numChannels);
        juce::AudioBuffer<float> buffer (channels, length);
        reader->read (&buffer, 0, length, 0, true, true);

        std::vector<float> mono ((size_t) length, 0.0f);

        for (int c = 0; c < channels; ++c)
            for (int n = 0; n < length; ++n)
                mono[(size_t) n] += buffer.getSample (c, n) / (float) channels;

        // Il loop del file (il blocco "smpl" dei WAV)
        const auto& meta = reader->metadataValues;
        int64_t loopStart = 0, loopEnd = 0;

        if (meta.getValue ("NumSampleLoops", "0").getIntValue() > 0)
        {
            loopStart = meta.getValue ("Loop0Start", "0").getLargeIntValue();
            loopEnd = meta.getValue ("Loop0End", "0").getLargeIntValue() + 1; // nel file la fine è compresa
        }

        result = convert (file.getFileNameWithoutExtension(), mono, reader->sampleRate, loopStart, loopEnd, dither);
        return ! result.data.empty();
    }
}
