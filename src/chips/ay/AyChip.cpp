#include "AyChip.h"

#include <algorithm>
#include <cmath>

namespace
{
    // I 16 volumi dell'AY-3-8910, misurati sul chip vero (valori pubblicati, 1 = il massimo)
    constexpr float ayLevels[16] { 0.0f, 0.0137f, 0.0205f, 0.0291f, 0.0423f, 0.0618f, 0.0847f, 0.1369f,
                                   0.1691f, 0.2647f, 0.3527f, 0.4499f, 0.5704f, 0.6873f, 0.8482f, 1.0f };
}

float AyChip::ayVolume (int level)
{
    return ayLevels[std::clamp (level, 0, 15)];
}

float AyChip::ymVolume (int level)
{
    // 32 livelli a 1,5 dB l'uno; lo zero è silenzio (calcolati una volta)
    static const auto levels = []
    {
        std::array<float, 32> table {};

        for (int i = 1; i < 32; ++i)
            table[(size_t) i] = std::pow (2.0f, (float) (i - 31) / 4.0f);

        return table;
    }();

    return levels[(size_t) std::clamp (level, 0, 31)];
}

AyChip::AyChip()
{
    reset();
}

void AyChip::setModel (AyModel newModel)
{
    model = newModel;
    restartEnvelope();
}

void AyChip::setClock (double hz)
{
    chipClock = hz;
    ticksPerInternal = chipClock / 8.0 / (sampleRate * ChipDsp::Decimator4::factor);
}

