#pragma once

#include "SidChip.h"

// Più SID insieme, per la polifonia (Fase 2): da 1 a 8 chip, tutti dello stesso modello e con lo stesso clock, ognuno
// con le sue tre voci e il suo filtro interno. Il plugin scrive i registri di ogni chip (chip (i)); i registri
// scritti al banco valgono per tutti.
// Le uscite sono quelle di un chip solo, sommate: Voice N e Osc N la somma delle voci N di tutti i chip, Env N il più
// alto, Chip mix la somma dei mix (per mixGain). Il filtro anti-sporco si fa una volta sola sulla somma, così il costo
// di quel filtro non cresce coi chip: crescono solo i chip, ciclo per ciclo.
class SidBank final : public RetroChip
{
public:
    static constexpr int maxChips = 8;
    static constexpr int voices = SidChip::voices;

    SidBank();

    void setChipCount (int count) { chipCount = clampCount (count); }
    int getChipCount() const { return chipCount; }
    SidChip& chip (int index) { return chips[(size_t) index]; }
    const SidChip& chip (int index) const { return chips[(size_t) index]; }

    void setModel (SidModel);
    SidModel getModel() const { return chips[0].getModel(); }
    void setClock (double hz);
    double getClock() const { return chips[0].getClock(); }
    void setAuthenticAdsr (bool on);

    // Quanto pesa la somma dei mix (più chip insieme suonano più forte)
    void setMixGain (float gain) { mixGain = gain; }

    const char* name() const override { return chips[0].name(); }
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
    static int clampCount (int count) { return count < 1 ? 1 : (count > maxChips ? maxChips : count); }

    std::array<SidChip, maxChips> chips;
    int chipCount = 1;
    float mixGain = 1.0f;

    ChipDsp::Decimator4 voiceDecimator[voices], oscDecimator[voices], mixDecimator;
    ChipDsp::LatencyDelay envDelay[voices];
    std::vector<float> internalVoice[voices], internalOsc[voices], internalMix, internalEnv[voices];
    std::vector<float> voiceOut[voices], oscOut[voices], envOut[voices], mixOut;
};
