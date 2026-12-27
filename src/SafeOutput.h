#pragma once

#include <cmath>

// Safe Output: la protezione dell'ascoltatore, all'uscita del plugin, fuori dal chip. Il chip resta com'è (anche
// i colpi del Authentic ADSR); qui si abbassa solo quello che supera il tetto.
// Sotto il tetto il suono passa identico, bit per bit. Sopra, il volume scende subito (senza anticipo: nessuna
// latenza in più) e risale in 100 ms. Un guadagno solo per tutti i canali, così lo stereo non si sposta.
// Nessuna allocazione: si può usare nel thread audio.
class SafeOutput
{
public:
    void prepare (double sampleRate) { recovery = (float) (1.0 - std::exp (-1.0 / (0.1 * sampleRate))); }
    void reset() { gain = 1.0f; }

    void setEnabled (bool on) { enabled = on; if (! on) gain = 1.0f; }
    bool isEnabled() const { return enabled; }

    // Il tetto in dB sotto il massimo (di serie -1 dB)
    void setCeilingDb (float db) { ceiling = std::pow (10.0f, db / 20.0f); }

    void process (float* const* channels, int numChannels, int numSamples)
    {
        if (! enabled)
            return;

        for (int n = 0; n < numSamples; ++n)
        {
            float peak = 0.0f;

            for (int c = 0; c < numChannels; ++c)
                peak = std::fmax (peak, std::fabs (channels[c][n]));

            // Il volume risale piano (a 0,01 dB da 1 torna esatto: poi passa identico), ma mai sopra quello che serve
            const auto needed = peak > ceiling ? ceiling / peak : 1.0f;
            const auto recovered = gain > 0.999f ? 1.0f : gain + (1.0f - gain) * recovery;
            gain = std::fmin (recovered, needed);

            if (gain < 1.0f)
                for (int c = 0; c < numChannels; ++c)
                    channels[c][n] *= gain;
        }
    }

    float currentGain() const { return gain; }

private:
    bool enabled = true;
    float ceiling = 0.891f; // -1 dB
    float gain = 1.0f;
    float recovery = 0.0002f;
};
