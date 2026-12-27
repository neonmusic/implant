#pragma once

#include "../ChipDsp.h"
#include "../RetroChip.h"

#include <array>
#include <cstdint>
#include <vector>

// I due modelli: l'AY-3-8910 (ZX Spectrum 128, Amstrad CPC, MSX) e il suo gemello YM2149 (Atari ST)
enum class AyModel : uint8_t { ay8910, ym2149 };

// I clock delle macchine che lo usavano
namespace AyClock
{
    constexpr double spectrum = 1773400.0;
    constexpr double cpc      = 1000000.0;
    constexpr double msx      = 1789772.5;
    constexpr double atariSt  = 2000000.0;

    // Il periodo (12 bit) per una frequenza: frequenza = clock / (16 × periodo)
    inline uint16_t toneFor (double hz, double clock) noexcept
    {
        const auto period = clock / (16.0 * hz) + 0.5;
        return (uint16_t) (period < 1.0 ? 1.0 : (period > 4095.0 ? 4095.0 : period));
    }

    // Il periodo dell'inviluppo (16 bit) perché un giro intero duri 1 / hz: hz = clock / (256 × periodo)
    inline uint16_t envelopeFor (double hz, double clock) noexcept
    {
        const auto period = clock / (256.0 * hz) + 0.5;
        return (uint16_t) (period < 1.0 ? 1.0 : (period > 65535.0 ? 65535.0 : period));
    }
}

// Il chip AY-3-8910 / YM2149, scritto da zero seguendo il comportamento documentato. Si comanda con i suoi 14 registri:
//   0-1, 2-3, 4-5: periodo della quadra dei canali A, B, C (12 bit: 8 bassi + 4 alti)
//   6: periodo del rumore (5 bit)
//   7: il mixer: bit 0-2 quadra spenta su A, B, C; bit 3-5 rumore spento (1 = spento)
//   8, 9, 10: volume di A, B, C (4 bit), bit 4 = usa l'inviluppo
//   11-12: periodo dell'inviluppo (16 bit); 13: la forma (CONT, ATT, ALT, HOLD); scriverla lo fa ripartire
// Il chip conta a un ottavo del suo clock: la quadra cambia ogni "periodo" passi, il rumore avanza ogni due volte il suo
// periodo, l'inviluppo fa un gradino ogni due volte il suo periodo (AY, 16 gradini) o ogni periodo (YM, 32 gradini).
// Ogni campione interno (4 volte la velocità della DAW) è la media esatta di quello che il chip fa in quel tempo.
// Le uscite: Voice N il canale come esce dal piedino (solo positivo: la continua resta), Osc N la quadra digitale
// (-1 / +1), Env N il volume del canale (0…1, fisso o dall'inviluppo), Chip mix i tre canali / 3.
class AyChip final : public RetroChip
{
public:
    static constexpr int voices = 3;

    AyChip();

    const char* name() const override { return model == AyModel::ym2149 ? "YM2149" : "AY-3-8910"; }
    int numVoices() const override { return voices; }

    void setModel (AyModel);
    AyModel getModel() const { return model; }
    void setClock (double hz);
    double getClock() const { return chipClock; }

    void prepare (double sampleRate, int maximumBlock) override;
    void reset() override;

    void writeRegister (uint8_t address, uint8_t value) override;
    uint8_t readRegister (uint8_t address) const override { return address < 16 ? registers[address] : 0; }

    void process (int start, int count) override;
    int latencySamples() const override { return ChipDsp::Decimator4::latency; }

    // Il suono a velocità interna, sommato in into (vedi RetroChip::Internal)
    void renderInternal (int count, const Internal& into);

    const float* voiceOutput (int voice) const override      { return voiceOut[(size_t) voice].data(); }
    const float* oscillatorOutput (int voice) const override { return oscOut[(size_t) voice].data(); }
    const float* envelopeOutput (int voice) const override   { return envOut[(size_t) voice].data(); }
    const float* mixOutput() const override                  { return mixOut.data(); }

    // Per i test: il gradino dell'inviluppo (0…15 AY, 0…31 YM) e il livello del canale (0…1)
    int envelopeStep() const { return envelopeLevel(); }
    float channelLevel (int channel) const { return levelOf (channel); }

    // I volumi del chip vero, logaritmici: AY 16 livelli (misurati), YM 32 (1,5 dB l'uno)
    static float ayVolume (int level);
    static float ymVolume (int level);

private:
    AyModel model = AyModel::ay8910;
    double chipClock = AyClock::spectrum;
    double sampleRate = 48000.0;
    double ticksPerInternal = 1.0;
    double tickLeft = 1.0; // quanto resta del passo in corso (0…1)

    std::array<uint8_t, 16> registers {};

    // Le quadre, il rumore, l'inviluppo
    std::array<uint16_t, voices> toneCounter {};
    std::array<bool, voices> toneHigh {};
    uint16_t noiseCounter = 0;
    uint32_t noiseRegister = 1;
    uint32_t envelopeCounter = 0;
    int envelopeStepIndex = 0;
    bool envelopeUp = false, envelopeHolding = false;
    int envelopeHoldLevel = 0;

    // Quello che il chip dà adesso (dopo l'ultimo passo)
    std::array<float, voices> nowVoice {}, nowOsc {};
    float nowMix = 0.0f;

    ChipDsp::Decimator4 voiceDecimator[voices], oscDecimator[voices], mixDecimator;
    ChipDsp::LatencyDelay envDelay[voices];
    std::vector<float> internalVoice[voices], internalOsc[voices], internalMix, internalEnv[voices];
    std::vector<float> voiceOut[voices], oscOut[voices], envOut[voices], mixOut;

    int steps() const { return model == AyModel::ym2149 ? 32 : 16; }
    uint16_t tonePeriod (int channel) const;
    int envelopeLevel() const;
    float levelOf (int channel) const;
    void restartEnvelope();
    void tick();
    void updateNow();
};
