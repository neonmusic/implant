#include "PokeyBank.h"

#include <algorithm>

PokeyBank::PokeyBank() = default;

void PokeyBank::setClock (double hz)
{
    for (auto& c : chips)
        c.setClock (hz);
}

void PokeyBank::prepare (double sampleRate, int maximumBlock)
{
    for (auto& c : chips)
        c.prepare (sampleRate, maximumBlock);

    const auto internal = (size_t) maximumBlock * ChipDsp::Decimator4::factor;

    for (int v = 0; v < voices; ++v)
    {
        internalVoice[v].assign (internal, 0.0f);
        internalOsc[v].assign (internal, 0.0f);
        internalEnv[v].assign ((size_t) maximumBlock, 0.0f);
        voiceOut[v].assign ((size_t) maximumBlock, 0.0f);
        oscOut[v].assign ((size_t) maximumBlock, 0.0f);
        envOut[v].assign ((size_t) maximumBlock, 0.0f);
    }

    internalMix.assign (internal, 0.0f);
    scratch.assign (internal, 0.0f);
    scratchEnv.assign ((size_t) maximumBlock, 0.0f);
    mixOut.assign ((size_t) maximumBlock, 0.0f);
    reset();
}

void PokeyBank::reset()
{
    for (auto& c : chips)
        c.reset();

    for (int v = 0; v < voices; ++v)
    {
        voiceDecimator[v].reset();
        oscDecimator[v].reset();
        envDelay[v].reset();
    }

    mixDecimator.reset();
}

void PokeyBank::writeRegister (uint8_t address, uint8_t value)
{
    for (auto& c : chips)
        c.writeRegister (address, value);
}

void PokeyBank::process (int start, int count)
{
    constexpr int factor = ChipDsp::Decimator4::factor;
    const auto internalCount = (size_t) (count * factor);

    for (int v = 0; v < voices; ++v)
    {
        std::fill_n (internalVoice[v].begin(), internalCount, 0.0f);
        std::fill_n (internalOsc[v].begin(), internalCount, 0.0f);
        std::fill_n (internalEnv[v].begin(), (size_t) count, 0.0f);
    }

    std::fill_n (internalMix.begin(), internalCount, 0.0f);

    // Ogni canale va nella sua voce (o nel cestino)
    PokeyChip::QuadInternal into {};
    into.mix = internalMix.data();

    for (int ch = 0; ch < voices; ++ch)
    {
        into.voice[ch] = scratch.data();
        into.osc[ch] = scratch.data();
        into.env[ch] = scratchEnv.data();
    }

    for (int v = 0; v < voices; ++v)
        if (const auto ch = routing[(size_t) v]; ch >= 0 && ch < voices)
        {
            into.voice[ch] = internalVoice[v].data();
            into.osc[ch] = internalOsc[v].data();
            into.env[ch] = internalEnv[v].data();
        }

    for (int c = 0; c < chipCount; ++c)
        chips[(size_t) c].renderInternal (count, into);

    for (int n = 0; n < count; ++n)
    {
        for (int k = 0; k < factor; ++k)
        {
            const auto i = (size_t) (n * factor + k);

            for (int v = 0; v < voices; ++v)
            {
                voiceDecimator[v].push (internalVoice[v][i]);
                oscDecimator[v].push (internalOsc[v][i]);
            }

            mixDecimator.push (internalMix[i] * mixGain);
        }

        const auto o = (size_t) (start + n);

        for (int v = 0; v < voices; ++v)
        {
            voiceOut[v][o] = voiceDecimator[v].output();
            oscOut[v][o] = oscDecimator[v].output();
            envOut[v][o] = envDelay[v].process (internalEnv[v][(size_t) n]);
        }

        mixOut[o] = mixDecimator.output();
    }
}
