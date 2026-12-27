#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <cstdint>
#include <vector>

// I campioni di Paula e dove stanno nella chip RAM (512 KB, come un Amiga 500):
//   0x0000          la parola di silenzio (il "loop" dei colpi senza loop, come in ProTracker)
//   0x0100…         le forme d'onda di fabbrica a 8 bit, ognuna lunga 32, 16 e 8 campioni (le note alte usano quelle
//                   corte: col DMA un campione non può durare meno di 113 colpi di clock)
//   0x0400…         il rumore di fabbrica, 8192 campioni
//   0x2800…         i campioni caricati, uno per canale (A, B, C, D), al massimo 128512 byte l'uno (7,75 s)
// Un WAV caricato diventa 8 bit come in un tracker: mono, ricampionato a 16574 Hz (il Do-3 di ProTracker, periodo 214
// col clock PAL) con un filtro che toglie quello che non ci sta, portato al massimo (i bit sono pochi), con o senza
// dithering. Il Do centrale (nota MIDI 60) lo suona alla sua altezza. Il loop del WAV, se c'è, diventa il loop di Paula
// (a parole: inizio e lunghezza pari); senza loop è un colpo solo.
namespace PaulaSamples
{
    constexpr uint32_t silence = 0x0000;
    constexpr uint32_t noiseAddress = 0x0400, noiseBytes = 8192;
    constexpr int userSlots = 4;
    constexpr uint32_t userStart = 0x2800, userStride = 0x1f600, maxUserBytes = userStride;
    constexpr double userRate = 3546895.0 / 214.0;

    // Le forme di fabbrica (l'ultima è il rumore)
    const juce::StringArray& waveNames();
    int numWaves();
    bool isNoise (int wave);

    // Dove sta la forma (lunga 32, 16 o 8)
    uint32_t waveAddress (int wave, int length);

    // Le forme di fabbrica a 8 bit: lunghe 32, 16 o 8 (le corte sono la media di due campioni della più lunga)
    std::vector<int8_t> makeWave (int wave, int length);
    std::vector<int8_t> makeNoise();

    // Tutta la parte di fabbrica della chip RAM: silenzio, forme, rumore (indirizzo, dati)
    std::vector<std::pair<uint32_t, std::vector<int8_t>>> factoryMemory();

    // Un campione caricato, già a 8 bit
    struct Sample
    {
        juce::String name;
        std::vector<int8_t> data;          // lunghezza pari
        uint32_t loopStart = 0, loopBytes = 0; // 0 byte: niente loop
        bool dithered = false;
    };

    // Da un suono qualunque (mono, -1…1) a un campione di Paula. loopStart / loopEnd nei campioni del suono (fine
    // esclusa); loopEnd <= loopStart: niente loop
    Sample convert (const juce::String& name, const std::vector<float>& sound, double soundRate, int64_t loopStart, int64_t loopEnd, bool dither);

    // Da un file (WAV, AIFF, FLAC…): legge, fa la media dei canali, prende il loop se il file lo dice. false se non lo legge
    bool load (const juce::File&, bool dither, Sample& result);
}
