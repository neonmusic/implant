#pragma once

#include "../ChipDsp.h"
#include "../RetroChip.h"

#include <array>
#include <cstdint>
#include <vector>

// Le due macchine: l'Amiga 500 (filtro della scheda a 4,4 kHz, 512 KB di chip RAM) e l'Amiga 1200 (filtro a 34 kHz,
// 2 MB). Paula è lo stesso chip: cambia la scheda intorno.
enum class PaulaModel : uint8_t { a500, a1200 };

namespace PaulaClock
{
    constexpr double pal  = 3546895.0;
    constexpr double ntsc = 3579545.0;

    // Il periodo per suonare un campione a hz campioni al secondo: hz = clock / periodo
    inline uint16_t periodFor (double hz, double clock) noexcept
    {
        const auto period = clock / hz + 0.5;
        return (uint16_t) (period < 1.0 ? 1.0 : (period > 65535.0 ? 65535.0 : period));
    }
}

// Gli indirizzi dei registri audio, come sull'Amiga (dalla base dei chip custom, 0xDFF000)
namespace PaulaRegister
{
    constexpr uint16_t dmacon = 0x96, adkcon = 0x9e;

    // Il canale N (0…3) sta a 0xA0 + N × 0x10
    constexpr uint16_t channel (int n) { return (uint16_t) (0xa0 + n * 0x10); }
    constexpr uint16_t lch = 0x0, lcl = 0x2, len = 0x4, per = 0x6, vol = 0x8, dat = 0xa;

    // I bit di DMACON e ADKCON
    constexpr uint16_t set = 0x8000, dmaEnable = 0x0200;
}

// Paula (MOS 8364), il chip audio dell'Amiga, scritto da zero seguendo l'Amiga Hardware Reference Manual.
// Non ha oscillatori: ognuno dei 4 canali legge da solo (DMA) parole di 16 bit dalla chip RAM, due campioni a 8 bit con
// segno, e tiene fermo ogni campione per "periodo" colpi di clock (niente interpolazione: i gradini e le loro copie sopra
// la frequenza del campione restano, sono il suono dell'Amiga). Volume 0…64 lineare.
// Il giro: quando il DMA di un canale parte, il chip si copia dove sta il campione (AUDxLC) e quanto è lungo (AUDxLEN,
// in parole) e dà l'interruzione; da lì i due registri si possono riscrivere e valgono al giro dopo (il loop di
// ProTracker). Il DMA dà una parola per riga dello schermo: sotto un periodo di 113 il canale non va più veloce.
// Col DMA spento si può scrivere AUDxDAT a mano: il canale suona quella parola e tiene l'ultimo campione.
// ADKCON, i modi "attach": il canale N con i suoi dati comanda il volume e/o il periodo del canale N + 1 e non suona.
// Stereo fisso: canali 0 e 3 a sinistra, 1 e 2 a destra.
// I registri si scrivono a parole (writeWord) con gli indirizzi veri, o a byte (writeRegister: byte alto all'indirizzo
// pari, la parola vale quando arriva il byte basso, all'indirizzo dispari).
// Intorno al chip, la scheda: il passa-basso fisso (A500 4,4 kHz, A1200 34 kHz) e il filtro LED (due vie, 3,1 kHz),
// solo su Chip mix (sinistra, destra e la loro media). Voice N è il canale com'esce, prima della scheda.
class PaulaChip final : public RetroChip
{
public:
    static constexpr int voices = 4;
    static constexpr uint32_t memorySize = 2 * 1024 * 1024;

    PaulaChip();

    const char* name() const override { return "PAULA"; }
    int numVoices() const override { return voices; }

    void setModel (PaulaModel);
    PaulaModel getModel() const { return model; }
    void setClock (double hz);
    double getClock() const { return chipClock; }

    // Il filtro LED (sulla scheda, comandato dal programma con la luce dell'alimentazione)
    void setLedFilter (bool on) { led = on; }
    bool getLedFilter() const { return led; }

    // La chip RAM: 512 KB sull'A500, 2 MB sull'A1200 (gli indirizzi fanno il giro). Da riempire fuori dall'audio
    // (o, nel thread audio, solo fra un process() e l'altro: è una copia, niente memoria presa)
    void loadMemory (uint32_t address, const int8_t* data, size_t count);

