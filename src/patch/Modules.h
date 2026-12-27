#pragma once

#include "../chips/ChipDsp.h"
#include "../chips/RetroChip.h"
#include "PatchModule.h"

#include <cstdint>

// I moduli della patchbay della Fase 1. Il chip è la sorgente; intorno ci sono i moduli "analogici", liberi da
// collegare: non cambiano il chip, lavorano su quello che esce.
namespace Patch
{
    constexpr double pi = 3.14159265358979323846;
    constexpr float middleC = 261.6256f;

    // Le uscite del chip inserito nel cassettino: per ogni voce il suono, l'oscillatore, l'inviluppo; e Chip mix
    class ChipModule : public Module
    {
    public:
        const char* name() const override { return "Chip"; }
        int numInputs() const override { return 0; }
        // Le prese (i numeri restano quelli dei cavi già salvati: le nuove in fondo). Mix L / Mix R: lo stereo del chip
        // (Paula); Voice 4, Osc 4, Env 4: il quarto canale di Paula (zero con SID e AY)
        enum Port { voice1, voice2, voice3, osc1, osc2, osc3, env1, env2, env3, chipMix, mixLeft, mixRight, voice4, osc4, env4, portCount };

        int numOutputs() const override { return portCount; }
        PortInfo input (int) const override { return { "", Signal::audio }; }

        PortInfo output (int i) const override
        {
            static constexpr PortInfo ports[] { { "Voice 1", Signal::audio }, { "Voice 2", Signal::audio }, { "Voice 3", Signal::audio },
                                                { "Osc 1", Signal::audio }, { "Osc 2", Signal::audio }, { "Osc 3", Signal::audio },
                                                { "Env 1", Signal::modulation }, { "Env 2", Signal::modulation }, { "Env 3", Signal::modulation },
                                                { "Chip mix", Signal::audio }, { "Mix L", Signal::audio }, { "Mix R", Signal::audio },
                                                { "Voice 4", Signal::audio }, { "Osc 4", Signal::audio }, { "Env 4", Signal::modulation } };
            return ports[i];
        }

        // La patchbay dice dove leggere prima di ogni pezzetto (il chip ha già calcolato tutto il blocco)
        void setSource (const RetroChip* newChip) noexcept { chip = newChip; }
        void setPosition (int newPosition) noexcept { position = newPosition; }

        void process (const float* const*, float* const* out, int n) noexcept override
        {
            for (int o = 0; o < portCount; ++o)
            {
                const float* source = nullptr;

                if (chip != nullptr)
                {
                    const auto voice = o < chipMix ? o % 3 : 3;
                    const auto has = voice < chip->numVoices();

                    if (o == chipMix)                     source = chip->mixOutput();
                    else if (o == mixLeft)                source = chip->mixLeftOutput();
                    else if (o == mixRight)               source = chip->mixRightOutput();
                    else if (o < osc1 || o == voice4)     source = has ? chip->voiceOutput (voice) : nullptr;
                    else if (o < env1 || o == osc4)       source = has ? chip->oscillatorOutput (voice) : nullptr;
                    else                                  source = has ? chip->envelopeOutput (voice) : nullptr;
                }

                for (int s = 0; s < n; ++s)
                    out[o][s] = source != nullptr ? source[position + s] : 0.0f;
            }
        }

    private:
        const RetroChip* chip = nullptr;
        int position = 0;
    };

    // La tastiera (MIDI): gate, pitch, velocity. Il plugin li scrive, già ritardati quanto il chip (così restano
    // allineati con le uscite del chip)
    class KeysModule : public Module
    {
    public:
        const char* name() const override { return "Keys"; }
        int numInputs() const override { return 0; }
        int numOutputs() const override { return 3; }
        PortInfo input (int) const override { return { "", Signal::modulation }; }

        PortInfo output (int i) const override
        {
            static constexpr PortInfo ports[] { { "Gate", Signal::modulation }, { "Pitch", Signal::modulation }, { "Velocity", Signal::modulation } };
            return ports[i];
        }

        void setSource (const float* gate, const float* pitch, const float* velocity) noexcept { sources = { gate, pitch, velocity }; }
        void setPosition (int newPosition) noexcept { position = newPosition; }

        void process (const float* const*, float* const* out, int n) noexcept override
        {
            for (int o = 0; o < 3; ++o)
                for (int s = 0; s < n; ++s)
                    out[o][s] = sources[(size_t) o] != nullptr ? sources[(size_t) o][position + s] : 0.0f;
        }

