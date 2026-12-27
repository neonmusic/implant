#include "PokeyChip.h"

#include <algorithm>
#include <climits>

namespace
{
    // I contatori polinomiali, come sequenze di bit (un bit per colpo di clock), calcolati una volta.
    // 4 e 5 bit: il nuovo bit entra a destra ed è NOT (bit 2 XOR bit n-1), si parte da 0.
    // 9 bit: scorre a destra, entra in cima bit 0 XOR bit 5. 17 bit: scorre a destra, il bit 7 diventa bit 8 XOR
    // bit 13, in cima rientra il bit 0. 9 e 17 partono da tutti 1. Tutti fanno il giro più lungo possibile.
    struct Polys
    {
        std::vector<uint8_t> p4, p5, p9, p17;

        Polys()
        {
            const auto shortPoly = [] (int bits)
            {
                std::vector<uint8_t> seq;
                const auto length = (1 << bits) - 1;
                uint32_t s = 0;

                for (int i = 0; i < length; ++i)
                {
                    const auto in = 1u ^ (((s >> 2) ^ (s >> (bits - 1))) & 1u);
                    s = ((s << 1) | in) & (uint32_t) length;
                    seq.push_back ((uint8_t) (s & 1u));
                }

                return seq;
            };

            p4 = shortPoly (4);
            p5 = shortPoly (5);

            uint32_t s = 0x1ff;

            for (int i = 0; i < 511; ++i)
            {
                s = (s >> 1) | (((s ^ (s >> 5)) & 1u) << 8);
                p9.push_back ((uint8_t) (s & 1u));
            }

            s = 0x1ffff;

            for (int i = 0; i < 131071; ++i)
            {
                const auto in = ((s >> 8) ^ (s >> 13)) & 1u;
                auto t = s >> 1;
                t = (t & ~(1u << 7)) | (in << 7);
                t = (t & ~(1u << 16)) | ((s & 1u) << 16);
                s = t;
                p17.push_back ((uint8_t) (s & 1u));
            }
        }
    };

    const Polys& polys()
    {
        static const Polys table;
        return table;
    }
}

int PokeyChip::polyLength (int bits)
{
    return (1 << bits) - 1;
}

bool PokeyChip::polyBit (int bits, int index)
{
    const auto& p = polys();
    const auto& seq = bits == 4 ? p.p4 : (bits == 5 ? p.p5 : (bits == 9 ? p.p9 : p.p17));
    return seq[(size_t) (index % (int) seq.size())] != 0;
}

float PokeyChip::pinOutput (int volumeSum)
{
    // Saturazione morbida: y = s / (s + 60), normalizzata perché quattro canali a 15 diano 1 (scelta a orecchio)
    const auto s = (float) std::clamp (volumeSum, 0, 60);
    return 2.0f * s / (s + 60.0f);
}

PokeyChip::PokeyChip()
{
    polys();
    reset();
}

void PokeyChip::setClock (double hz)
{
    chipClock = hz;
    ticksPerInternal = chipClock / (sampleRate * ChipDsp::Decimator4::factor);
}

void PokeyChip::prepare (double newSampleRate, int maximumBlock)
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

