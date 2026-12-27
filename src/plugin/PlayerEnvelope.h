#pragma once

#include <algorithm>
#include <array>

// Quello che serve ai "player" dei chip senza inviluppo per voce (AY, Paula), come i programmi musicali dello Spectrum e
// i tracker dell'Amiga: dove sta ogni nota e un inviluppo di volume che fa un passo a ogni fotogramma (50 o 60 al
// secondo). Ne viene il volume a gradini di quelle macchine.

// Dove sta una nota, per ogni chip e voce (lo decide il processore: MONO, LAYER, VOICE)
struct NotePlan
{
    int note = 60;
    bool gate = false, retrigger = false;
};

template <size_t voices, size_t chips = 8>
using NotePlans = std::array<std::array<NotePlan, voices>, chips>;

// L'inviluppo software: attack, decay, sustain, release in fotogrammi; livello 0…1
struct PlayerEnvelope
{
    enum class Stage { off, attack, decay, sustain, release };

    Stage stage = Stage::off;
    float level = 0.0f;
    bool gate = false;

    // Una nota nuova (o ripartita): dall'attack, da zero (un attack di zero fotogrammi parte già al massimo)
    void start (int attackFrames)
    {
        stage = Stage::attack;
        level = attackFrames <= 0 ? 1.0f : 0.0f;

        if (level >= 1.0f)
            stage = Stage::decay;
    }

    void release()
    {
        if (stage != Stage::off)
            stage = Stage::release;
    }

    // Un fotogramma
    void step (int attackFrames, int decayFrames, float sustain, int releaseFrames)
    {
        switch (stage)
        {
            case Stage::attack:
                level = attackFrames <= 0 ? 1.0f : std::min (1.0f, level + 1.0f / (float) attackFrames);

                if (level >= 1.0f)
                    stage = Stage::decay;
                break;

            case Stage::decay:
                level = decayFrames <= 0 ? sustain : std::max (sustain, level - (1.0f - sustain) / (float) decayFrames);

                if (level <= sustain)
                    stage = Stage::sustain;
                break;

            case Stage::release:
                level = releaseFrames <= 0 ? 0.0f : std::max (0.0f, level - 1.0f / (float) releaseFrames);

                if (level <= 0.0f)
                    stage = Stage::off;
                break;

            case Stage::sustain:
                level = sustain;
                break;

            case Stage::off:
                break;
        }
    }
};
