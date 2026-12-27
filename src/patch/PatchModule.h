#pragma once

#include <array>
#include <atomic>
#include <cmath>

// Le parti comuni dei moduli della patchbay: prese (jack), manopole, il passo di lavoro.
// Convenzioni dei segnali (come in un modulare, ma in numeri):
//   audio: -1…1 (si può andare oltre: i moduli si piegano verso ±4, i loro "limiti di alimentazione");
//   pitch: ottave rispetto al Do centrale (0 = 261,63 Hz, 1 = un'ottava sopra);
//   modulazione: -1…1 (LFO) o 0…1 (inviluppi, gate, velocity).
// Ogni presa tiene un cavo solo (come i jack veri): per mandare un'uscita in più posti c'è il Mult.
namespace Patch
{
    constexpr int subBlock = 16;   // la patchbay lavora a pezzetti di 16 campioni: è il ritardo dei giri chiusi
    constexpr int maxPorts = 16;
    constexpr int maxParams = 8;

    // Il colore del cavo: audio o modulazione. Si può collegare tutto con tutto (anche l'audio a una modulazione).
    enum class Signal { audio, modulation };

    struct PortInfo
    {
        const char* name;
        Signal kind;
    };

    struct ParamInfo
    {
        const char* name;
        float minimum, maximum, defaultValue;
        bool logarithmic = false;                 // le frequenze e i tempi: la manopola gira in proporzione
        const char* const* choices = nullptr;     // un selettore a scatti invece di una manopola
        int numChoices = 0;
        const char* unit = "";
    };

    // Una curva morbida verso ±1 (tanh approssimata, senza funzioni lente)
    inline float bend (float x) noexcept
    {
        x = std::fmax (-3.0f, std::fmin (3.0f, x));
        return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
    }

    // I limiti dei moduli: oltre ±4 il segnale si piega, così un giro chiuso non esplode
    inline float rails (float x) noexcept { return 4.0f * bend (x * 0.25f); }

    class Module
    {
    public:
        virtual ~Module() = default;

        virtual const char* name() const = 0;
        virtual int numInputs() const = 0;
        virtual int numOutputs() const = 0;
        virtual int numParams() const { return 0; }
        virtual PortInfo input (int) const = 0;
        virtual PortInfo output (int) const = 0;
        virtual ParamInfo param (int) const { return { "", 0.0f, 1.0f, 0.0f }; }

        virtual void prepare (double newSampleRate) { sampleRate = newSampleRate; }
        virtual void reset() {}

        // in[i]: subBlock campioni per ogni ingresso (mai nullo: senza cavo arriva il collegamento di base o zero);
        // out[o]: subBlock campioni per ogni uscita. n può essere meno di subBlock alla fine di un blocco.
        virtual void process (const float* const* in, float* const* out, int n) noexcept = 0;

        // Le manopole: si scrivono da qualunque thread, il modulo le legge a ogni pezzetto
        void setParam (int index, float value) noexcept { params[(size_t) index].store (value, std::memory_order_relaxed); }
        float getParam (int index) const noexcept       { return params[(size_t) index].load (std::memory_order_relaxed); }

        void resetParams() noexcept
        {
            for (int p = 0; p < numParams(); ++p)
                setParam (p, param (p).defaultValue);
        }

    protected:
        double sampleRate = 48000.0;
        std::array<std::atomic<float>, maxParams> params {};
    };
}
