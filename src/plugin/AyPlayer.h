#pragma once

#include "../chips/ay/AyBank.h"
#include "PlayerEnvelope.h"
#include "TrickParams.h"

#include <juce_audio_processors/juce_audio_processors.h>

// Il "player" dell'AY: fa quello che facevano i programmi musicali dello Spectrum. Il chip non ha inviluppi per voce:
// il player cambia il volume di ogni canale a ogni fotogramma (50 o 60 volte al secondo) seguendo un inviluppo software
// (attack, decay, sustain, release) e ne viene il suono a gradini del 128K. La nota parte nel suo momento esatto; i
// gradini del volume cadono sui fotogrammi.
// Il "buzz": il canale usa l'inviluppo hardware come forma d'onda, con il suo giro alla frequenza della nota (± ottave);
// l'inviluppo è uno per chip, lo comanda la nota buzz partita per ultima; ogni nota buzz lo fa ripartire. A gate
// chiuso un canale buzz tace (come nei player dello Spectrum).
// Il processore decide dove va ogni nota (MONO, LAYER, VOICE, come per il SID) e lo passa con update().
class AyPlayer
{
public:
    static constexpr int maxChips = AyBank::maxChips;

    // Dove sta ogni nota: per ogni chip e canale
    using VoicePlan = NotePlan;
    using Plans = NotePlans<3, maxChips>;

    explicit AyPlayer (juce::AudioProcessorValueTreeState&);

    AyBank& bank() { return chips; }
    const AyBank& bank() const { return chips; }

    void prepare (double sampleRate, int maximumBlock);
    void reset();

    // A ogni pezzo di blocco: le note, i chip in uso, il pitch bend (semitoni) → i registri (solo quelli che cambiano)
    void update (const Plans&, int activeChips, float bend);

    // Un fotogramma: gli inviluppi software fanno un passo
    void frame();
    int frameLength() const; // in campioni

    // In VOICE si usano solo i canali accesi che seguono la tastiera
    bool usable (int voice) const;

    // Per i test: il livello dell'inviluppo software di un canale (0…1)
    float level (int chip, int voice) const { return envelopes[(size_t) chip][(size_t) voice].level; }

private:
    struct VoiceParams
    {
        std::atomic<float>* on; std::atomic<float>* tone; std::atomic<float>* noise; std::atomic<float>* buzz;
        std::atomic<float>* transpose; std::atomic<float>* fine; std::atomic<float>* volume;
        std::atomic<float>* attack; std::atomic<float>* decay; std::atomic<float>* sustain; std::atomic<float>* release;
        std::atomic<float>* keys;
    };

    AyBank chips;
    double rate = 48000.0;
    VoiceParams voices[3] {};
    std::atomic<float>* model = nullptr; std::atomic<float>* clock = nullptr; std::atomic<float>* noisePeriod = nullptr;
    std::atomic<float>* shape = nullptr; std::atomic<float>* buzzOctave = nullptr; std::atomic<float>* frameRate = nullptr;

    std::array<std::array<PlayerEnvelope, 3>, maxChips> envelopes {};
    std::array<std::array<int, 16>, maxChips> written {};
    std::array<uint32_t, maxChips * 3> buzzAge {};    // quando è partita ogni nota buzz (più alto = più recente)
    std::array<uint32_t, maxChips> buzzRestarted {};  // la nota buzz per cui l'inviluppo hardware è già ripartito
    uint32_t buzzCounter = 0;

    // I trucchi da player (arpeggio, vibrato, slide, glide, colpo di rumore)
    TrickParams trickKnobs;
    PlayerTricks tricks;
    double perSecond() const { return *frameRate > 0.5f ? 60.0 : 50.0; }

    void write (int chip, int address, int value, bool force = false);
    int framesFor (float ms) const;
};
