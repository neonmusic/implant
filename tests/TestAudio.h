#pragma once

#include "../src/chips/ChipDsp.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <vector>

// Per ascoltare i test: il chip gira ciclo per ciclo (circa 1 MHz) e ogni campione a 44.1 kHz è la media dei cicli
// che gli cadono dentro. I WAV finiscono in test-wav/ nella cartella del progetto.
namespace TestAudio
{
    constexpr double sampleRate = 44100.0;

    // oneCycle() fa avanzare il chip di un ciclo e restituisce il suono (-1…1)
    template <typename OneCycle>
    std::vector<float> render (double seconds, double chipClock, OneCycle&& oneCycle)
    {
        std::vector<float> samples ((size_t) (seconds * sampleRate));
        const auto cyclesPerSample = chipClock / sampleRate;
        double due = 0.0;

        for (auto& sample : samples)
        {
            due += cyclesPerSample;
            const auto cycles = (int) due;
            due -= cycles;

            double sum = 0.0;

            for (int c = 0; c < cycles; ++c)
                sum += oneCycle();

            sample = (float) (sum / cycles);
        }

        return samples;
    }

    // Il condensatore della scheda del C64: per ascoltare Chip mix com'era all'uscita del computer
    inline std::vector<float> c64Output (std::vector<float> samples)
    {
        ChipDsp::DcBlocker capacitor;
        capacitor.prepare (sampleRate);

        for (auto& s : samples)
            s = capacitor.process (s);

        return samples;
    }

    inline juce::File folder()
    {
        return juce::File (IMPLANT_SOURCE_DIR).getChildFile ("test-wav");
    }

    inline bool writeWav (const juce::String& name, const std::vector<float>& samples)
    {
        folder().createDirectory();
        const auto file = folder().getChildFile (name + ".wav");
        file.deleteFile();

        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();

        if (stream == nullptr)
            return false;

        juce::WavAudioFormat wav;
        const auto options = juce::AudioFormatWriterOptions().withSampleRate (sampleRate).withNumChannels (1).withBitsPerSample (16);
        auto writer = wav.createWriterFor (stream, options);

        if (writer == nullptr)
            return false;

        const float* channel = samples.data();
        return writer->writeFromFloatArrays (&channel, 1, (int) samples.size());
    }

    // Lo stesso in stereo (Paula: canali 0 e 3 a sinistra, 1 e 2 a destra)
    inline bool writeWavStereo (const juce::String& name, const std::vector<float>& left, const std::vector<float>& right)
    {
        folder().createDirectory();
        const auto file = folder().getChildFile (name + ".wav");
        file.deleteFile();

        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();

        if (stream == nullptr)
            return false;

        juce::WavAudioFormat wav;
        const auto options = juce::AudioFormatWriterOptions().withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (16);
        auto writer = wav.createWriterFor (stream, options);

        if (writer == nullptr)
            return false;

        const float* channels[] { left.data(), right.data() };
        return writer->writeFromFloatArrays (channels, 2, (int) std::min (left.size(), right.size()));
    }
}
