#pragma once

#include "../chips/pokey/PokeyBank.h"
#include "PlayerEnvelope.h"
#include "TrickParams.h"

#include <juce_audio_processors/juce_audio_processors.h>

// Il "player" di POKEY: fa quello che facevano i programmi musicali dell'Atari (Raster Music Tracker). POKEY non ha
// inviluppi: il player cambia il volume a ogni fotogramma (50 Hz PAL, 60 Hz NTSC) seguendo un inviluppo software.
// Come si usano i quattro canali lo sceglie chi suona (LAYOUT, nel pannello del chip):
// - 4 × 8 bit: quattro voci, ognuna un canale a 64 (o 15) kHz. Tante, ma la scala è storta (un divisore a 8 bit).
// - 2 × 16 bit: due voci intonate, i canali uniti 1+2 e 3+4 a 1,79 MHz.
// - 16 bit + 2 × 8 bit: una voce intonata (1+2) e due a 8 bit (3 e 4), come tanti brani dell'Atari: il basso sotto.
// - 2 × 8 bit + filtro: due voci (canali 1 e 2) col filtro passa-alto; i canali 3 e 4 danno il ritmo al filtro, sulla
//   stessa nota spostata di FILTER SHIFT (il suono "phaser" dei pad dell'Atari). Non suonano.
// Ogni voce ha la sua distorsione (Pure, Buzz, Gritty, Rough, Noise, Crackle). Il player sceglie il divisore che più si
// avvicina alla nota: per Pure il tono, per Buzz (il 4 bit) e Gritty (il 5 bit) il giro intero della loro sequenza, che
// suona più in basso (le tabelle "intonate" dei musicisti dell'Atari); per i rumori il divisore della nota dà il colore.
// Il processore decide dove va ogni nota (MONO, LAYER, VOICE) e lo passa con update().
class PokeyPlayer
{
public:
    static constexpr int maxChips = PokeyBank::maxChips;
    static constexpr int voices = PokeyBank::voices;

    using Plans = NotePlans<voices, maxChips>;

    enum class Layout { eightBit, sixteenBit, mixed, filter };

    // Le distorsioni, nell'ordine della manopola, e il loro AUDC (bit 5-7)
    static const juce::StringArray& distortionNames();
    static int distortionBits (int distortion);

    explicit PokeyPlayer (juce::AudioProcessorValueTreeState&);

    PokeyBank& bank() { return chips; }
    const PokeyBank& bank() const { return chips; }

    void prepare (double sampleRate, int maximumBlock);
    void reset();

    // A ogni pezzo di blocco: le note, i chip in uso, il pitch bend (semitoni) → i registri (solo quelli che cambiano)
    void update (const Plans&, int activeChips, float bend);

    // Un fotogramma: gli inviluppi software e i trucchi fanno un passo
    void frame();
    int frameLength() const; // in campioni

    Layout layout() const;
    int voiceCount() const; // quante voci dà il layout (4, 2, 3, 2)

    // In VOICE si usano solo le voci del layout accese che seguono la tastiera
    bool usable (int voice) const;

    // Il divisore per una frequenza (con la distorsione e il clock). 8 bit: AUDF a 64 o 15 kHz; 16 bit: a 1,79 MHz.
    // Per i test, e la frequenza che ne viene
    static int divider8 (double hz, int distortion, double clock, int base);
    static int divider16 (double hz, int distortion, double clock);
    static double pitchOf8 (int audf, int distortion, double clock, int base);
    static double pitchOf16 (int audf, int distortion, double clock);

    // Per i test: il livello dell'inviluppo software (0…1)
    float level (int chip, int voice) const { return envelopes[(size_t) chip][(size_t) voice].level; }

private:
    struct VoiceParams
    {
        std::atomic<float>* on; std::atomic<float>* distortion; std::atomic<float>* transpose; std::atomic<float>* fine;
        std::atomic<float>* volume; std::atomic<float>* attack; std::atomic<float>* decay; std::atomic<float>* sustain;
        std::atomic<float>* release; std::atomic<float>* keys;
    };

    // L'ultimo divisore calcolato per una voce (si ricalcola solo se cambia qualcosa)
    struct Tuning
    {
        double hz = -1.0, clock = 0.0;
        int distortion = -1, base = 0, bits = 0;
        int divider = 0;
    };

    PokeyBank chips;
    double rate = 48000.0;
    VoiceParams params[voices] {};
    std::atomic<float>* layoutParam = nullptr; std::atomic<float>* machine = nullptr; std::atomic<float>* base15 = nullptr;
    std::atomic<float>* poly9 = nullptr; std::atomic<float>* filterShift = nullptr;

    std::array<std::array<PlayerEnvelope, voices>, maxChips> envelopes {};
    std::array<std::array<int, 16>, maxChips> written {};
    std::array<std::array<Tuning, voices>, maxChips> tunings {};

    TrickParams trickKnobs;
    PlayerTricks tricks;

    double perSecond() const;
    double clockHz() const;
    int framesFor (float ms) const;
    int dividerFor (int chip, int voice, double hz, int distortion, bool sixteen);
    void write (int chip, int address, int value);
};