    private:
        std::array<const float*, 3> sources {};
        int position = 0;
    };

    // Un oscillatore analogico in più (seno, triangolo, dente di sega, quadra); sega e quadra senza sporco digitale (polyBLEP)
    class OscillatorModule : public Module
    {
    public:
        enum Param { wave, tune, fine, fmAmount };

        const char* name() const override { return "Oscillator"; }
        int numInputs() const override { return 2; }
        int numOutputs() const override { return 1; }
        int numParams() const override { return 4; }

        PortInfo input (int i) const override { return i == 0 ? PortInfo { "Pitch", Signal::modulation } : PortInfo { "FM", Signal::modulation }; }
        PortInfo output (int) const override { return { "Out", Signal::audio }; }

        ParamInfo param (int i) const override
        {
            static constexpr const char* waves[] { "Sine", "Triangle", "Sawtooth", "Square" };
            switch (i)
            {
                case wave:     return { "Wave", 0.0f, 3.0f, 2.0f, false, waves, 4 };
                case tune:     return { "Tune", -24.0f, 24.0f, 0.0f, false, nullptr, 0, "st" };
                case fine:     return { "Fine", -1.0f, 1.0f, 0.0f, false, nullptr, 0, "st" };
                default:       return { "FM amount", 0.0f, 2.0f, 0.0f, false, nullptr, 0, "oct" };
            }
        }

        void reset() override { phase = 0.0; }

        void process (const float* const* in, float* const* out, int n) noexcept override
        {
            const auto shape = (int) std::lround (getParam (wave));
            const auto base = (getParam (tune) + getParam (fine)) / 12.0f;
            const auto fm = getParam (fmAmount);

            for (int s = 0; s < n; ++s)
            {
                const auto hz = middleC * std::exp2 (in[0][s] + base + fm * in[1][s]);
                const auto step = std::fmin ((double) hz / sampleRate, 0.45);
                phase += step;

                if (phase >= 1.0)
                    phase -= 1.0;

                const auto t = (float) phase, dt = (float) step;
                float y = 0.0f;

                switch (shape)
                {
                    case 0:
                        y = (float) std::sin (2.0 * pi * phase);
                        break;

                    case 1:
                        y = t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t; // le sue armoniche scendono in fretta: pulito così
                        break;

                    case 2:
                        y = 2.0f * t - 1.0f - blep (t, dt);
                        break;

                    default:
                        y = (t < 0.5f ? 1.0f : -1.0f) + blep (t, dt) - blep (std::fmod (t + 0.5f, 1.0f), dt);
                        break;
                }

                out[0][s] = y;
            }
        }

    private:
        double phase = 0.0;

        // La correzione vicino al salto (polyBLEP)
        static float blep (float t, float dt) noexcept
        {
            if (t < dt)        { t /= dt; return t + t - t * t - 1.0f; }
            if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
            return 0.0f;
        }
    };

    // Un filtro analogico multimodo, 12 dB per ottava, con le tre uscite insieme. È un filtro della patchbay, separato
    // dal filtro interno del chip: si collega dove si vuole
    class FilterModule : public Module
    {
    public:
        enum Param { cutoff, resonance, modAmount };

        const char* name() const override { return "Filter"; }
        int numInputs() const override { return 2; }
        int numOutputs() const override { return 3; }
        int numParams() const override { return 3; }

        PortInfo input (int i) const override { return i == 0 ? PortInfo { "In", Signal::audio } : PortInfo { "Cutoff", Signal::modulation }; }

        PortInfo output (int i) const override
        {
            static constexpr PortInfo ports[] { { "Low", Signal::audio }, { "Band", Signal::audio }, { "High", Signal::audio } };
            return ports[i];
        }

        ParamInfo param (int i) const override
        {
            switch (i)
            {
                case cutoff:    return { "Cutoff", 20.0f, 20000.0f, 2000.0f, true, nullptr, 0, "Hz" };
                case resonance: return { "Resonance", 0.0f, 1.0f, 0.0f };
                default:        return { "Mod amount", -1.0f, 1.0f, 0.0f, false, nullptr, 0, "" }; // ±5 ottave a modulazione piena
            }
        }

        void reset() override { ic1 = ic2 = 0.0f; }

