#pragma once

#include "../ChipDsp.h"
#include "../RetroChip.h"
#include "SidEnvelope.h"
#include "SidFilter.h"
#include "SidOscillator.h"

#include <vector>

// Il SID intero: tre voci (oscillatore + inviluppo), il filtro interno, il volume. Si comanda con i suoi 25
// registri, come sul C64 ($D400…$D418, qui 0x00…0x18):
//   voce 1 da 0x00, voce 2 da 0x07, voce 3 da 0x0e: frequenza (2), larghezza impulso (2), controllo, AD, SR
//   0x15-0x16 cutoff (11 bit), 0x17 risonanza (4 bit alti) e voci nel filtro (bit 0-2), 0x18 modi del filtro
//   (bit 4 basso, 5 banda, 6 alto), voce 3 spenta (bit 7), volume (4 bit bassi)
//   in lettura: 0x1b l'oscillatore 3 (8 bit alti), 0x1c l'inviluppo 3
// Sync e ring come nel chip: la voce 1 segue la 3, la 2 segue la 1, la 3 segue la 2.
// Il chip gira ciclo per ciclo; ogni 4 campioni interni (4 volte la velocità della DAW) passano dal filtro
// anti-sporco e ne resta uno. Le uscite delle voci sono prese prima del filtro del chip; Chip mix dopo.
// Tutte le uscite sono quelle del chip, senza ritocchi: anche la continua resta, come sul piedino del chip vero.
// Il condensatore che la toglie sta sulla scheda del C64, non nel chip: in IMPLANT è nel modulo Output della
// patchbay. Env è ritardato quanto le altre, così le uscite restano allineate.
// Il modello (8580 o 6581) cambia il filtro (vedi SidFilter) e la continua:
// - nel 6581 lo zero della forma d'onda non sta a metà ma più in basso (0x380 su 0xfff): ogni voce porta con sé
//   una continua che segue l'inviluppo (il "tump" del 6581 quando una nota parte);
// - nel 6581 il mixer ha una sua continua che il volume moltiplica: scrivere il volume fa un gradino nel suono.
//   È il trucco dei campioni a 4 bit dei giochi C64 (le voci parlate, le batterie campionate). Nell'8580 c'è
//   appena, per questo lì i campioni si sentono pochissimo.
// Osc N è la forma d'onda digitale (come il registro OSC3), centrata per tutti e due i modelli.
class SidChip : public RetroChip
{
public:
    static constexpr int voices = 3;

    SidChip();

    const char* name() const override { return model == SidModel::mos8580 ? "SID 8580" : "SID 6581"; }
    int numVoices() const override { return voices; }

    void setModel (SidModel newModel);
    SidModel getModel() const { return model; }
    void setClock (double hz); // SidClock::pal o SidClock::ntsc
    double getClock() const { return chipClock; }

    // Authentic ADSR: il bug del contatore e il giro da 0 a 255, come nel chip vero (acceso di serie)
    void setAuthenticAdsr (bool on);

    void prepare (double sampleRate, int maximumBlock) override;
    void reset() override;

    void writeRegister (uint8_t address, uint8_t value) override;
    uint8_t readRegister (uint8_t address) const override;

    void process (int start, int count) override;
    int latencySamples() const override { return ChipDsp::Decimator4::latency; }

    // Il suono a velocità interna, sommato in into (vedi RetroChip::Internal; lo usa SidBank)
    void renderInternal (int count, const Internal& into);

    const float* voiceOutput (int voice) const override      { return voiceOut[(size_t) voice].data(); }
    const float* oscillatorOutput (int voice) const override { return oscOut[(size_t) voice].data(); }
    const float* envelopeOutput (int voice) const override   { return envOut[(size_t) voice].data(); }
    const float* mixOutput() const override                  { return mixOut.data(); }

private:
    SidModel model = SidModel::mos8580;
    double chipClock = SidClock::pal;
    double sampleRate = 48000.0;
    double cyclesPerInternal = 0.0, due = 0.0;

    SidOscillator osc[voices];
    SidEnvelope env[voices];
    SidFilter filter;
    uint8_t registers[0x20] {};

    uint8_t filterVoices = 0;   // bit 0-2: le voci che passano dal filtro
    bool voice3Off = false;
    float volume = 0.0f;        // 0…1
    float waveZero = 2048.0f;   // dove sta lo zero della forma d'onda (dipende dal modello)
    float mixerDc = 0.0f;       // la continua del mixer, in voci a volume pieno (dipende dal modello)

    ChipDsp::Decimator4 voiceDecimator[voices], oscDecimator[voices], mixDecimator;
    ChipDsp::LatencyDelay envDelay[voices];
    std::vector<float> internalVoice[voices], internalOsc[voices], internalMix, internalEnv[voices]; // per process()

    std::vector<float> voiceOut[voices], oscOut[voices], envOut[voices], mixOut;
};
