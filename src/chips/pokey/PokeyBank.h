#pragma once

#include "PokeyChip.h"

// Più POKEY insieme, per la polifonia: come AyBank, da 1 a 8 chip, tutti con lo stesso clock, ognuno coi suoi quattro
// canali. Il player scrive i registri di ogni chip (chip (i)).
// Le uscite sono quelle delle voci del player, non dei canali: con i 16 bit una voce usa due canali e suona dal secondo;
// col filtro il canale che dà il ritmo al filtro non suona. setRouting dice da quale canale esce ogni voce (-1: nessuno);
// gli altri canali finiscono solo in Chip mix (dove i loro volumi a zero non pesano).
// Voice N e Osc N sono la somma delle voci N di tutti i chip, Env N il più alto, Chip mix la somma dei piedini (per
// mixGain). Il filtro anti-sporco si fa una volta sola sulla somma.
class PokeyBank final : public RetroChip
{
public:
    static constexpr int maxChips = 8;
    static constexpr int voices = PokeyChip::voices;

    PokeyBank();

    void setChipCount (int count) { chipCount = count < 1 ? 1 : (count > maxChips ? maxChips : count); }
    int getChipCount() const { return chipCount; }
    PokeyChip& chip (int index) { return chips[(size_t) index]; }
    const PokeyChip& chip (int index) const { return chips[(size_t) index]; }

    void setClock (double hz);
    double getClock() const { return chips[0].getClock(); }
    void setMixGain (float gain) { mixGain = gain; }

    // Da quale canale esce ogni voce (0…3, -1 nessuno)
    void setRouting (const std::array<int, voices>& channelOfVoice) { routing = channelOfVoice; }

    const char* name() const override { return "POKEY"; }
    int numVoices() const override { return voices; }

    void prepare (double sampleRate, int maximumBlock) override;
    void reset() override;

    void writeRegister (uint8_t address, uint8_t value) override;
    uint8_t readRegister (uint8_t address) const override { return chips[0].readRegister (address); }

    void process (int start, int count) override;
    int latencySamples() const override { return ChipDsp::Decimator4::latency; }

    const float* voiceOutput (int voice) const override      { return voiceOut[(size_t) voice].data(); }
    const float* oscillatorOutput (int voice) const override { return oscOut[(size_t) voice].data(); }
    const float* envelopeOutput (int voice) const override   { return envOut[(size_t) voice].data(); }
    const float* mixOutput() const override                  { return mixOut.data(); }

private:
    std::array<PokeyChip, maxChips> chips;
    int chipCount = 1;
    float mixGain = 1.0f;
    std::array<int, voices> routing { 0, 1, 2, 3 };

    ChipDsp::Decimator4 voiceDecimator[voices], oscDecimator[voices], mixDecimator;
    ChipDsp::LatencyDelay envDelay[voices];
    std::vector<float> internalVoice[voices], internalOsc[voices], internalMix, internalEnv[voices];
    std::vector<float> scratch, scratchEnv; // dove finiscono i canali che non sono una voce
    std::vector<float> voiceOut[voices], oscOut[voices], envOut[voices], mixOut;
};
