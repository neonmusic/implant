#pragma once

#include "../chips/paula/PaulaBank.h"
#include "PaulaSamples.h"
#include "PlayerEnvelope.h"
#include "TrickParams.h"

#include <juce_audio_processors/juce_audio_processors.h>

// Il "player" di Paula: fa quello che facevano i tracker dell'Amiga (ProTracker). Paula non sa cosa sia una nota:
// per ogni nota il player sceglie il periodo, fa partire il campione dall'inizio (DMA spento e riacceso) e scrive
// subito dopo dove sta il loop (vale al giro dopo); un colpo senza loop finisce sulla parola di silenzio.
// Il volume lo cambia a ogni fotogramma (50 Hz PAL, 60 Hz NTSC, come l'Amiga) seguendo un inviluppo software, a gradini.
// Ogni canale suona una forma di fabbrica (32 campioni; le note alte passano a 16 o 8 perché col DMA un campione non può
// durare meno di 113 colpi di clock) o il suo campione caricato (il Do centrale alla sua altezza).
// Il processore decide dove va ogni nota (MONO, LAYER, VOICE, come per gli altri chip) e lo passa con update().
class PaulaPlayer
{
public:
    static constexpr int maxChips = PaulaBank::maxChips;
    static constexpr int voices = PaulaBank::voices;

    using Plans = NotePlans<voices, maxChips>;

    explicit PaulaPlayer (juce::AudioProcessorValueTreeState&);

    PaulaBank& bank() { return chips; }
    const PaulaBank& bank() const { return chips; }

    void prepare (double sampleRate, int maximumBlock);
    void reset();

    // A ogni pezzo di blocco: le note, i chip in uso, il pitch bend (semitoni) → i registri (solo quelli che cambiano)
    void update (const Plans&, int activeChips, float bend);

    // Un fotogramma: gli inviluppi software fanno un passo
    void frame();
    int frameLength() const; // in campioni

    // In VOICE si usano solo i canali accesi che seguono la tastiera
    bool usable (int voice) const;

    // Il campione del canale nella chip RAM (dal thread audio, fra un blocco e l'altro: è una copia). Vuoto: niente
    void setSample (int slot, const int8_t* data, uint32_t bytes, uint32_t loopStart, uint32_t loopBytes);
    uint32_t sampleBytes (int slot) const { return samples[(size_t) slot].bytes; }

    // Per i test: il livello dell'inviluppo software (0…1) e il periodo scritto
    float level (int chip, int voice) const { return envelopes[(size_t) chip][(size_t) voice].level; }
    int period (int chip, int voice) const { return written[(size_t) chip][(size_t) voice].period; }

private:
    struct VoiceParams
    {
        std::atomic<float>* on; std::atomic<float>* wave; std::atomic<float>* transpose; std::atomic<float>* fine;
        std::atomic<float>* volume; std::atomic<float>* attack; std::atomic<float>* decay; std::atomic<float>* sustain;
        std::atomic<float>* release; std::atomic<float>* keys;
    };

    // Quello che il canale sta suonando, e i registri già scritti
    struct Channel
    {
        int period = -1, volume = -1;
        bool dma = false;
        bool user = false;   // il campione caricato (se no una forma di fabbrica)
        int length = 32;     // forma di fabbrica: campioni per giro
    };

    struct SampleSlot
    {
        uint32_t bytes = 0, loopStart = 0, loopBytes = 0;
    };

    PaulaBank chips;
    double rate = 48000.0;
    VoiceParams params[voices] {};
    std::atomic<float>* model = nullptr; std::atomic<float>* clock = nullptr; std::atomic<float>* led = nullptr;
    std::atomic<float>* width = nullptr;

    std::array<std::array<PlayerEnvelope, voices>, maxChips> envelopes {};
    std::array<std::array<Channel, voices>, maxChips> written {};
    std::array<SampleSlot, PaulaSamples::userSlots> samples {};

    // I trucchi da player (arpeggio, vibrato, slide, glide)
    TrickParams trickKnobs;
    PlayerTricks tricks;

    int framesFor (float ms) const;
    double perSecond() const;
    double hzFor (int chip, int voice, float bend) const;
    int periodFor (int chip, int voice, double hz) const;
    void trigger (int chip, int voice, double hz);
    void stop (int chip, int voice);
};
