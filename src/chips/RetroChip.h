#pragma once

#include <cstdint>

// Quello che ogni chip di IMPLANT sa fare (SID, AY-3-8910, Paula; POKEY dopo), così la patchbay e il plugin
// lavorano con tutti allo stesso modo.
// - Il chip si comanda come quello vero: scrivendo i suoi registri.
// - Ogni voce ha le sue uscite: il suono (Voice), l'oscillatore puro (Osc), l'inviluppo come modulazione (Env).
//   Più il suono completo del chip (Chip mix), con tutto quello che il chip fa all'uscita (per il SID, il filtro).
//   Le uscite sono quelle del piedino del chip, continua compresa: la toglie il modulo Output, come la scheda.
// - Tutte le uscite sono allineate fra loro e in ritardo di latencySamples() rispetto ai registri scritti
//   (il plugin lo dice alla DAW, che lo compensa).
// - prepare() è l'unico punto che può prendere memoria; reset(), writeRegister() e process() no.
class RetroChip
{
public:
    virtual ~RetroChip() = default;

    virtual const char* name() const = 0;
    virtual int numVoices() const = 0;

    virtual void prepare (double sampleRate, int maximumBlock) = 0;
    virtual void reset() = 0;

    virtual void writeRegister (uint8_t address, uint8_t value) = 0;
    virtual uint8_t readRegister (uint8_t address) const = 0;

    // Calcola count campioni e li scrive nelle uscite a partire da start (così un blocco si divide sugli eventi MIDI)
    virtual void process (int start, int count) = 0;
    virtual int latencySamples() const = 0;

    virtual const float* voiceOutput (int voice) const = 0;      // -1…1
    virtual const float* oscillatorOutput (int voice) const = 0; // -1…1
    virtual const float* envelopeOutput (int voice) const = 0;   // 0…1
    virtual const float* mixOutput() const = 0;                  // -1…1 circa, più la continua del chip

    // Lo stereo del chip (Paula: canali 0 e 3 a sinistra, 1 e 2 a destra). I chip mono danno Chip mix a tutte e due
    virtual const float* mixLeftOutput() const  { return mixOutput(); }
    virtual const float* mixRightOutput() const { return mixOutput(); }

    // Dove un chip somma il suo suono a velocità interna (4 campioni per ogni campione della DAW), senza il filtro
    // anti-sporco: così più chip si sommano e il filtro anti-sporco si fa una volta sola (i banchi di chip).
    // voice, osc, mix: count × 4 valori, il chip ci aggiunge i suoi; env: count valori, il chip ci mette il più alto
    // fra il suo inviluppo (0…1, alla fine di ogni campione) e quello che c'è già. Tre voci (SID e AY).
    static constexpr int internalVoices = 3;

    struct Internal
    {
        float* voice[internalVoices];
        float* osc[internalVoices];
        float* mix;
        float* env[internalVoices];
    };
};
