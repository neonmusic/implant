#pragma once

#include "../chips/sid/SidBank.h"
#include "../patch/Patchbay.h"

#include <juce_audio_processors/juce_audio_processors.h>

// Le manopole di IMPLANT che la DAW vede (automazione, salvataggio):
// - per ognuna delle tre voci del SID: accesa, forme d'onda, larghezza dell'impulso, trasposizione, fine, ADSR
//   (i 16 valori del chip, con i loro tempi), sync, ring, nel filtro, segue la tastiera;
// - come suonano le note (MONO, LAYER, VOICE) e quanti chip;
// - il chip: modello, clock, cutoff, risonanza, modi del filtro, volume, voce 3 spenta, Authentic ADSR, Hard restart;
// - per Paula (Fase 4): per ognuno dei quattro canali acceso, la forma (di fabbrica o il campione caricato),
//   trasposizione, fine, volume (0…64), l'inviluppo software e se segue la tastiera; per tutto il chip la macchina
//   (A500 / A1200), PAL / NTSC, il filtro LED, la larghezza dello stereo;
// - il chip nel cassettino (SID, AY, Paula o POKEY) e, per l'AY: per ognuna delle tre voci accesa, quadra, rumore, buzz,
//   trasposizione, fine, volume, l'inviluppo software (attack, decay, sustain, release) e se segue la tastiera; per
//   tutto il chip modello, clock della macchina, periodo del rumore, forma e ottava del buzz, fotogrammi al secondo;
// - per POKEY: per ognuna delle quattro voci accesa, la distorsione, trasposizione, fine, volume (0…15), l'inviluppo
//   software e se segue la tastiera; per tutto il chip come si usano i canali (LAYOUT), PAL / NTSC, 64 o 15 kHz, il
//   rumore a 9 bit, lo spostamento del filtro;
// - il plugin: Safe Output, pitch bend;
// - le manopole dei moduli della patchbay.
namespace ImplantParams
{
    inline juce::String voiceId (int voice, const char* name) { return "v" + juce::String (voice + 1) + "_" + name; }

    // Le voci dell'AY (Fase 3): "ay1_volume"
    inline juce::String ayVoiceId (int voice, const char* name) { return "ay" + juce::String (voice + 1) + "_" + name; }

    // I canali di Paula (Fase 4): "pa1_volume"
    inline juce::String paulaVoiceId (int voice, const char* name) { return "pa" + juce::String (voice + 1) + "_" + name; }

    // Le voci di POKEY: "pk1_volume"
    inline juce::String pokeyVoiceId (int voice, const char* name) { return "pk" + juce::String (voice + 1) + "_" + name; }

    // Le 16 forme dell'inviluppo dell'AY (registro 13: CONT, ATT, ALT, HOLD)
    inline const juce::StringArray& ayShapes()
    {
        static const juce::StringArray shapes { "0 Fall, then off", "1 Fall, then off", "2 Fall, then off", "3 Fall, then off",
                                                "4 Rise, then off", "5 Rise, then off", "6 Rise, then off", "7 Rise, then off",
                                                "8 Saw down", "9 Fall, then off", "10 Triangle (down first)", "11 Fall, then hold high",
                                                "12 Saw up", "13 Rise, then hold high", "14 Triangle (up first)", "15 Rise, then off" };
        return shapes;
    }

    // "patch_filter_cutoff": dal nome del modulo e della manopola
    inline juce::String patchId (const Patch::Module& module, int param)
    {
        return ("patch_" + juce::String (module.name()) + "_" + juce::String (module.param (param).name)).toLowerCase().replace (" ", "_");
    }

    inline const juce::StringArray& attackTimes()
    {
        static const juce::StringArray times { "2 ms", "8 ms", "16 ms", "24 ms", "38 ms", "56 ms", "68 ms", "80 ms",
                                               "100 ms", "250 ms", "500 ms", "800 ms", "1 s", "3 s", "5 s", "8 s" };
        return times;
    }

    inline const juce::StringArray& decayTimes() // decay e release: tre volte l'attack
    {
        static const juce::StringArray times { "6 ms", "24 ms", "48 ms", "72 ms", "114 ms", "168 ms", "204 ms", "240 ms",
                                               "300 ms", "750 ms", "1.5 s", "2.4 s", "3 s", "9 s", "15 s", "24 s" };
        return times;
    }

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout (const Patchbay& patch);
}
