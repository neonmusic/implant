#pragma once

#include <cmath>
#include <cstdint>

// I due modelli del SID: stesso motore, comportamento di ognuno
enum class SidModel : uint8_t { mos8580, mos6581 };

// Il filtro interno del SID: uno solo per tutto il chip, le voci scelgono se passarci.
// Due integratori in anello (state variable, 12 dB per ottava) con tre uscite che si sommano: passa-basso,
// passa-banda, passa-alto (basso + alto = notch). Cutoff a 11 bit, risonanza a 4 bit.
// Qui è scritto in forma "a ritardo zero" (TPT): stabile a ogni cutoff, anche a velocità interna.
// - 8580: cutoff quasi dritto, da 30 Hz a 12 kHz circa; Q da 0.707 a 1.707; pulito (lineare).
// - 6581: i suoi integratori usano transistor come resistenze comandate, e si sente:
//   - il cutoff è storto: nella parte bassa del registro si muove poco (da 240 Hz circa), poi sale in fretta fino a
//     18 kHz circa. Ogni 6581 vero è un po' diverso; questa è una curva tipica, non quella di un chip preciso.
//   - spinto forte, distorce: gli amplificatori si piegano verso i loro limiti, e la resistenza dei transistor
//     cambia con la tensione del segnale (il cutoff segue il suono: armoniche pari, asimmetriche).
//   - a volume basso resta quasi pulito.
// Nessuna allocazione: si può usare nel thread audio.
class SidFilter
{
public:
    void setModel (SidModel newModel) noexcept    { model = newModel; update(); }
    void setSampleRate (double rate) noexcept     { sampleRate = rate; update(); }
    void setCutoff (uint16_t value) noexcept      { cutoff = value & 0x7ff; update(); }
    void setResonance (uint8_t value) noexcept    { resonance = value & 0x0f; update(); }
    void setModes (bool low, bool band, bool high) noexcept { lowPass = low; bandPass = band; highPass = high; }

    void reset() noexcept { ic1 = ic2 = 0.0f; }

    // Il cutoff in Hz per il valore del registro
    double cutoffHz() const noexcept { return cutoffHz (model, cutoff); }

    static double cutoffHz (SidModel model, uint16_t value) noexcept
    {
        switch (model)
        {
            case SidModel::mos8580:
                return 30.0 + value * 5.8;

            case SidModel::mos6581:
            {
                // Una soglia morbida (il transistor che comincia a condurre) e poi una salita più che dritta
                const auto v = value / 2047.0;
                const auto softThreshold = [] (double x) { return std::log1p (std::exp (x)); };
                const auto shape = std::pow (softThreshold (8.0 * (v - 0.3)) / softThreshold (8.0 * 0.7), 1.6);
                return 220.0 + 17800.0 * shape;
            }
        }

        return 30.0;
    }

    double q() const noexcept { return 0.707 + resonance / 15.0; }

    float process (float in) noexcept
    {
        if (model == SidModel::mos6581)
            return process6581 (in);

        const auto v3 = in - ic2;
        const auto v1 = a1 * ic1 + a2 * v3;
        const auto v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;

        return mixModes (in, v1, v2);
    }

private:
    SidModel model = SidModel::mos8580;
    double sampleRate = 192000.0;
    uint16_t cutoff = 0;
    uint8_t resonance = 0;
    bool lowPass = false, bandPass = false, highPass = false;
    float ic1 = 0.0f, ic2 = 0.0f;
    float g = 0.0f, k = 1.414f, a1 = 1.0f, a2 = 0.0f, a3 = 0.0f;

    // Dove gli amplificatori del 6581 cominciano a piegarsi, in "voci a volume pieno" (tre voci sommate arrivano a 3):
    // una voce sola esce calda (2% di distorsione), tre voci forti sporche (12%). Scelto a orecchio, non misurato
    // su un chip vero.
    static constexpr float rail6581 = 2.2f;
    // Quanto il cutoff segue la tensione del segnale nel 6581
    static constexpr float follow6581 = 0.3f;

    void update() noexcept
    {
        const auto hz = std::fmin (cutoffHz(), sampleRate * 0.45);
        const auto gd = std::tan (3.14159265358979323846 * hz / sampleRate);
        const auto damping = 1.0 / q();
        g = (float) gd;
        k = (float) damping;
        a1 = (float) (1.0 / (1.0 + gd * (gd + damping)));
        a2 = (float) (gd * a1);
        a3 = (float) (gd * a2);
    }

    float mixModes (float in, float band, float low) const noexcept
    {
        float out = 0.0f;

        if (lowPass)  out += low;
        if (bandPass) out += band;
        if (highPass) out += in - k * band - low;

        return out;
    }

    // Una curva morbida verso ±1 (tanh approssimata, senza funzioni lente)
    static float bend (float x) noexcept
    {
        x = std::fmax (-3.0f, std::fmin (3.0f, x));
        return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
    }

    float process6581 (float in) noexcept
    {
        // L'ingresso si piega verso i limiti degli amplificatori
        const auto x = rail6581 * bend (in / rail6581);

        // La resistenza dei transistor scende quando la tensione sale: il cutoff segue il segnale
        const auto gm = g * (1.0f + follow6581 * bend (ic2 / rail6581));
        const auto m1 = 1.0f / (1.0f + gm * (gm + k));
        const auto m2 = gm * m1, m3 = gm * m2;

        const auto v3 = x - ic2;
        const auto v1 = m1 * ic1 + m2 * v3;
        const auto v2 = ic2 + m2 * ic1 + m3 * v3;

        // Anche dentro l'anello gli amplificatori hanno i loro limiti
        ic1 = 2.0f * rail6581 * bend ((2.0f * v1 - ic1) / (2.0f * rail6581));
        ic2 = 2.0f * rail6581 * bend ((2.0f * v2 - ic2) / (2.0f * rail6581));

        return mixModes (x, v1, v2);
    }
};
