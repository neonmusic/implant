#pragma once

#include <array>
#include <cmath>

// Quello che sta intorno ai chip, uguale per tutti: dal clock del chip ai campioni della DAW.
namespace ChipDsp
{
    constexpr double pi = 3.14159265358979323846;

    // Il chip lavora a 4 volte i campioni; questo filtro toglie quello che sta sopra i 20 kHz circa e tiene un
    // campione su 4, così le armoniche alte delle forme d'onda non tornano giù come sporco digitale.
    // 128 coefficienti (sinc con finestra di Blackman): dritto fino a 16 kHz circa, -74 dB da dove lo sporco
    // ricadrebbe sotto i 20 kHz. Nessuna allocazione.
    class Decimator4
    {
    public:
        static constexpr int factor = 4;
        static constexpr int taps = 128;

        // Il ritardo, in campioni della DAW: (128 - 1) / 2 / 4 = 15,875, cioè 16. A fase lineare: tutte le
        // frequenze arrivano con lo stesso ritardo, quindi le uscite che passano da qui restano allineate fra loro.
        static constexpr int latency = 16;

        Decimator4()
        {
            // Taglio a 0.112 della velocità interna (20 kHz a 44.1 kHz × 4)
            constexpr double cutoff = 0.112;
            double sum = 0.0;

            for (int i = 0; i < taps; ++i)
            {
                const auto m = i - (taps - 1) * 0.5;
                const auto sinc = std::abs (m) < 1e-9 ? 2.0 * cutoff : std::sin (2.0 * pi * cutoff * m) / (pi * m);
                const auto x = 2.0 * pi * i / (taps - 1);
                const auto window = 0.42 - 0.5 * std::cos (x) + 0.08 * std::cos (2.0 * x);
                coefficients[(size_t) i] = (float) (sinc * window);
                sum += sinc * window;
            }

            for (auto& c : coefficients)
                c = (float) (c / sum);
        }

        void reset() { history.fill (0.0f); position = 0; }

        // Un campione a velocità interna
        void push (float x)
        {
            position = (position + 1) % taps;
            history[(size_t) position] = x;
            history[(size_t) (position + taps)] = x; // la copia: il conto dopo non deve fare il giro
        }

        // Il campione in uscita (da chiedere dopo ogni 4 push)
        float output() const
        {
            const float* h = history.data() + position + 1;
            float y = 0.0f;

            for (int i = 0; i < taps; ++i)
                y += coefficients[(size_t) i] * h[i];

            return y;
        }

    private:
        std::array<float, taps> coefficients {};
        std::array<float, taps * 2> history {};
        int position = 0;
    };

    // Ritarda di Decimator4::latency campioni quello che non passa dal filtro anti-sporco (Env), così resta
    // allineato con le uscite che ci passano. Nessuna allocazione.
    class LatencyDelay
    {
    public:
        void reset() { buffer.fill (0.0f); position = 0; }

        float process (float x)
        {
            const auto y = buffer[(size_t) position];
            buffer[(size_t) position] = x;
            position = (position + 1) % Decimator4::latency;
            return y;
        }

    private:
        std::array<float, Decimator4::latency> buffer {};
        int position = 0;
    };

    // Toglie la continua, come il condensatore all'uscita audio del C64 (taglio a 10 Hz circa). Lo usa il modulo
    // Output della patchbay: il condensatore sta sulla scheda, non nel chip
    class DcBlocker
    {
    public:
        void prepare (double sampleRate) { r = (float) std::exp (-2.0 * pi * 10.0 / sampleRate); }
        void reset() { x1 = y1 = 0.0f; }

        float process (float x)
        {
            const auto y = x - x1 + r * y1;
            x1 = x;
            y1 = y;
            return y;
        }

    private:
        float r = 0.999f, x1 = 0.0f, y1 = 0.0f;
    };
}