void AyChip::prepare (double newSampleRate, int maximumBlock)
{
    sampleRate = newSampleRate;
    setClock (chipClock);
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

void AyChip::reset()
{
    registers.fill (0);
    registers[7] = 0x3f; // all'accensione tutto spento nel mixer
    toneCounter.fill (0);
    toneHigh.fill (false);
    noiseCounter = 0;
    noiseRegister = 1;
    restartEnvelope();
    tickLeft = 1.0;

    for (int v = 0; v < voices; ++v)
    {
        voiceDecimator[v].reset();
        oscDecimator[v].reset();
        envDelay[v].reset();
    }

    mixDecimator.reset();
    updateNow();
}

void AyChip::writeRegister (uint8_t address, uint8_t value)
{
    if (address > 15)
        return;

    // I bit che il chip tiene davvero
    static constexpr uint8_t masks[16] { 0xff, 0x0f, 0xff, 0x0f, 0xff, 0x0f, 0x1f, 0xff, 0x1f, 0x1f, 0x1f, 0xff, 0xff, 0x0f, 0xff, 0xff };
    registers[address] = value & masks[address];

    if (address == 13)
        restartEnvelope();

    updateNow();
}

uint16_t AyChip::tonePeriod (int channel) const
{
    const auto period = (uint16_t) (registers[(size_t) channel * 2] | ((registers[(size_t) channel * 2 + 1] & 0x0f) << 8));
    return period == 0 ? 1 : period;
}

void AyChip::restartEnvelope()
{
    envelopeCounter = 0;
    envelopeStepIndex = 0;
    envelopeHolding = false;
    envelopeUp = (registers[13] & 0x04) != 0; // ATT: si parte salendo
}

int AyChip::envelopeLevel() const
{
    if (envelopeHolding)
        return envelopeHoldLevel;

    return envelopeUp ? envelopeStepIndex : steps() - 1 - envelopeStepIndex;
}

float AyChip::levelOf (int channel) const
{
    const auto amplitude = registers[(size_t) (8 + channel)];

    if (amplitude & 0x10)
        return model == AyModel::ym2149 ? ymVolume (envelopeLevel()) : ayVolume (envelopeLevel());

    // Volume fisso: nel YM i 16 valori stanno sui 32 livelli (2 × valore + 1)
    const auto fixed = amplitude & 0x0f;
    return model == AyModel::ym2149 ? (fixed == 0 ? 0.0f : ymVolume (fixed * 2 + 1)) : ayVolume (fixed);
}

// Un passo del chip (un ottavo del suo clock)
void AyChip::tick()
{
    bool changed = false;

    for (int c = 0; c < voices; ++c)
        if (++toneCounter[(size_t) c] >= tonePeriod (c))
        {
            toneCounter[(size_t) c] = 0;
            toneHigh[(size_t) c] = ! toneHigh[(size_t) c];
            changed = true;
        }

    // Il rumore: un registro a 17 bit, il nuovo bit è bit 0 XOR bit 3
    const auto noisePeriod = std::max (1, registers[6] & 0x1f);

    if (++noiseCounter >= noisePeriod * 2)
    {
        noiseCounter = 0;
        const auto bit = (noiseRegister ^ (noiseRegister >> 3)) & 1;
        noiseRegister = (noiseRegister >> 1) | (bit << 16);
        changed = true;
    }

    // L'inviluppo: un gradino ogni 2 × periodo passi (AY, 16 gradini) o ogni periodo (YM, 32 gradini)
    if (! envelopeHolding)
    {
        const auto period = std::max (1, registers[11] | (registers[12] << 8));
        const auto stepTicks = (uint32_t) (model == AyModel::ym2149 ? period : period * 2);

        if (++envelopeCounter >= stepTicks)
        {
            envelopeCounter = 0;
            changed = true;

            if (++envelopeStepIndex >= steps())
            {
                // Finito un giro: secondo la forma (CONT, ATT, ALT, HOLD)
                const auto shape = registers[13];
                const auto cont = (shape & 0x08) != 0, alt = (shape & 0x02) != 0, hold = (shape & 0x01) != 0;
                envelopeStepIndex = 0;

                if (! cont)
                {
                    envelopeHolding = true;
                    envelopeHoldLevel = 0;
                }
                else if (hold)
                {
                    // Si ferma sull'ultimo livello, o sul contrario se ALT
                    const auto top = envelopeUp != alt;
                    envelopeHolding = true;
                    envelopeHoldLevel = top ? steps() - 1 : 0;
                }
                else if (alt)
                {
                    envelopeUp = ! envelopeUp;
                }
            }
        }
    }

    if (changed)
        updateNow();
}

// Quello che esce adesso dai tre canali
void AyChip::updateNow()
{
    const auto mixer = registers[7];
    const auto noiseHigh = (noiseRegister & 1) != 0;
    float sum = 0.0f;

    for (int c = 0; c < voices; ++c)
    {
        const auto toneOff = (mixer >> c) & 1, noiseOff = (mixer >> (c + 3)) & 1;
        const auto on = (toneHigh[(size_t) c] || toneOff) && (noiseHigh || noiseOff);
        nowVoice[(size_t) c] = on ? levelOf (c) : 0.0f;
        nowOsc[(size_t) c] = toneHigh[(size_t) c] ? 1.0f : -1.0f;
        sum += nowVoice[(size_t) c];
    }

    nowMix = sum / (float) voices;
}

void AyChip::renderInternal (int count, const Internal& into)
{
    constexpr int factor = ChipDsp::Decimator4::factor;

    for (int n = 0; n < count; ++n)
    {
        for (int k = 0; k < factor; ++k)
        {
            // La media esatta dei passi che cadono in questo campione interno
            auto need = ticksPerInternal;
            std::array<double, voices> voiceSum {}, oscSum {};
            double mixSum = 0.0;

            while (need > 1.0e-9)
            {
                const auto take = std::min (need, tickLeft);

                for (int c = 0; c < voices; ++c)
                {
                    voiceSum[(size_t) c] += nowVoice[(size_t) c] * take;
                    oscSum[(size_t) c] += nowOsc[(size_t) c] * take;
                }

                mixSum += nowMix * take;
                need -= take;
                tickLeft -= take;

                if (tickLeft <= 1.0e-9)
                {
                    tick();
                    tickLeft = 1.0;
                }
            }

            const auto i = (size_t) (n * factor + k);

            for (int c = 0; c < voices; ++c)
            {
                into.voice[c][i] += (float) (voiceSum[(size_t) c] / ticksPerInternal);
                into.osc[c][i] += (float) (oscSum[(size_t) c] / ticksPerInternal);
            }

            into.mix[i] += (float) (mixSum / ticksPerInternal);
        }

        for (int c = 0; c < voices; ++c)
            into.env[c][n] = std::max (into.env[c][n], levelOf (c));
    }
}

void AyChip::process (int start, int count)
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
