// Test del banco di SID (Fase 2): con un chip solo è identico al SID da solo; con più chip le uscite sono la somma
// dei chip (Env il più alto); quanto costano 1, 4 e 8 chip.

#include "../src/chips/sid/SidBank.h"
#include "TestCheck.h"

#include <chrono>
#include <cstring>

namespace
{
    static constexpr double rate = 48000.0;
    static constexpr int block = 512;

    bool sameBits (float a, float b) { return std::memcmp (&a, &b, sizeof (float)) == 0; }

    void play (RetroChip& chip, int voice, uint8_t wave, double hz, double clock, uint8_t control = 0)
    {
        const auto base = (uint8_t) (voice * 7);
        const auto freq = SidClock::registerFor (hz, clock);
        chip.writeRegister (base + 0, (uint8_t) (freq & 0xff));
        chip.writeRegister (base + 1, (uint8_t) (freq >> 8));
        chip.writeRegister (base + 2, 0x00);
        chip.writeRegister (base + 3, 0x08);
        chip.writeRegister (base + 5, 0x09);
        chip.writeRegister (base + 6, 0xa9);
        chip.writeRegister (base + 4, (uint8_t) (wave | SidOscillator::gate | control));
    }

    void setup (RetroChip& chip)
    {
        chip.writeRegister (0x18, 0x1f);
        chip.writeRegister (0x17, 0x83);
        chip.writeRegister (0x16, 0x60);
    }
}

void runBankTests()
{
    std::cout << "\nBanco di SID (polifonia)\n";

    {
        // Un chip solo: il banco suona identico al SID da solo, bit per bit
        SidChip single;
        SidBank bank;
        single.setModel (SidModel::mos6581);
        bank.setModel (SidModel::mos6581);
        single.prepare (rate, block);
        bank.prepare (rate, block);

        for (RetroChip* c : { (RetroChip*) &single, (RetroChip*) &bank })
        {
            setup (*c);
            play (*c, 0, SidOscillator::sawtooth, 110.0, SidClock::pal);
            play (*c, 1, SidOscillator::pulse, 220.0, SidClock::pal, SidOscillator::sync);
            play (*c, 2, SidOscillator::triangle, 331.0, SidClock::pal, SidOscillator::ring);
        }

        bool same = true;

        for (int b = 0; b < 100; ++b)
        {
            single.process (0, block);
            bank.process (0, block);

            for (int s = 0; s < block; ++s)
            {
                same = same && sameBits (single.mixOutput()[s], bank.mixOutput()[s]);

                for (int v = 0; v < 3; ++v)
                    same = same && sameBits (single.voiceOutput (v)[s], bank.voiceOutput (v)[s])
                                && sameBits (single.oscillatorOutput (v)[s], bank.oscillatorOutput (v)[s])
                                && sameBits (single.envelopeOutput (v)[s], bank.envelopeOutput (v)[s]);
            }
        }

        check (same, "banco con un chip: identico al SID da solo (tutte le uscite, bit per bit)");
    }

    {
        // Tre chip, tre note: Chip mix e Voice 1 sono la somma dei tre chip suonati da soli; Env 1 il più alto
        SidBank bank;
        SidChip alone[3];
        const double notes[] { 110.0, 138.6, 164.8 };
        bank.prepare (rate, block);
        bank.setChipCount (3);
        setup (bank);

        for (int c = 0; c < 3; ++c)
        {
            alone[c].prepare (rate, block);
            setup (alone[c]);
            play (alone[c], 0, SidOscillator::sawtooth, notes[c], SidClock::pal);
            play (bank.chip (c), 0, SidOscillator::sawtooth, notes[c], SidClock::pal);
        }

        double worstMix = 0.0, worstVoice = 0.0, worstEnv = 0.0;

        for (int b = 0; b < 60; ++b)
        {
            bank.process (0, block);

            for (auto& a : alone)
                a.process (0, block);

            for (int s = 0; s < block; ++s)
            {
                const auto mix = alone[0].mixOutput()[s] + alone[1].mixOutput()[s] + alone[2].mixOutput()[s];
                const auto voice = alone[0].voiceOutput (0)[s] + alone[1].voiceOutput (0)[s] + alone[2].voiceOutput (0)[s];
                const auto env = std::max ({ alone[0].envelopeOutput (0)[s], alone[1].envelopeOutput (0)[s], alone[2].envelopeOutput (0)[s] });
                worstMix = std::max (worstMix, (double) std::abs (bank.mixOutput()[s] - mix));
                worstVoice = std::max (worstVoice, (double) std::abs (bank.voiceOutput (0)[s] - voice));
                worstEnv = std::max (worstEnv, (double) std::abs (bank.envelopeOutput (0)[s] - env));
            }
        }

        check (worstMix < 1e-4 && worstVoice < 1e-4 && worstEnv < 1e-6, juce::String::fromUTF8 ("tre chip: mix e Voice 1 sono la somma dei chip, Env 1 il più alto (scarto ")
               + juce::String (std::max (worstMix, worstVoice), 6) + ")");
    }

    {
        // Quanto costa: 1, 4 e 8 chip con tre voci accese e il filtro, 10 secondi a 48 kHz
        juce::String costs;
        double eight = 0.0;

        for (const auto count : { 1, 4, 8 })
        {
            SidBank bank;
            bank.prepare (rate, block);
            bank.setChipCount (count);
            setup (bank);

            for (int c = 0; c < count; ++c)
            {
                play (bank.chip (c), 0, SidOscillator::sawtooth, 110.0 * (c + 1), SidClock::pal);
                play (bank.chip (c), 1, SidOscillator::pulse, 220.0, SidClock::pal);
                play (bank.chip (c), 2, SidOscillator::noise, 3000.0, SidClock::pal);
            }

            const auto start = std::chrono::steady_clock::now();

            for (int done = 0; done < (int) (rate * 10.0); done += block)
                bank.process (0, block);

            const auto ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
            costs << (count > 1 ? ", " : "") << count << " chip " << juce::String (ms / 100.0, 1) << "%";
            eight = ms;
        }

        std::cout << "  costo per 10 secondi (in % di un core): " << costs << "\n";
        check (eight < 3000.0, "8 chip costano meno del 30% di un core");
    }
}
