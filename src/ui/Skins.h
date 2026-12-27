#pragma once

#include "ImplantLook.h"

// Le skin di IMPLANT: la stessa macchina con colori e metalli diversi (proposte il 26/12, Franco: "mettile tutte con
// scelta"). Si sceglie dal tasto destro ("Skin"). È una preferenza di chi suona, come il tema di un programma: vale per
// tutte le finestre di IMPLANT e si ritrova riaprendo (salvata in ~/.config/IMPLANT/skin.txt o simile).
namespace ImplantSkins
{
    struct Skin
    {
        const char* name;
        const char* description;
        juce::uint32 background, raised, line, lineSoft, text, textDim;
        juce::uint32 accent, accentLight, accentDark, second;
        juce::uint32 faceTop, faceMiddle, faceBottom, veil, glow;
        juce::uint32 meterLow, meterMiddle, meterHigh, scopeTrace, scopeTrail;
        float brushed, sectionShade;
    };

    const std::vector<Skin>& all();
    int current();

    // Mette i colori della skin (e, se remember, la salva come preferenza); chi ascolta changes() si ridisegna
    void apply (int index, bool remember = true);
    void loadSaved(); // una volta, all'apertura della prima finestra

    juce::ChangeBroadcaster& changes();
}
