#pragma once

#include <cstdint>

// L'oscillatore di una voce del SID (Commodore 64), scritto da zero seguendo il comportamento documentato del chip.
// - Un accumulatore di fase a 24 bit: a ogni ciclo del clock del chip (circa 1 MHz) gli si somma la frequenza (16 bit).
//   Frequenza in Hz = registro * clock / 2^24.
// - Quattro forme d'onda a 12 bit, prese dall'accumulatore: dente di sega, triangolo, impulso, rumore.
//   Più forme insieme: le uscite si combinano in AND (il chip vero fa qualcosa di più sporco; per ora va bene così).
// - Sync: quando il bit più alto dell'oscillatore sorgente sale, il nostro accumulatore riparte da zero.
// - Ring: il triangolo si capovolge seguendo il bit più alto della sorgente (modulazione ad anello).
// - Test: tiene fermo l'accumulatore a zero e rimette a posto il rumore.
// Nessuna allocazione: si può usare nel thread audio.
class SidOscillator
{
public:
    // I bit del registro di controllo (il gate va all'inviluppo, non qui)
    enum Control : uint8_t
    {
        gate     = 0x01,
        sync     = 0x02,
        ring     = 0x04,
        test     = 0x08,
        triangle = 0x10,
        sawtooth = 0x20,
        pulse    = 0x40,
        noise    = 0x80
    };

    static constexpr uint32_t accumulatorMask = 0xffffff;
    static constexpr uint32_t msbBit          = 0x800000;
    static constexpr uint32_t noiseClockBit   = 0x080000; // il rumore avanza quando questo bit sale
    static constexpr uint32_t noiseStart      = 0x7ffff8; // il registro del rumore dopo un reset

    // La sorgente di sync e ring: nel chip, la voce 1 segue la 3, la 2 segue la 1, la 3 segue la 2
    void setSyncSource (const SidOscillator* source) noexcept { syncSource = source; }

    void setFrequency (uint16_t value) noexcept  { frequency = value; }
    void setPulseWidth (uint16_t value) noexcept { pulseWidth = value & 0xfff; }

    void setControl (uint8_t value) noexcept
    {
        const auto wasTest = (control & test) != 0;
        control = value;

        if (control & test)
        {
            accumulator = 0;
            noiseRegister = noiseStart;
        }
        else if (wasTest)
        {
            noiseRegister = noiseStart;
        }
    }

    void reset() noexcept
    {
        accumulator = 0;
        noiseRegister = noiseStart;
        frequency = 0;
        pulseWidth = 0;
        control = 0;
        msbRose = false;
    }

    // Un ciclo del chip. Dopo aver fatto avanzare tutte le voci, chiamare applySync() su ognuna.
    void clock() noexcept
    {
        if (control & test)
        {
            msbRose = false;
            return;
        }

        const auto before = accumulator;
        accumulator = (accumulator + frequency) & accumulatorMask;
        msbRose = (before & msbBit) == 0 && (accumulator & msbBit) != 0;

        if ((before & noiseClockBit) == 0 && (accumulator & noiseClockBit) != 0)
            clockNoise();
    }

    // Tanti cicli in un colpo solo (più veloce). Vale finché frequenza * cicli < 2^23, cioè per qualunque frequenza
    // fino a 128 cicli: un'onda al massimo sale una volta. Con il sync il risultato è uguale a quello ciclo per ciclo.
    void clock (uint32_t cycles) noexcept
    {
        if (control & test)
        {
            msbRose = false;
            return;
        }

        const auto before = accumulator;
        const auto unwrapped = before + frequency * cycles; // senza giro: al massimo 2^24 + 2^23
        accumulator = unwrapped & accumulatorMask;
        msbRose = risesBetween (before, unwrapped, msbBit) > 0;

        for (auto n = risesBetween (before, unwrapped, noiseClockBit); n > 0; --n)
            clockNoise();
    }

