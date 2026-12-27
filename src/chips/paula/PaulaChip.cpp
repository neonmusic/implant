#include "PaulaChip.h"

#include <algorithm>
#include <cmath>

// I filtri della scheda, dai componenti dello schema:
// - fisso, una via: A500 360 Ω e 0,1 µF (4421 Hz); A1200 680 Ω e 6800 pF (34,4 kHz)
// - LED, due vie (Sallen-Key): 10 kΩ, 10 kΩ, 6800 pF, 3900 pF → 3091 Hz, Q 0,660
// A ritardo zero (TPT), a velocità interna.
void PaulaChip::BoardFilter::prepare (double internalRate, PaulaModel model)
{
    const auto fixedHz = model == PaulaModel::a1200 ? 1.0 / (2.0 * ChipDsp::pi * 680.0 * 6.8e-9)
                                                    : 1.0 / (2.0 * ChipDsp::pi * 360.0 * 1.0e-7);
    const auto g = std::tan (ChipDsp::pi * std::min (fixedHz, internalRate * 0.45) / internalRate);
    fixedG = (float) (g / (1.0 + g));

    const auto rc = std::sqrt (1.0e4 * 1.0e4 * 6.8e-9 * 3.9e-9);
    const auto ledHz = 1.0 / (2.0 * ChipDsp::pi * rc);
    const auto q = rc / (3.9e-9 * (1.0e4 + 1.0e4));
    const auto gl = std::tan (ChipDsp::pi * ledHz / internalRate);
    ledK = (float) (1.0 / q);
    ledA1 = (float) (1.0 / (1.0 + gl * (gl + 1.0 / q)));
    ledA2 = (float) gl * ledA1;
    ledA3 = (float) gl * ledA2;
}

float PaulaChip::BoardFilter::process (float x, bool ledOn)
{
    const auto v = (x - fixedState) * fixedG;
    const auto y = v + fixedState;
    fixedState = y + v;

    if (! ledOn)
        return y;

    // Il passa-basso a due vie (state variable): ledBand e ledLow sono i due condensatori
    const auto v3 = y - ledLow;
    const auto v1 = ledA1 * ledBand + ledA2 * v3;
    const auto v2 = ledLow + ledA2 * ledBand + ledA3 * v3;
    ledBand = 2.0f * v1 - ledBand;
    ledLow = 2.0f * v2 - ledLow;
    return v2;
}

PaulaChip::PaulaChip()
    : ownMemory (memorySize, 0), ram (ownMemory.data())
{
    reset();
}

void PaulaChip::setModel (PaulaModel newModel)
{
    model = newModel;
    leftFilter.prepare (sampleRate * ChipDsp::Decimator4::factor, model);
    rightFilter.prepare (sampleRate * ChipDsp::Decimator4::factor, model);
}

void PaulaChip::setClock (double hz)
{
    chipClock = hz;
    ticksPerInternal = chipClock / (sampleRate * ChipDsp::Decimator4::factor);
}

void PaulaChip::loadMemory (uint32_t address, const int8_t* data, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        ram[(address + i) % memorySize] = data[i];
}