        void process (const float* const* in, float* const* out, int n) noexcept override
        {
            const auto base = getParam (cutoff);
            const auto amount = getParam (modAmount) * 5.0f;
            const auto k = 2.0f - 1.98f * getParam (resonance); // da Q 0,5 a Q 50: vicino al massimo fischia
            const auto top = (float) (sampleRate * 0.45);

            for (int s = 0; s < n; ++s)
            {
                const auto hz = std::fmax (10.0f, std::fmin (top, base * std::exp2 (amount * in[1][s])));
                const auto g = (float) std::tan (pi * hz / sampleRate);
                const auto a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;

                const auto x = rails (in[0][s]);
                const auto v3 = x - ic2;
                const auto v1 = a1 * ic1 + a2 * v3;
                const auto v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = rails (2.0f * v1 - ic1);
                ic2 = rails (2.0f * v2 - ic2);

                out[0][s] = v2;
                out[1][s] = v1;
                out[2][s] = x - k * v1 - v2;
            }
        }

    private:
        float ic1 = 0.0f, ic2 = 0.0f;
    };

    // Un inviluppo analogico (le curve a esponenziale dei condensatori), separato da quelli del chip
    class EnvelopeModule : public Module
    {
    public:
        enum Param { attack, decay, sustain, release };

        const char* name() const override { return "Envelope"; }
        int numInputs() const override { return 1; }
        int numOutputs() const override { return 1; }
        int numParams() const override { return 4; }
        PortInfo input (int) const override { return { "Gate", Signal::modulation }; }
        PortInfo output (int) const override { return { "Out", Signal::modulation }; }

        ParamInfo param (int i) const override
        {
            switch (i)
            {
                case attack:  return { "Attack", 1.0f, 5000.0f, 5.0f, true, nullptr, 0, "ms" };
                case decay:   return { "Decay", 1.0f, 5000.0f, 300.0f, true, nullptr, 0, "ms" };
                case sustain: return { "Sustain", 0.0f, 1.0f, 0.6f };
                default:      return { "Release", 1.0f, 10000.0f, 400.0f, true, nullptr, 0, "ms" };
            }
        }

        void reset() override { level = 0.0f; gateWasOn = false; stage = Stage::idle; }

        void process (const float* const* in, float* const* out, int n) noexcept override
        {
            // Attack punta a 1,2 e si ferma a 1 (come i condensatori veri): il tempo è quello per arrivare a 1.
            // Decay e release: il tempo per fare il 99% della strada.
            const auto coefficient = [this] (float ms, float lnRatio) { return (float) std::exp (-lnRatio / (ms * 0.001 * sampleRate)); };
            const auto attackCoef = coefficient (getParam (attack), 1.7918f), decayCoef = coefficient (getParam (decay), 4.6052f);
            const auto releaseCoef = coefficient (getParam (release), 4.6052f);
            const auto sustainLevel = getParam (sustain);

            for (int s = 0; s < n; ++s)
            {
                const auto gateOn = in[0][s] > 0.5f;

                if (gateOn && ! gateWasOn)  stage = Stage::attack;
                if (! gateOn && gateWasOn)  stage = Stage::release;
                gateWasOn = gateOn;

                switch (stage)
                {
                    case Stage::attack:
                        level = 1.2f + (level - 1.2f) * attackCoef;
                        if (level >= 1.0f) { level = 1.0f; stage = Stage::decay; }
                        break;

                    case Stage::decay:   level = sustainLevel + (level - sustainLevel) * decayCoef; break;
                    case Stage::release: level *= releaseCoef; break;
                    case Stage::idle:    break;
                }

                out[0][s] = level;
            }
        }

    private:
        enum class Stage { idle, attack, decay, release };
        Stage stage = Stage::idle;
        float level = 0.0f;
        bool gateWasOn = false;
    };

    // VCA: il volume comandato. Guadagno = Level + CV × Amount (mai sotto zero)
    class VcaModule : public Module
    {
    public:
        enum Param { levelParam, cvAmount };

        const char* name() const override { return "VCA"; }
        int numInputs() const override { return 2; }
        int numOutputs() const override { return 1; }
        int numParams() const override { return 2; }
        PortInfo input (int i) const override { return i == 0 ? PortInfo { "In", Signal::audio } : PortInfo { "CV", Signal::modulation }; }
        PortInfo output (int) const override { return { "Out", Signal::audio }; }

        ParamInfo param (int i) const override
        {
            return i == levelParam ? ParamInfo { "Level", 0.0f, 1.0f, 1.0f } : ParamInfo { "CV amount", 0.0f, 1.0f, 1.0f };
        }