    // Più Paula possono leggere la stessa chip RAM (i banchi): memorySize byte, di chi la passa. nullptr: la sua
    void shareMemory (int8_t* shared) { ram = shared != nullptr ? shared : ownMemory.data(); }
    uint32_t memoryMask() const { return model == PaulaModel::a1200 ? 0x1fffff : 0x7ffff; }

    void prepare (double sampleRate, int maximumBlock) override;
    void reset() override;

    void writeWord (uint16_t address, uint16_t value);
    void writeRegister (uint8_t address, uint8_t value) override;
    uint8_t readRegister (uint8_t address) const override { return shadow[address]; }

    // L'interruzione del canale: il DMA ha preso dove sta il campione e quanto è lungo (ora si può scrivere il loop),
    // o una parola scritta a mano è finita. Si legge e si cancella
    bool takeInterrupt (int channel);

    void process (int start, int count) override;
    int latencySamples() const override { return ChipDsp::Decimator4::latency; }

    // Il suono a velocità interna, sommato in into (come RetroChip::Internal, ma con 4 voci e lo stereo)
    struct StereoInternal
    {
        float* voice[voices];
        float* osc[voices];
        float* left;
        float* right;
        float* env[voices];
    };

    void renderInternal (int count, const StereoInternal& into);

    const float* voiceOutput (int voice) const override      { return voiceOut[(size_t) voice].data(); }
    const float* oscillatorOutput (int voice) const override { return oscOut[(size_t) voice].data(); }
    const float* envelopeOutput (int voice) const override   { return envOut[(size_t) voice].data(); }
    const float* mixOutput() const override                  { return mixOut.data(); }
    const float* mixLeftOutput() const override              { return leftOut.data(); }
    const float* mixRightOutput() const override             { return rightOut.data(); }

    // I filtri della scheda (anche per i banchi di chip)
    class BoardFilter
    {
    public:
        void prepare (double internalRate, PaulaModel);
        void reset() { fixedState = ledLow = ledBand = 0.0f; }
        float process (float x, bool led);

    private:
        float fixedG = 0.0f, ledA1 = 0.0f, ledA2 = 0.0f, ledA3 = 0.0f, ledK = 0.0f;
        float fixedState = 0.0f, ledLow = 0.0f, ledBand = 0.0f;
    };

private:
    struct Channel
    {
        // I registri
        uint32_t location = 0;
        uint16_t length = 0, period = 0, volume = 0, data = 0;

        // Dentro il chip
        bool dma = false, manual = false, pending = false, attachVolumeNext = true;
        uint32_t pointer = 0, wordsLeft = 0;
        uint16_t word = 0;
        int byteIndex = 0;
        int8_t sample = 0;
        double left = 0.0; // colpi di clock fino al prossimo campione
        bool interrupt = false;
    };

    static constexpr double idle = 1.0e18; // un canale fermo tiene il suo campione

    PaulaModel model = PaulaModel::a500;
    double chipClock = PaulaClock::pal;
    double sampleRate = 48000.0;
    double ticksPerInternal = 1.0;
    bool led = false;

    std::vector<int8_t> ownMemory;
    int8_t* ram = nullptr;
    std::array<uint8_t, 256> shadow {};
    std::array<Channel, voices> channels {};
    uint16_t dmacon = 0, adkcon = 0;
    BoardFilter leftFilter, rightFilter;

    ChipDsp::Decimator4 voiceDecimator[voices], oscDecimator[voices], leftDecimator, rightDecimator;
    ChipDsp::LatencyDelay envDelay[voices];
    std::vector<float> internalVoice[voices], internalOsc[voices], internalLeft, internalRight, internalEnv[voices];
    std::vector<float> voiceOut[voices], oscOut[voices], envOut[voices], leftOut, rightOut, mixOut;

    bool dmaOn (int channel) const;
    bool modulates (int channel) const; // il canale comanda il canale dopo (attach) e non suona
    float volumeOf (int channel) const;
    double periodOf (int channel) const;
    uint16_t readWord (uint32_t address) const;
    void fetchWord (Channel&);
    void startDma (int channel);
    void nextSample (int channel);
    void writeChannel (int channel, uint16_t offset, uint16_t value);
};