void PaulaChip::prepare (double newSampleRate, int maximumBlock)
{
    sampleRate = newSampleRate;
    setClock (chipClock);
    setModel (model);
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

void PaulaChip::reset()
{
    shadow.fill (0);
    dmacon = adkcon = 0;

    for (auto& c : channels)
    {
        c = {};
        c.left = idle;
    }

    for (int v = 0; v < voices; ++v)
    {
        voiceDecimator[v].reset();
        oscDecimator[v].reset();
        envDelay[v].reset();
    }

    leftDecimator.reset();
    rightDecimator.reset();
    leftFilter.reset();
    rightFilter.reset();
}

void PaulaChip::writeRegister (uint8_t address, uint8_t value)
{
    shadow[address] = value;

    // Il byte alto aspetta; la parola vale col byte basso
    if (address & 1)
        writeWord ((uint16_t) (address & 0xfe), (uint16_t) ((shadow[(size_t) (address & 0xfe)] << 8) | value));
}

void PaulaChip::writeWord (uint16_t address, uint16_t value)
{
    if (address < 0xfe)
    {
        shadow[address] = (uint8_t) (value >> 8);
        shadow[(size_t) address + 1] = (uint8_t) (value & 0xff);
    }

    if (address == PaulaRegister::dmacon)
    {
        std::array<bool, voices> was {};

        for (int c = 0; c < voices; ++c)
            was[(size_t) c] = dmaOn (c);

        if (value & PaulaRegister::set)
            dmacon |= (uint16_t) (value & 0x7fff);
        else
            dmacon &= (uint16_t) ~value;

        for (int c = 0; c < voices; ++c)
        {
            if (dmaOn (c) && ! was[(size_t) c])
                startDma (c);
            else if (! dmaOn (c) && was[(size_t) c])
            {
                // Il DMA si ferma: il canale tiene il suo ultimo campione
                channels[(size_t) c].dma = false;
                channels[(size_t) c].left = idle;
            }
        }
    }
    else if (address == PaulaRegister::adkcon)
    {
        if (value & PaulaRegister::set)
            adkcon |= (uint16_t) (value & 0x7fff);
        else
            adkcon &= (uint16_t) ~value;
    }
    else if (address >= PaulaRegister::channel (0) && address < PaulaRegister::channel (voices))
    {
        const auto offset = (uint16_t) (address - PaulaRegister::channel (0));
        writeChannel (offset / 0x10, offset % 0x10, value);
    }
}

void PaulaChip::writeChannel (int channel, uint16_t offset, uint16_t value)
{
    auto& c = channels[(size_t) channel];

    switch (offset)
    {
        case PaulaRegister::lch: c.location = (c.location & 0xffff) | ((uint32_t) (value & 0x1f) << 16); break;
        case PaulaRegister::lcl: c.location = (c.location & 0x1f0000) | (value & 0xfffe); break;
        case PaulaRegister::len: c.length = value; break;
        case PaulaRegister::per: c.period = value; break;
        case PaulaRegister::vol: c.volume = value & 0x7f; break;

        case PaulaRegister::dat:
            c.data = value;

            // A mano (DMA spento): se il canale è fermo parte con questa parola, se no la suona dopo quella in corso
            if (! c.dma)
            {
                if (c.manual)
                {
                    c.pending = true;
                }
                else
                {
                    c.manual = true;
                    c.word = value;
                    c.byteIndex = 0;
                    c.sample = (int8_t) (value >> 8);
                    c.left = periodOf (channel);
                }
            }
            break;

        default: break;
    }
}

bool PaulaChip::takeInterrupt (int channel)
{
    auto& c = channels[(size_t) channel];
    const auto was = c.interrupt;
    c.interrupt = false;
    return was;
}

bool PaulaChip::dmaOn (int channel) const
{
    return (dmacon & PaulaRegister::dmaEnable) != 0 && (dmacon & (1 << channel)) != 0;
}

bool PaulaChip::modulates (int channel) const
{
    return ((adkcon >> channel) & 0x11) != 0;
}

float PaulaChip::volumeOf (int channel) const
{
    const auto volume = channels[(size_t) channel].volume;
    return (volume & 0x40) ? 1.0f : (float) (volume & 0x3f) / 64.0f;
}

double PaulaChip::periodOf (int channel) const
{
    const auto& c = channels[(size_t) channel];
    const auto period = c.period == 0 ? 65536.0 : (double) c.period;

    // Col DMA, una parola per riga dello schermo: non più veloce di così
    return c.dma ? std::max (period, 113.0) : period;
}

uint16_t PaulaChip::readWord (uint32_t address) const
{
    address &= memoryMask() & ~1u;
    return (uint16_t) (((uint8_t) ram[address] << 8) | (uint8_t) ram[address + 1]);
}

void PaulaChip::fetchWord (Channel& c)
{
    // Finito il campione: si riprende da dove dicono adesso i registri (il loop), con l'interruzione
    if (c.wordsLeft == 0)
    {
        c.pointer = c.location;
        c.wordsLeft = c.length == 0 ? 65536u : c.length;
        c.interrupt = true;
    }

    c.word = readWord (c.pointer);
    c.pointer = (c.pointer + 2) & memoryMask();
    --c.wordsLeft;
}

void PaulaChip::startDma (int channel)
{
    auto& c = channels[(size_t) channel];
    c.dma = true;
    c.manual = c.pending = false;
    c.attachVolumeNext = true;
    c.pointer = c.location;
    c.wordsLeft = c.length == 0 ? 65536u : c.length;
    c.interrupt = true;
    c.byteIndex = 1; // la prima parola arriva subito
    c.left = 0.0;
    nextSample (channel);
}

// Il prossimo campione del canale (o, per un canale che comanda, la prossima parola per il canale dopo)
void PaulaChip::nextSample (int channel)
{
    auto& c = channels[(size_t) channel];

    if (c.dma && modulates (channel))
    {
        fetchWord (c);
        const auto volumeBit = (adkcon >> channel) & 1, periodBit = (adkcon >> (channel + 4)) & 1;
        const auto toVolume = volumeBit && (! periodBit || c.attachVolumeNext);
        c.attachVolumeNext = ! toVolume;

        if (channel + 1 < voices)
        {
            auto& next = channels[(size_t) channel + 1];

            if (toVolume)
                next.volume = c.word & 0x7f;
            else
                next.period = c.word;
        }

        c.sample = 0;
        c.left += periodOf (channel);
        return;
    }

    if (c.dma)
    {
        if (c.byteIndex == 0)
        {
            c.byteIndex = 1;
            c.sample = (int8_t) (c.word & 0xff);
        }
        else
        {
            fetchWord (c);
            c.byteIndex = 0;
            c.sample = (int8_t) (c.word >> 8);
        }

        c.left += periodOf (channel);
        return;
    }

    if (c.manual)
    {
        if (c.byteIndex == 0)
        {
            c.byteIndex = 1;
            c.sample = (int8_t) (c.word & 0xff);
            c.left += periodOf (channel);
        }
        else if (c.pending)
        {
            c.pending = false;
            c.word = c.data;
            c.byteIndex = 0;
            c.sample = (int8_t) (c.word >> 8);
            c.interrupt = true;
            c.left += periodOf (channel);
        }
        else
        {
            // La parola è finita e non ne è arrivata un'altra: il canale tiene l'ultimo campione
            c.manual = false;
            c.interrupt = true;
            c.left = idle;
        }

        return;
    }

    c.left = idle;
}

void PaulaChip::renderInternal (int count, const StereoInternal& into)
{
    constexpr int factor = ChipDsp::Decimator4::factor;

    for (int n = 0; n < count; ++n)
    {
        for (int k = 0; k < factor; ++k)
        {
            // La media esatta dei gradini che cadono in questo campione interno, canale per canale
            const auto i = (size_t) (n * factor + k);
            std::array<float, voices> voice {};

            for (int ch = 0; ch < voices; ++ch)
            {
                auto& c = channels[(size_t) ch];
                const auto heard = ! modulates (ch);
                auto need = ticksPerInternal;
                double voiceSum = 0.0, oscSum = 0.0;

                while (need > 1.0e-9)
                {
                    const auto take = std::min (need, c.left);
                    const auto osc = c.sample / 128.0;
                    oscSum += osc * take;

                    if (heard)
                        voiceSum += osc * volumeOf (ch) * take;

                    need -= take;
                    c.left -= take;

                    if (c.left <= 1.0e-9)
                        nextSample (ch);
                }

                voice[(size_t) ch] = (float) (voiceSum / ticksPerInternal);
                into.voice[ch][i] += voice[(size_t) ch];
                into.osc[ch][i] += (float) (oscSum / ticksPerInternal);
            }

            // I due piedini: 0 e 3 a sinistra, 1 e 2 a destra; poi la scheda
            into.left[i] += leftFilter.process (0.5f * (voice[0] + voice[3]), led);
            into.right[i] += rightFilter.process (0.5f * (voice[1] + voice[2]), led);
        }

        for (int ch = 0; ch < voices; ++ch)
            into.env[ch][n] = std::max (into.env[ch][n], modulates (ch) ? 0.0f : volumeOf (ch));
    }
}

void PaulaChip::process (int start, int count)
{
    constexpr int factor = ChipDsp::Decimator4::factor;
    const auto internalCount = (size_t) (count * factor);

    for (int v = 0; v < voices; ++v)
    {
        std::fill_n (internalVoice[v].begin(), internalCount, 0.0f);
        std::fill_n (internalOsc[v].begin(), internalCount, 0.0f);
        std::fill_n (internalEnv[v].begin(), (size_t) count, 0.0f);
    }

    std::fill_n (internalLeft.begin(), internalCount, 0.0f);
    std::fill_n (internalRight.begin(), internalCount, 0.0f);

    StereoInternal into {};

    for (int v = 0; v < voices; ++v)
    {
        into.voice[v] = internalVoice[v].data();
        into.osc[v] = internalOsc[v].data();
        into.env[v] = internalEnv[v].data();
    }

    into.left = internalLeft.data();
    into.right = internalRight.data();
    renderInternal (count, into);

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

            leftDecimator.push (internalLeft[i]);
            rightDecimator.push (internalRight[i]);
        }

        const auto o = (size_t) (start + n);

        for (int v = 0; v < voices; ++v)
        {
            voiceOut[v][o] = voiceDecimator[v].output();
            oscOut[v][o] = oscDecimator[v].output();
            envOut[v][o] = envDelay[v].process (internalEnv[v][(size_t) n]);
        }

        leftOut[o] = leftDecimator.output();
        rightOut[o] = rightDecimator.output();
        mixOut[o] = 0.5f * (leftOut[o] + rightOut[o]);
    }
}