        void process (const float* const* in, float* const* out, int n) noexcept override
        {
            const auto level = getParam (levelParam), amount = getParam (cvAmount);

            for (int s = 0; s < n; ++s)
                out[0][s] = rails (in[0][s] * std::fmax (0.0f, level + amount * in[1][s]));
        }
    };

    // LFO: la modulazione lenta (o veloce: fino a 50 Hz). Rate in ingresso in ottave
    class LfoModule : public Module
    {
    public:
        enum Param { rate, shape };

        const char* name() const override { return "LFO"; }
        int numInputs() const override { return 1; }
        int numOutputs() const override { return 1; }
        int numParams() const override { return 2; }
        PortInfo input (int) const override { return { "Rate", Signal::modulation }; }
        PortInfo output (int) const override { return { "Out", Signal::modulation }; }

        ParamInfo param (int i) const override
        {
            static constexpr const char* shapes[] { "Sine", "Triangle", "Sawtooth", "Square", "Random" };
            return i == rate ? ParamInfo { "Rate", 0.01f, 50.0f, 1.0f, true, nullptr, 0, "Hz" }
                             : ParamInfo { "Shape", 0.0f, 4.0f, 0.0f, false, shapes, 5 };
        }

        void reset() override { phase = 0.0; held = 0.0f; noise = 22222u; }

        void process (const float* const* in, float* const* out, int n) noexcept override
        {
            const auto hz = getParam (rate);
            const auto form = (int) std::lround (getParam (shape));

            for (int s = 0; s < n; ++s)
            {
                phase += hz * std::exp2 (in[0][s]) / sampleRate;

                if (phase >= 1.0)
                {
                    phase -= std::floor (phase);
                    noise = noise * 1664525u + 1013904223u; // a ogni giro un valore nuovo, tenuto fermo
                    held = (float) (noise >> 8) / 8388608.0f - 1.0f;
                }

                const auto t = (float) phase;
                float y = 0.0f;

                switch (form)
                {
                    case 0:  y = (float) std::sin (2.0 * pi * phase); break;
                    case 1:  y = t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t; break;
                    case 2:  y = 1.0f - 2.0f * t; break;
                    case 3:  y = t < 0.5f ? 1.0f : -1.0f; break;
                    default: y = held; break;
                }

                out[0][s] = y;
            }
        }

    private:
        double phase = 0.0;
        float held = 0.0f;
        uint32_t noise = 22222u;
    };

    // Mult: un ingresso, tre copie
    class MultModule : public Module
    {
    public:
        const char* name() const override { return "Mult"; }
        int numInputs() const override { return 1; }
        int numOutputs() const override { return 3; }
        PortInfo input (int) const override { return { "In", Signal::audio }; }

        PortInfo output (int i) const override
        {
            static constexpr PortInfo ports[] { { "Out 1", Signal::audio }, { "Out 2", Signal::audio }, { "Out 3", Signal::audio } };
            return ports[i];
        }

        void process (const float* const* in, float* const* out, int n) noexcept override
        {
            for (int o = 0; o < 3; ++o)
                for (int s = 0; s < n; ++s)
                    out[o][s] = in[0][s];
        }
    };

    // Output: quello che esce dal plugin. Il condensatore della scheda del C64 toglie la continua, poi il volume.
    // Right, senza cavo, prende quello che arriva a Left
    class OutputModule : public Module
    {
    public:
        enum Param { levelParam };

        const char* name() const override { return "Output"; }
        int numInputs() const override { return 2; }
        int numOutputs() const override { return 0; }
        int numParams() const override { return 1; }
        PortInfo input (int i) const override { return i == 0 ? PortInfo { "Left", Signal::audio } : PortInfo { "Right", Signal::audio }; }
        PortInfo output (int) const override { return { "", Signal::audio }; }
        ParamInfo param (int) const override { return { "Level", 0.0f, 1.0f, 1.0f }; }

        void prepare (double newSampleRate) override
        {
            Module::prepare (newSampleRate);
            capacitor[0].prepare (newSampleRate);
            capacitor[1].prepare (newSampleRate);
        }

        void reset() override { capacitor[0].reset(); capacitor[1].reset(); }

        void process (const float* const* in, float* const*, int n) noexcept override
        {
            const auto level = getParam (levelParam);

            for (int s = 0; s < n; ++s)
            {
                left[(size_t) s] = capacitor[0].process (in[0][s]) * level;
                right[(size_t) s] = capacitor[1].process (in[1][s]) * level;
            }
        }

        std::array<float, subBlock> left {}, right {};

    private:
        ChipDsp::DcBlocker capacitor[2];
    };
}
