#include "SidBank.h"

SidBank::SidBank() = default;

void SidBank::setModel (SidModel model)
{
    for (auto& c : chips)
        c.setModel (model);
}

void SidBank::setClock (double hz)
{
    for (auto& c : chips)
        c.setClock (hz);
}

void SidBank::setAuthenticAdsr (bool on)
{
    for (auto& c : chips)
        c.setAuthenticAdsr (on);
}

void SidBank::prepare (double sampleRate, int maximumBlock)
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
    mixOut.assign ((size_t) maximumBlock, 0.0f);
    reset();
}

void SidBank::reset()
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

void SidBank::writeRegister (uint8_t address, uint8_t value)
{
    for (auto& c : chips)
        c.writeRegister (address, value);
}

void SidBank::process (int start, int count)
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

    const SidChip::Internal into { { internalVoice[0].data(), internalVoice[1].data(), internalVoice[2].data() },
                                   { internalOsc[0].data(), internalOsc[1].data(), internalOsc[2].data() },
                                   internalMix.data(),
                                   { internalEnv[0].data(), internalEnv[1].data(), internalEnv[2].data() } };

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