    // Il sync: se la sorgente è salita, ripartiamo da zero, contando i cicli già passati da quel momento
    void applySync() noexcept
    {
        if ((control & sync) == 0 || syncSource == nullptr || ! syncSource->msbRose || syncSource->frequency == 0)
            return;

        const auto cyclesSince = ((syncSource->accumulator - msbBit) & accumulatorMask) / syncSource->frequency;
        accumulator = (frequency * cyclesSince) & accumulatorMask;
    }

    // L'uscita a 12 bit (0…4095); 0 se nessuna forma d'onda è accesa
    uint16_t output() const noexcept
    {
        const auto waves = control & (triangle | sawtooth | pulse | noise);

        if (waves == 0)
            return 0;

        uint32_t out = 0xfff;

        if (waves & triangle) out &= triangleOutput();
        if (waves & sawtooth) out &= accumulator >> 12;
        if (waves & pulse)    out &= pulseOutput();
        if (waves & noise)    out &= noiseOutput();

        return (uint16_t) out;
    }

    uint32_t getAccumulator() const noexcept   { return accumulator; }
    uint32_t getNoiseRegister() const noexcept { return noiseRegister; }
    bool msbRoseLastClock() const noexcept     { return msbRose; }
    uint16_t getFrequency() const noexcept     { return frequency; }

private:
    const SidOscillator* syncSource = nullptr;
    uint32_t accumulator = 0;
    uint32_t noiseRegister = noiseStart;
    uint16_t frequency = 0;
    uint16_t pulseWidth = 0;
    uint8_t control = 0;
    bool msbRose = false;

    // Quante volte il bit sale tra before (escluso) e after (incluso); after può aver superato 2^24
    static uint32_t risesBetween (uint32_t before, uint32_t after, uint32_t bit) noexcept
    {
        // Il bit sale ai valori bit, bit + 2·bit, bit + 4·bit…: contiamo quanti ne cadono nell'intervallo
        const auto period = bit << 1;
        const auto count = [bit, period] (uint32_t value) { return value < bit ? 0u : (value - bit) / period + 1; };
        return count (after) - count (before);
    }

    // Registro a scorrimento a 23 bit: il nuovo bit è bit 22 XOR bit 17
    void clockNoise() noexcept
    {
        const auto feedback = ((noiseRegister >> 22) ^ (noiseRegister >> 17)) & 1;
        noiseRegister = ((noiseRegister << 1) | feedback) & 0x7fffff;
    }

    uint32_t triangleOutput() const noexcept
    {
        auto msb = accumulator & msbBit;

        if ((control & ring) && syncSource != nullptr)
            msb ^= syncSource->accumulator & msbBit;

        // Nella seconda metà i bit si capovolgono: sale e poi scende, 12 bit con l'ultimo a zero
        return ((msb ? ~accumulator : accumulator) >> 11) & 0xffe;
    }

    uint32_t pulseOutput() const noexcept
    {
        return ((control & test) || (accumulator >> 12) >= pulseWidth) ? 0xfff : 0;
    }

    // Otto bit del registro (20, 18, 14, 11, 9, 5, 2, 0) diventano gli otto bit alti dell'uscita
    uint32_t noiseOutput() const noexcept
    {
        const auto r = noiseRegister;
        return ((r >> 9) & 0x800) | ((r >> 8) & 0x400) | ((r >> 5) & 0x200) | ((r >> 3) & 0x100)
             | ((r >> 2) & 0x080) | ((r << 1) & 0x040) | ((r << 3) & 0x020) | ((r << 4) & 0x010);
    }
};

// I clock del chip: il C64 europeo (PAL) e quello americano (NTSC)
namespace SidClock
{
    constexpr double pal  = 985248.0;
    constexpr double ntsc = 1022727.0;

    // Il valore del registro per una frequenza in Hz
    inline uint16_t registerFor (double hz, double clock) noexcept
    {
        const auto value = hz * 16777216.0 / clock + 0.5;
        return (uint16_t) (value < 0.0 ? 0.0 : (value > 65535.0 ? 65535.0 : value));
    }
}
