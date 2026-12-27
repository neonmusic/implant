#include "SidChip.h"

SidChip::SidChip()
{
    for (int v = 0; v < voices; ++v)
        osc[v].setSyncSource (&osc[(v + voices - 1) % voices]); // 1 segue 3, 2 segue 1, 3 segue 2

    setModel (model);

    reset();
}

void SidChip::setModel (SidModel newModel)
{
    model = newModel;
    filter.setModel (model);
    waveZero = model == SidModel::mos6581 ? (float) 0x380 : 2048.0f;
    mixerDc = model == SidModel::mos6581 ? 0.9f : 0.05f;
}

void SidChip::setClock (double hz)
{
    chipClock = hz;
    cyclesPerInternal = chipClock / (sampleRate * ChipDsp::Decimator4::factor);
}

void SidChip::setAuthenticAdsr (bool on)
{
    for (auto& e : env)
        e.setAuthentic (on);
}

void SidChip::prepare (double newSampleRate, int maximumBlock)
{
    sampleRate = newSampleRate;
    filter.setSampleRate (sampleRate * ChipDsp::Decimator4::factor);
    setClock (chipClock);

    for (int v = 0; v < voices; ++v)
    {
        voiceOut[v].assign ((size_t) maximumBlock, 0.0f);
        oscOut[v].assign ((size_t) maximumBlock, 0.0f);
        envOut[v].assign ((size_t) maximumBlock, 0.0f);
        internalVoice[v].assign ((size_t) maximumBlock * ChipDsp::Decimator4::factor, 0.0f);
        internalOsc[v].assign ((size_t) maximumBlock * ChipDsp::Decimator4::factor, 0.0f);
        internalEnv[v].assign ((size_t) maximumBlock, 0.0f);
    }

    mixOut.assign ((size_t) maximumBlock, 0.0f);
    internalMix.assign ((size_t) maximumBlock * ChipDsp::Decimator4::factor, 0.0f);
    reset();
}

void SidChip::reset()
{
    for (int v = 0; v < voices; ++v)
    {
        osc[v].reset();
        env[v].reset();
        voiceDecimator[v].reset();
        oscDecimator[v].reset();
        envDelay[v].reset();
    }

    filter.reset();
    mixDecimator.reset();

    for (auto& r : registers)
        r = 0;

    filterVoices = 0;
    voice3Off = false;
    volume = 0.0f;
    filter.setCutoff (0);
    filter.setResonance (0);
    filter.setModes (false, false, false);
    due = 0.0;
}

void SidChip::writeRegister (uint8_t address, uint8_t value)
{
    if (address > 0x18)
        return;

    registers[address] = value;

    if (address < 0x15)
    {
        const auto v = address / 7;
        const auto base = (uint8_t) (v * 7);

        switch (address - base)
        {
            case 0: case 1: osc[v].setFrequency ((uint16_t) (registers[base] | (registers[base + 1] << 8))); break;
            case 2: case 3: osc[v].setPulseWidth ((uint16_t) (registers[base + 2] | ((registers[base + 3] & 0x0f) << 8))); break;
            case 4:         osc[v].setControl (value); env[v].setGate ((value & SidOscillator::gate) != 0); break;
            case 5:         env[v].setAttackDecay (value); break;
            case 6:         env[v].setSustainRelease (value); break;
            default: break;
        }

        return;
    }

    switch (address)
    {
        case 0x15:
        case 0x16:
            filter.setCutoff ((uint16_t) ((registers[0x15] & 0x07) | (registers[0x16] << 3)));
            break;

        case 0x17:
            filter.setResonance (value >> 4);
            filterVoices = value & 0x07; // il bit 3 è l'ingresso esterno: per ora niente
            break;

        case 0x18:
            filter.setModes ((value & 0x10) != 0, (value & 0x20) != 0, (value & 0x40) != 0);
            voice3Off = (value & 0x80) != 0;
            volume = (float) (value & 0x0f) / 15.0f;
            break;

        default:
            break;
    }
}

uint8_t SidChip::readRegister (uint8_t address) const
{
    switch (address)
    {
        case 0x1b: return (uint8_t) (osc[2].output() >> 4);
        case 0x1c: return env[2].output();
        default:   return 0; // gli altri registri del chip vero si possono solo scrivere
    }
}

void SidChip::renderInternal (int count, const Internal& into)
{
    constexpr float voiceScale = 1.0f / (2048.0f * 255.0f), oscScale = 1.0f / 2048.0f;
    constexpr int factor = ChipDsp::Decimator4::factor;

    for (int n = 0; n < count; ++n)
    {
        for (int k = 0; k < factor; ++k)
        {
            due += cyclesPerInternal;
            const auto cycles = (int) due;
            due -= cycles;

            // Ciclo per ciclo: la media dei cicli di questo campione interno
            float voiceSum[voices] {}, oscSum[voices] {};

            for (int c = 0; c < cycles; ++c)
            {
                for (auto& o : osc) o.clock();
                for (auto& o : osc) o.applySync();
                for (auto& e : env) e.clock();

                for (int v = 0; v < voices; ++v)
                {
                    const auto out = (float) osc[v].output();
                    voiceSum[v] += (out - waveZero) * (float) env[v].output();
                    oscSum[v] += out - 2048.0f;
                }
            }

            const auto perCycle = cycles > 0 ? 1.0f / (float) cycles : 0.0f;
            const auto i = (size_t) (n * factor + k);
            float filtered = 0.0f, direct = 0.0f;

            for (int v = 0; v < voices; ++v)
            {
                const auto voice = voiceSum[v] * perCycle * voiceScale;
                into.voice[v][i] += voice;
                into.osc[v][i] += oscSum[v] * perCycle * oscScale;

                if (filterVoices & (1 << v))
                    filtered += voice;
                else if (! (v == 2 && voice3Off)) // la voce 3 spenta vale solo se non passa dal filtro, come nel chip
                    direct += voice;
            }

            into.mix[i] += (filter.process (filtered) + direct + mixerDc) / (float) voices * volume;
        }

        for (int v = 0; v < voices; ++v)
            into.env[v][n] = std::max (into.env[v][n], (float) env[v].output() / 255.0f);
    }
}

void SidChip::process (int start, int count)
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
    renderInternal (count, { { internalVoice[0].data(), internalVoice[1].data(), internalVoice[2].data() },
                             { internalOsc[0].data(), internalOsc[1].data(), internalOsc[2].data() },
                             internalMix.data(),
                             { internalEnv[0].data(), internalEnv[1].data(), internalEnv[2].data() } });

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

            mixDecimator.push (internalMix[i]);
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
