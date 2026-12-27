#include "PaulaBank.h"

#include <algorithm>

PaulaBank::PaulaBank()
    : memory (PaulaChip::memorySize, 0)
{
    for (auto& c : chips)
        c.shareMemory (memory.data());
}

void PaulaBank::setModel (PaulaModel model)
{
    for (auto& c : chips)
        c.setModel (model);
}

void PaulaBank::setClock (double hz)
{
    for (auto& c : chips)
        c.setClock (hz);
}

void PaulaBank::setLedFilter (bool on)
{
    for (auto& c : chips)
        c.setLedFilter (on);
}

void PaulaBank::loadMemory (uint32_t address, const int8_t* data, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        memory[(address + i) % PaulaChip::memorySize] = data[i];
}

void PaulaBank::prepare (double sampleRate, int maximumBlock)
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

    internalLeft.assign (internal, 0.0f);
    internalRight.assign (internal, 0.0f);
    leftOut.assign ((size_t) maximumBlock, 0.0f);
    rightOut.assign ((size_t) maximumBlock, 0.0f);
    mixOut.assign ((size_t) maximumBlock, 0.0f);
    reset();
}

void PaulaBank::reset()
{
    for (auto& c : chips)
        c.reset();

    for (int v = 0; v < voices; ++v)
    {
        voiceDecimator[v].reset();
        oscDecimator[v].reset();
        envDelay[v].reset();
    }

    leftDecimator.reset();
    rightDecimator.reset();
}

void PaulaBank::writeRegister (uint8_t address, uint8_t value)
{
    for (auto& c : chips)
        c.writeRegister (address, value);
}

void PaulaBank::process (int start, int count)
{
    constexpr int factor = ChipDsp::Decimator4::factor;
    const auto internalCount = (size_t) (count * factor);
    PaulaChip::StereoInternal into {};

    for (int v = 0; v < voices; ++v)
    {
        std::fill_n (internalVoice[v].begin(), internalCount, 0.0f);
        std::fill_n (internalOsc[v].begin(), internalCount, 0.0f);
        std::fill_n (internalEnv[v].begin(), (size_t) count, 0.0f);
        into.voice[v] = internalVoice[v].data();
        into.osc[v] = internalOsc[v].data();
        into.env[v] = internalEnv[v].data();
    }

    std::fill_n (internalLeft.begin(), internalCount, 0.0f);
    std::fill_n (internalRight.begin(), internalCount, 0.0f);
    into.left = internalLeft.data();
    into.right = internalRight.data();

    for (int c = 0; c < chipCount; ++c)
        chips[(size_t) c].renderInternal (count, into);

    // La larghezza: ogni lato prende un po' dell'altro
    const auto same = 0.5f * (1.0f + width), other = 0.5f * (1.0f - width);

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

            leftDecimator.push (internalLeft[i] * mixGain);
            rightDecimator.push (internalRight[i] * mixGain);
        }

        const auto o = (size_t) (start + n);

        for (int v = 0; v < voices; ++v)
        {
            voiceOut[v][o] = voiceDecimator[v].output();
            oscOut[v][o] = oscDecimator[v].output();
            envOut[v][o] = envDelay[v].process (internalEnv[v][(size_t) n]);
        }

        const auto l = leftDecimator.output(), r = rightDecimator.output();
        leftOut[o] = same * l + other * r;
        rightOut[o] = same * r + other * l;
        mixOut[o] = 0.5f * (l + r);
    }
}
