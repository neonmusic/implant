#pragma once

#include "PaulaChip.h"

// Più Paula insieme, per la polifonia (Fase 4): come AyBank, da 1 a 8 chip, tutti della stessa macchina (A500 o A1200,
// PAL o NTSC, LED), ognuno coi suoi 4 canali. Leggono tutti la stessa chip RAM (quella del banco): i campioni si
// caricano una volta sola.
// Le uscite sono quelle di un chip solo, sommate: Voice N e Osc N la somma dei canali N, Env N il più alto, sinistra e
// destra la somma (per mixGain), Chip mix la loro media. Il filtro anti-sporco si fa una volta sola sulla somma.
// Intorno al chip: la larghezza dello stereo (1 = come l'Amiga, canali tutti a sinistra o tutti a destra; 0 = mono),
// per chi ascolta in cuffia.
class PaulaBank final : public RetroChip
{
public:
    static constexpr int maxChips = 8;
    static constexpr int voices = PaulaChip::voices;

    PaulaBank();

    void setChipCount (int count) { chipCount = count < 1 ? 1 : (count > maxChips ? maxChips : count); }
    int getChipCount() const { return chipCount; }
    PaulaChip& chip (int index) { return chips[(size_t) index]; }
    const PaulaChip& chip (int index) const { return chips[(size_t) index]; }

    void setModel (PaulaModel);
    PaulaModel getModel() const { return chips[0].getModel(); }
    void setClock (double hz);
    double getClock() const { return chips[0].getClock(); }
    void setLedFilter (bool on);
    bool getLedFilter() const { return chips[0].getLedFilter(); }

    // La chip RAM di tutti (fuori dall'audio, o nel thread audio fra un process() e l'altro)
    void loadMemory (uint32_t address, const int8_t* data, size_t count);

    void setMixGain (float gain) { mixGain = gain; }
    void setWidth (float newWidth) { width = newWidth < 0.0f ? 0.0f : (newWidth > 1.0f ? 1.0f : newWidth); }

    const char* name() const override { return chips[0].name(); }
    int numVoices() const override { return voices; }

    void prepare (double sampleRate, int maximumBlock) override;
    void reset() override;

    // Lo stesso registro a tutti i chip (byte); writeWord a tutti, chip (i).writeWord a uno
    void writeRegister (uint8_t address, uint8_t value) override;
    uint8_t readRegister (uint8_t address) const override { return chips[0].readRegister (address); }

    void process (int start, int count) override;
    int latencySamples() const override { return ChipDsp::Decimator4::latency; }

    const float* voiceOutput (int voice) const override      { return voiceOut[(size_t) voice].data(); }
    const float* oscillatorOutput (int voice) const override { return oscOut[(size_t) voice].data(); }
    const float* envelopeOutput (int voice) const override   { return envOut[(size_t) voice].data(); }
    const float* mixOutput() const override                  { return mixOut.data(); }
    const float* mixLeftOutput() const override              { return leftOut.data(); }
    const float* mixRightOutput() const override             { return rightOut.data(); }

private:
    std::vector<int8_t> memory;
    std::array<PaulaChip, maxChips> chips;
    int chipCount = 1;
    float mixGain = 1.0f, width = 1.0f;

    ChipDsp::Decimator4 voiceDecimator[voices], oscDecimator[voices], leftDecimator, rightDecimator;
    ChipDsp::LatencyDelay envDelay[voices];
    std::vector<float> internalVoice[voices], internalOsc[voices], internalLeft, internalRight, internalEnv[voices];
    std::vector<float> voiceOut[voices], oscOut[voices], envOut[voices], leftOut, rightOut, mixOut;
};
