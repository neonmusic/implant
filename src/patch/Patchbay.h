#pragma once

#include "Modules.h"

#include <atomic>
#include <vector>

// La patchbay della Fase 1: i moduli, i cavi, i collegamenti di base.
// - Semi-modulare come il Neutron: suona già senza cavi. Ogni ingresso può avere un collegamento di base
//   (normale); un cavo infilato lo sostituisce, toglierlo lo rimette.
// - I collegamenti di base lasciano il chip com'è: Mix L e Mix R vanno dritti in Output (lo stereo di Paula; per SID
//   e AY sono tutti e due Chip mix). Intorno, già collegati fra loro
//   e pronti da ascoltare con un cavo: Chip mix → Filter → VCA; Keys → Envelope e Oscillator; Envelope → cutoff
//   del Filter (con Mod amount a zero, finché non lo giri).
// - Ogni presa tiene un cavo solo, ingressi e uscite (come i jack veri). Per dividere un'uscita c'è il Mult.
// - I giri chiusi si possono fare: la patchbay trova dove si chiude il giro e lì il segnale arriva con un
//   pezzetto di ritardo (16 campioni, 0,33 ms a 48 kHz). feedbackConnections() dice quali.
// I cavi si cambiano dal thread della finestra; il thread audio prende il nuovo schema al blocco dopo, senza
// aspettare e senza prendere memoria (tre schemi pronti a turno).
class Patchbay
{
public:
    enum ModuleId { chip, keys, oscillator, filter, envelope, vca, lfo, mult, output, moduleCount };

    struct Jack
    {
        int module = -1, port = -1;
        bool operator== (const Jack& other) const { return module == other.module && port == other.port; }
        bool isValid() const { return module >= 0; }
    };

    // from: un'uscita; to: un ingresso
    struct Cable
    {
        Jack from, to;
        bool normal = false; // un collegamento di base (non un cavo)
    };

    Patchbay();
    Patchbay (const Patchbay&) = delete;
    Patchbay& operator= (const Patchbay&) = delete;

    Patch::Module& module (int id) { return *modules[(size_t) id]; }
    const Patch::Module& module (int id) const { return *modules[(size_t) id]; }

    void prepare (double sampleRate, int maximumBlock);
    void reset();

    // Il chip nel cassettino (le sue uscite vanno al modulo Chip)
    void setChip (const RetroChip* source) { chipModule.setSource (source); }

    // Dove il plugin scrive la tastiera di ogni blocco, già ritardata quanto il chip
    float* keysGate()     { return keyGate.data(); }
    float* keysPitch()    { return keyPitch.data(); }
    float* keysVelocity() { return keyVelocity.data(); }

    // Dal thread della finestra
    bool connect (Jack from, Jack to);      // toglie i cavi che erano in quelle due prese
    void disconnectInput (Jack to);
    void disconnectOutput (Jack from);
    void clearCables();
    const std::vector<Cable>& cables() const { return cableList; }
    std::vector<Cable> feedbackConnections() const { return feedback; }

    // Il collegamento di base di un ingresso (non valido se non ce l'ha). Output Left e Right: lo stereo del chip
    // (Mix L, Mix R); con un cavo in Left, Right prende quello che arriva a Left
    static Jack normalFor (Jack input);

    // Dal thread audio: tutta la patchbay per numSamples, il suono in left e right
    void process (int numSamples, float* left, float* right) noexcept;

    // Dal thread audio, dopo process(): l'ultimo campione di un'uscita (per i LED della finestra)
    float lastOutput (int module, int port) const noexcept { return out[module][port][lastCount - 1]; }

private:
    using Buffer = std::array<float, Patch::subBlock>;

    struct Plan
    {
        int order[moduleCount] {};
        const float* in[moduleCount][Patch::maxPorts] {};
    };

    Patch::ChipModule chipModule;
    Patch::KeysModule keysModule;
    Patch::OscillatorModule oscillatorModule;
    Patch::FilterModule filterModule;
    Patch::EnvelopeModule envelopeModule;
    Patch::VcaModule vcaModule;
    Patch::LfoModule lfoModule;
    Patch::MultModule multModule;
    Patch::OutputModule outputModule;
    std::array<Patch::Module*, moduleCount> modules {};

    std::array<Buffer, moduleCount * Patch::maxPorts> outputBuffers {};
    Buffer zeros {};
    float* out[moduleCount][Patch::maxPorts] {};

    std::vector<float> keyGate, keyPitch, keyVelocity;

    // Solo il thread della finestra
    std::vector<Cable> cableList, feedback;

    int lastCount = 1;
    Plan plans[3];
    std::atomic<int> active { 0 }, pending { -1 };

    bool isValidOutput (Jack j) const;
    bool isValidInput (Jack j) const;
    Jack sourceFor (Jack input) const; // cavo, altrimenti collegamento di base, altrimenti niente
    void rebuild();
};
