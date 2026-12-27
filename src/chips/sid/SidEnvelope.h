#pragma once

#include <cstdint>

// L'inviluppo ADSR di una voce del SID, scritto da zero seguendo il comportamento documentato del chip.
// - Un livello a 8 bit (0…255) che sale e scende di un passo alla volta.
// - Un contatore a 15 bit conta i cicli del chip; quando arriva al periodo della fase (attack, decay o release)
//   riparte da zero e il livello fa un passo. I periodi danno i tempi del datasheet: attack da 2 ms a 8 s.
// - Attack sale dritto fino a 255; decay e release scendono a curva: sotto certe soglie servono 2, 4, 8, 16, 30
//   giri del contatore per un passo. Per questo durano circa tre volte l'attack con lo stesso valore.
// - Sustain: 16 livelli (valore × 17). Decay si ferma lì; se il sustain sale dopo, il livello non risale.
// - Il "bug dell'ADSR": il contatore confronta solo l'uguaglianza. Se il nuovo periodo è più corto di dove il
//   contatore è arrivato, deve fare tutto il giro (fino a 32768 cicli, circa 33 ms) prima del passo. È il suono
//   del C64 vero, con le note che a volte partono in ritardo.
// - Il giro da 0 a 255: un gate aperto e chiuso prima del primo passo dell'attack lascia il livello a zero ma non
//   fermo; il primo passo del release lo fa scendere sotto zero, cioè a 255, e poi riscende. Un colpo a volume
//   pieno: è il chip vero. La protezione dell'ascoltatore sta fuori dal chip (Safe Output), non qui.
// - Un attack che riparte col livello già a 255 (gate chiuso e riaperto subito, col sustain al massimo): il livello
//   gira a 0 e lì si ferma, muto finché il gate non si richiude e riapre. Verificato sul chip vero (ENV3). È il motivo
//   per cui i programmi del C64 fanno l'hard restart.
// Authentic ADSR (acceso di serie) tiene tutti e tre; spento, il contatore riparte a ogni cambio, niente giri, e un
// attack che trova il livello già a 255 passa al decay.
// Nessuna allocazione: si può usare nel thread audio.
class SidEnvelope
{
public:
    enum class Stage : uint8_t { attack, decaySustain, release };

    // Cicli per un passo, per ognuno dei 16 valori (gli stessi per attack, decay e release)
    static constexpr uint16_t ratePeriods[16] { 9, 32, 63, 95, 149, 220, 267, 313, 392, 977, 1954, 3126, 3907, 11720, 19532, 31251 };

    // Registri del chip: attack nei 4 bit alti e decay nei bassi; sustain nei 4 bit alti e release nei bassi
    void setAttackDecay (uint8_t value) noexcept    { attack = value >> 4; decay = value & 0x0f; updatePeriod(); }
    void setSustainRelease (uint8_t value) noexcept { sustain = value >> 4; release = value & 0x0f; updatePeriod(); }

    // Authentic ADSR: il bug del contatore e il giro da 0 a 255, come nel chip vero (acceso di serie)
    void setAuthentic (bool on) noexcept { authentic = on; }

    void setGate (bool on) noexcept
    {
        if (on == gate)
            return;

        gate = on;

        if (gate)
        {
            stage = Stage::attack;
            holdAtZero = false;
        }
        else
        {
            stage = Stage::release;
        }

        updatePeriod();
    }

    void reset() noexcept
    {
        level = 0;
        rateCounter = 0;
        curveCounter = 0;
        curvePeriod = 1;
        holdAtZero = true;
        gate = false;
        stage = Stage::release;
        updatePeriod();
    }

    // Un ciclo del chip
    void clock() noexcept
    {
        rateCounter = (rateCounter + 1) & 0x7fff;

        if (rateCounter == period)
            step();
    }

    // Tanti cicli in un colpo, con lo stesso risultato di uno alla volta
    void clock (uint32_t cycles) noexcept
    {
        while (cycles > 0)
        {
            // Quanti cicli mancano al prossimo passo (se il contatore ha superato il periodo, fa il giro)
            const uint32_t toStep = rateCounter < period ? period - rateCounter : 0x8000u - rateCounter + period;

            if (cycles < toStep)
            {
                rateCounter = (uint16_t) ((rateCounter + cycles) & 0x7fff);
                return;
            }

            cycles -= toStep;
            rateCounter = period;
            step();
        }
    }

    uint8_t output() const noexcept { return level; }
    Stage getStage() const noexcept { return stage; }
    uint8_t sustainLevel() const noexcept { return (uint8_t) (sustain * 0x11); }

private:
    uint16_t rateCounter = 0;
    uint16_t period = ratePeriods[0];
    uint8_t level = 0;
    uint8_t curveCounter = 0, curvePeriod = 1;
    uint8_t attack = 0, decay = 0, sustain = 0, release = 0;
    Stage stage = Stage::release;
    bool gate = false, holdAtZero = true, authentic = true;

    void updatePeriod() noexcept
    {
        const auto value = stage == Stage::attack ? attack : (stage == Stage::decaySustain ? decay : release);
        period = ratePeriods[value];

        // Senza il bug: il contatore riparte, così il primo passo arriva sempre in tempo
        if (! authentic && rateCounter >= period)
            rateCounter = 0;
    }

    // Il contatore ha raggiunto il periodo
    void step() noexcept
    {
        rateCounter = 0;

        // Attack è dritto; decay e release aspettano qualche giro in più quando il livello è basso
        if (stage != Stage::attack && ++curveCounter < curvePeriod)
            return;

        curveCounter = 0;

        if (holdAtZero)
            return;

        switch (stage)
        {
            case Stage::attack:
                // Già in cima: nel chip vero gira a 0 (e si ferma lì); senza Authentic ADSR passa al decay
                if (level == 0xff && ! authentic)
                {
                    stage = Stage::decaySustain;
                    updatePeriod();
                    return;
                }

                ++level;

                if (level == 0xff)
                {
                    stage = Stage::decaySustain;
                    updatePeriod();
                }
                break;

            case Stage::decaySustain:
                if (level != sustainLevel())
                    --level;
                break;

            case Stage::release:
                // Da zero, non fermo: nel chip vero il livello gira a 255
                if (level != 0 || authentic)
                    --level;
                break;
        }

        // Le soglie della curva: più il livello è basso, più giri servono per un passo
        switch (level)
        {
            case 0xff: curvePeriod = 1;  break;
            case 0x5d: curvePeriod = 2;  break;
            case 0x36: curvePeriod = 4;  break;
            case 0x1a: curvePeriod = 8;  break;
            case 0x0e: curvePeriod = 16; break;
            case 0x06: curvePeriod = 30; break;
            case 0x00: curvePeriod = 1; holdAtZero = true; break;
            default: break;
        }
    }
};