void PokeyChip::reset()
{
    registers.fill (0);
    registers[Pokey::skctl] = 0x03; // acceso, come lo lascia il sistema operativo dell'Atari
    poly4Index = poly5Index = poly9Index = poly17Index = 0;
    divider64 = divider15 = 0;
    configure();
    restartAll();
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

void PokeyChip::writeRegister (uint8_t address, uint8_t value)
{
    if (address > 15)
        return;

    registers[address] = value;

    if (address == Pokey::stimer)
        restartAll();

    if (address == Pokey::audctl)
    {
        configure();

        // Un filtro spento lascia il canale com'è
        if ((value & Pokey::filter1by3) == 0)
            channels[0].latch = true;

        if ((value & Pokey::filter2by4) == 0)
            channels[1].latch = true;
    }

    if (address == Pokey::skctl && ! running())
    {
        // Bit 0-1 a zero: il chip si ferma, contatori polinomiali e divisori tornano all'inizio
        poly4Index = poly5Index = poly9Index = poly17Index = 0;
        divider64 = divider15 = 0;
    }

    updateNow();
}

uint8_t PokeyChip::readRegister (uint8_t address) const
{
    if (address == Pokey::random)
    {
        // 8 bit del contatore a 17 (o 9) bit, come escono in fila
        const auto nine = (registers[Pokey::audctl] & Pokey::poly9) != 0;
        uint8_t value = 0;

        for (int b = 0; b < 8; ++b)
            value = (uint8_t) ((value << 1) | (polyBit (nine ? 9 : 17, (nine ? poly9Index : poly17Index) + b) ? 1 : 0));

        return value;
    }

    return address < 16 ? registers[address] : 0;
}

bool PokeyChip::fast (int channel) const
{
    const auto ctl = registers[Pokey::audctl];
    return (channel == 0 && (ctl & Pokey::fast1)) || (channel == 2 && (ctl & Pokey::fast3));
}

bool PokeyChip::joinedLow (int channel) const
{
    const auto ctl = registers[Pokey::audctl];
    return (channel == 0 && (ctl & Pokey::join12)) || (channel == 2 && (ctl & Pokey::join34));
}

bool PokeyChip::joinedHigh (int channel) const
{
    return (channel == 1 || channel == 3) && joinedLow (channel - 1);
}

// I colpi fra il contatore che arriva a 0 e il giro: 1 (subito) a 64 e 15 kHz; a 1,79 MHz il chip ne aggiunge 3
// (AUDF + 4), uniti in 16 bit 6 (AUDF + 7)
int PokeyChip::delayOf (int channel) const
{
    if (joinedHigh (channel))
        return fast (channel - 1) ? 7 : 1;

    if (joinedLow (channel))
        return 1;

    return fast (channel) ? 4 : 1;
}

int PokeyChip::periodOf (int channel) const
{
    const auto base = (registers[Pokey::audctl] & Pokey::clock15) ? PokeyClock::divide15 : PokeyClock::divide64;

    if (joinedHigh (channel))
    {
        const auto f16 = registers[Pokey::audf (channel - 1)] + 256 * registers[Pokey::audf (channel)];
        return fast (channel - 1) ? f16 + 7 : (f16 + 1) * base;
    }

    const auto f = registers[Pokey::audf (channel)];
    return fast (channel) ? f + 4 : (f + 1) * base;
}

bool PokeyChip::audible (int channel) const
{
    const auto& c = channels[(size_t) channel];
    return (registers[Pokey::audc (channel)] & Pokey::volumeOnly) != 0 || (c.output != c.latch);
}

void PokeyChip::configure()
{
    for (int ch = 0; ch < voices; ++ch)
    {
        counts[(size_t) ch] = joinedHigh (ch) ? Counts::fromLow : (fast (ch) ? Counts::fast : Counts::base);
        delays[(size_t) ch] = delayOf (ch);
        lowHalf[(size_t) ch] = joinedLow (ch);
    }

    use15 = (registers[Pokey::audctl] & Pokey::clock15) != 0;
}

void PokeyChip::reload (int channel)
{
    auto& c = channels[(size_t) channel];
    c.counter = (uint8_t) (255 - registers[Pokey::audf (channel)]);
    c.borrow = 0;
}

// STIMER: i quattro divisori ripartono insieme, le uscite a zero
void PokeyChip::restartAll()
{
    for (int c = 0; c < voices; ++c)
    {
        reload (c);
        channels[(size_t) c].output = false;
        channels[(size_t) c].latch = true;
    }
}

// Un colpo per il divisore di un canale: conta (se oggi gli tocca) o aspetta il giro
void PokeyChip::advance (int channel, std::array<bool, voices>& events)
{
    auto& c = channels[(size_t) channel];
    const auto mode = counts[(size_t) channel];
    const auto clocked = mode == Counts::fast || (mode == Counts::fromLow ? events[(size_t) (channel - 1)] : (use15 ? divider15 == 0 : divider64 == 0));

    if (c.borrow > 0)
    {
        events[(size_t) channel] = --c.borrow == 0;
        return;
    }

    if (! clocked)
        return;

    c.counter = (uint8_t) (c.counter + 1);

    if (c.counter == 0)
    {
        c.borrow = delays[(size_t) channel] - 1;
        events[(size_t) channel] = c.borrow == 0;
    }
}

// Un colpo di clock del chip. Vero se qualche canale ha fatto il giro (poi updateNow)
bool PokeyChip::tick()
{
    if (! running())
        return false;

    const auto& p = polys();

    if (++poly4Index >= 15) poly4Index = 0;
    if (++poly5Index >= 31) poly5Index = 0;
    if (++poly9Index >= 511) poly9Index = 0;
    if (++poly17Index >= 131071) poly17Index = 0;
    if (++divider64 >= PokeyClock::divide64) divider64 = 0;
    if (++divider15 >= PokeyClock::divide15) divider15 = 0;

    std::array<bool, voices> events {};

    for (int ch = 0; ch < voices; ++ch)
        advance (ch, events);

    if (! (events[0] || events[1] || events[2] || events[3]))
        return false;

    // Il giro di un canale unito in basso non lo ricarica (conta altri 256); quello in alto ricarica la coppia
    for (int ch = 0; ch < voices; ++ch)
        if (events[(size_t) ch] && ! lowHalf[(size_t) ch])
        {
            reload (ch);

            if (counts[(size_t) ch] == Counts::fromLow)
                reload (ch - 1);
        }

    // Il filtro passa-alto ricorda l'uscita di prima del canale 1 (o 2) al giro del 3 (o del 4)
    const auto ctl = registers[Pokey::audctl];

    if ((ctl & Pokey::filter1by3) && events[2])
        channels[0].latch = channels[0].output;

    if ((ctl & Pokey::filter2by4) && events[3])
        channels[1].latch = channels[1].output;

    // Le uscite: il contatore a 5 bit lascia passare il giro (o la distorsione lo salta), poi tono puro o rumore
    const auto poly5High = p.p5[(size_t) poly5Index] != 0;

    for (int ch = 0; ch < voices; ++ch)
    {
        if (! events[(size_t) ch])
            continue;

        const auto audc = registers[Pokey::audc (ch)];

        if ((audc & Pokey::notPoly5) == 0 && ! poly5High)
            continue;

        auto& c = channels[(size_t) ch];

        if (audc & Pokey::pure)
            c.output = ! c.output;
        else if (audc & Pokey::poly4)
            c.output = p.p4[(size_t) poly4Index] != 0;
        else
            c.output = ((ctl & Pokey::poly9) ? p.p9[(size_t) poly9Index] : p.p17[(size_t) poly17Index]) != 0;
    }

    return true;
}

// Quanti colpi di fila sicuramente senza giri: nessun canale arriva a 0 e nessun ritardo finisce
int PokeyChip::quietTicks() const
{
    if (! running())
        return INT_MAX;

    const auto base = use15 ? PokeyClock::divide15 : PokeyClock::divide64;
    const auto toBase = base - (use15 ? divider15 : divider64);
    auto quiet = INT_MAX;

    for (int ch = 0; ch < voices; ++ch)
    {
        const auto& c = channels[(size_t) ch];
        const auto left = 256 - (int) c.counter; // gli aumenti che mancano al giro

        if (c.borrow > 0)
            quiet = std::min (quiet, c.borrow - 1);
        else if (counts[(size_t) ch] == Counts::fast)
            quiet = std::min (quiet, left - 1);
        else if (counts[(size_t) ch] == Counts::base)
            quiet = std::min (quiet, toBase + (left - 1) * base - 1);
    }

    return quiet;
}

// Tanti colpi in uno, quando quietTicks() dice che non succede niente: lo stesso stato di altrettanti tick()
void PokeyChip::skip (int ticks)
{
    if (! running())
        return;

    poly4Index = (poly4Index + ticks) % 15;
    poly5Index = (poly5Index + ticks) % 31;
    poly9Index = (poly9Index + ticks) % 511;
    poly17Index = (poly17Index + ticks) % 131071;
    const auto baseTicks = use15 ? (divider15 + ticks) / PokeyClock::divide15 : (divider64 + ticks) / PokeyClock::divide64;
    divider64 = (divider64 + ticks) % PokeyClock::divide64;
    divider15 = (divider15 + ticks) % PokeyClock::divide15;

    for (int ch = 0; ch < voices; ++ch)
    {
        auto& c = channels[(size_t) ch];

        if (c.borrow > 0)
            c.borrow -= ticks;
        else if (counts[(size_t) ch] == Counts::fast)
            c.counter = (uint8_t) (c.counter + ticks);
        else if (counts[(size_t) ch] == Counts::base)
            c.counter = (uint8_t) (c.counter + baseTicks);
    }
}

// Quello che esce adesso dai quattro canali e dal piedino
void PokeyChip::updateNow()
{
    int sum = 0;

    for (int ch = 0; ch < voices; ++ch)
    {
        const auto on = audible (ch);
        const auto volume = registers[Pokey::audc (ch)] & 0x0f;
        nowVoice[(size_t) ch] = on ? (float) volume / 15.0f : 0.0f;
        nowOsc[(size_t) ch] = on ? 1.0f : -1.0f;
        sum += on ? volume : 0;
    }

    nowMix = pinOutput (sum);
}

void PokeyChip::renderInternal (int count, const QuadInternal& into)
{
    constexpr int factor = ChipDsp::Decimator4::factor;

    for (int n = 0; n < count; ++n)
    {
        for (int k = 0; k < factor; ++k)
        {
            // La media esatta dei colpi che cadono in questo campione interno. Quello che esce si somma solo quando
            // cambia (held: da quanto è fermo), così i colpi senza giri costano poco
            auto need = ticksPerInternal;
            std::array<double, voices> voiceSum {}, oscSum {};
            double mixSum = 0.0, held = 0.0;

            const auto flush = [&]
            {
                for (int c = 0; c < voices; ++c)
                {
                    voiceSum[(size_t) c] += nowVoice[(size_t) c] * held;
                    oscSum[(size_t) c] += nowOsc[(size_t) c] * held;
                }

                mixSum += nowMix * held;
                held = 0.0;
            };

            while (need > 1.0e-9)
            {
                // All'inizio di un colpo: salta in un colpo solo quelli dove non succede niente
                if (skipping && tickLeft >= 1.0 && need >= 1.0)
                {
                    const auto quiet = std::min (quietTicks(), (int) need);

                    if (quiet > 0)
                    {
                        skip (quiet);
                        held += quiet;
                        need -= quiet;
                        continue;
                    }
                }

                const auto take = std::min (need, tickLeft);
                held += take;
                need -= take;
                tickLeft -= take;

                if (tickLeft <= 1.0e-9)
                {
                    tickLeft = 1.0;

                    if (tick())
                    {
                        flush();
                        updateNow();
                    }
                }
            }

            flush();
            const auto i = (size_t) (n * factor + k);

            for (int c = 0; c < voices; ++c)
            {
                into.voice[c][i] += (float) (voiceSum[(size_t) c] / ticksPerInternal);
                into.osc[c][i] += (float) (oscSum[(size_t) c] / ticksPerInternal);
            }

            into.mix[i] += (float) (mixSum / ticksPerInternal);
        }

        for (int c = 0; c < voices; ++c)
            into.env[c][n] = std::max (into.env[c][n], volumeOf (c));
    }
}

void PokeyChip::process (int start, int count)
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
    renderInternal (count, { { internalVoice[0].data(), internalVoice[1].data(), internalVoice[2].data(), internalVoice[3].data() },
                             { internalOsc[0].data(), internalOsc[1].data(), internalOsc[2].data(), internalOsc[3].data() },
                             internalMix.data(),
                             { internalEnv[0].data(), internalEnv[1].data(), internalEnv[2].data(), internalEnv[3].data() } });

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
