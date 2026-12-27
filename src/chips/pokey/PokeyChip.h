#pragma once

#include "../ChipDsp.h"
#include "../RetroChip.h"

#include <array>
#include <cstdint>
#include <vector>

// I clock delle macchine Atari
namespace PokeyClock
{
    constexpr double ntsc = 1789772.5;
    constexpr double pal  = 1773447.0;

    // I clock dei canali: 64 kHz (clock / 28) e 15 kHz (clock / 114)
    constexpr int divide64 = 28;
    constexpr int divide15 = 114;
}

// I registri e i loro bit
namespace Pokey
{
    // Scrittura: AUDF1, AUDC1, AUDF2, AUDC2, AUDF3, AUDC3, AUDF4, AUDC4, AUDCTL, STIMER, …, SKCTL
    constexpr uint8_t audf (int channel) { return (uint8_t) (channel * 2); }
    constexpr uint8_t audc (int channel) { return (uint8_t) (channel * 2 + 1); }
    constexpr uint8_t audctl = 8, stimer = 9, random = 10, skctl = 15;

    // AUDC: volume (0-3), solo volume (4), distorsione (5-7)
    constexpr uint8_t volumeOnly = 0x10;
    constexpr uint8_t pure = 0x20, poly4 = 0x40, notPoly5 = 0x80;

    // AUDCTL
    constexpr uint8_t clock15 = 0x01, filter2by4 = 0x02, filter1by3 = 0x04, join34 = 0x08, join12 = 0x10,
                      fast3 = 0x20, fast1 = 0x40, poly9 = 0x80;
}

// Il chip POKEY (C012294) dell'Atari, scritto da zero seguendo il comportamento documentato. Si comanda coi suoi registri
// (vedi Pokey sopra e docs/specifica-fase5.md):
//   quattro canali, ognuno un divisore a 8 bit (AUDF) che a ogni giro, se il contatore a 5 bit lo lascia passare (o la
//   distorsione lo salta), capovolge la sua uscita (tono puro) o la prende da un contatore polinomiale (4 o 17/9 bit).
//   I canali contano a 64 o 15 kHz, l'1 e il 3 anche a 1,79 MHz; 1+2 e 3+4 si uniscono in divisori a 16 bit; il filtro
//   passa-alto fa suonare l'1 (o il 2) solo dove è diverso da quello che ricordava al giro del 3 (o del 4).
// Il chip va un colpo di clock alla volta: ogni campione interno (4 volte la velocità della DAW) è la media esatta.
// Le uscite: Voice N il canale (volume / 15 quando suona), Osc N lo stesso a ±1, Env N il volume, Chip mix la somma
// delle quattro correnti dopo la saturazione del piedino (0…1, solo positiva).
class PokeyChip final : public RetroChip
{
public:
    static constexpr int voices = 4;

    PokeyChip();

    const char* name() const override { return "POKEY"; }
    int numVoices() const override { return voices; }

    void setClock (double hz);
    double getClock() const { return chipClock; }

    void prepare (double sampleRate, int maximumBlock) override;
    void reset() override;

    // Scrivere: 0-7 AUDF/AUDC, 8 AUDCTL, 9 STIMER, 15 SKCTL. Leggere: 10 è RANDOM; gli altri danno l'ultimo valore scritto
    void writeRegister (uint8_t address, uint8_t value) override;
    uint8_t readRegister (uint8_t address) const override;

    void process (int start, int count) override;
    int latencySamples() const override { return ChipDsp::Decimator4::latency; }

    // Il suono a velocità interna, sommato in into (come RetroChip::Internal, ma con 4 voci)
    struct QuadInternal
    {
        float* voice[voices];
        float* osc[voices];
        float* mix;
        float* env[voices];
    };

    void renderInternal (int count, const QuadInternal& into);

    const float* voiceOutput (int voice) const override      { return voiceOut[(size_t) voice].data(); }
    const float* oscillatorOutput (int voice) const override { return oscOut[(size_t) voice].data(); }
    const float* envelopeOutput (int voice) const override   { return envOut[(size_t) voice].data(); }
    const float* mixOutput() const override                  { return mixOut.data(); }

    // Il piedino: le quattro correnti (somma dei volumi, 0…60) → 0…1, con la saturazione (vedi la specifica)
    static float pinOutput (int volumeSum);

    // Per i test: i bit dei contatori polinomiali (avanzano di un colpo per chiamata) e quanti colpi conta un canale
    static int polyLength (int bits);
    static bool polyBit (int bits, int index);
    int periodOf (int channel) const;
    bool channelHigh (int channel) const { return audible (channel); }
    void setSkipping (bool on) { skipping = on; } // spento: un colpo alla volta (per confrontare)

private:
    double chipClock = PokeyClock::ntsc;
    double sampleRate = 48000.0;
    double ticksPerInternal = 1.0;
    double tickLeft = 1.0; // quanto resta del colpo in corso (0…1)
    bool skipping = true;

    std::array<uint8_t, 16> registers {};

    struct Channel
    {
        uint8_t counter = 0;   // conta in su da 255 - AUDF: al giro (0) il divisore ha finito
        int borrow = 0;        // i colpi che mancano al giro, dopo che il contatore è arrivato a 0 (il ritardo del chip)
        bool output = false;   // il flip-flop d'uscita
        bool latch = true;     // il flip-flop del filtro passa-alto (1 = filtro spento)
    };

    std::array<Channel, voices> channels {};

    // Come conta ogni canale, ricalcolato quando cambia AUDCTL (così il colpo di clock non rilegge i bit)
    enum class Counts : uint8_t { base, fast, fromLow };
    std::array<Counts, voices> counts {};
    std::array<int, voices> delays {};
    std::array<bool, voices> lowHalf {};
    bool use15 = false;
    int poly4Index = 0, poly5Index = 0, poly9Index = 0, poly17Index = 0;
    int divider64 = 0, divider15 = 0;

    // Quello che il chip dà adesso
    std::array<float, voices> nowVoice {}, nowOsc {};
    float nowMix = 0.0f;

    ChipDsp::Decimator4 voiceDecimator[voices], oscDecimator[voices], mixDecimator;
    ChipDsp::LatencyDelay envDelay[voices];
    std::vector<float> internalVoice[voices], internalOsc[voices], internalMix, internalEnv[voices];
    std::vector<float> voiceOut[voices], oscOut[voices], envOut[voices], mixOut;

    bool running() const { return (registers[Pokey::skctl] & 0x03) != 0; }
    bool fast (int channel) const;
    bool joinedLow (int channel) const;
    bool joinedHigh (int channel) const;
    int delayOf (int channel) const;
    bool audible (int channel) const;
    float volumeOf (int channel) const { return (float) (registers[Pokey::audc (channel)] & 0x0f) / 15.0f; }

    void configure();
    void reload (int channel);
    void restartAll();
    void advance (int channel, std::array<bool, voices>& events);
    bool tick();
    int quietTicks() const;
    void skip (int ticks);
    void updateNow();
};
