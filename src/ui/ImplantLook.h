#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// L'aspetto di IMPLANT (disegno di prova 2, approvato il 25/12): una macchina vera (metallo spazzolato, viti,
// manopole zigrinate con l'anello luminoso, fader, tasti retroilluminati, LED da 5 mm) con i colori della skin
// scelta (ImplantSkins: Aether Night, Sol Anthracite, Gunmetal, Neon Dusk, Oxblood).
namespace ImplantColours
{
    // I colori della skin scelta (ImplantSkins::apply li cambia; si usano solo nel thread della finestra)
    inline juce::Colour background  { 0xff07060b };
    inline juce::Colour panel       { 0xff0e0b16 };
    inline juce::Colour raised      { 0xff161222 };
    inline juce::Colour line        { 0xff2a2340 };
    inline juce::Colour lineSoft    { 0xff1c172b };
    inline juce::Colour text        { 0xffe4def2 };
    inline juce::Colour textDim     { 0xff8a82a0 };
    inline juce::Colour violet      { 0xffb07cff }; // l'accento: anelli delle manopole, tasti accesi, angoli, LED
    inline juce::Colour violetLight { 0xffcfa8ff }; // l'accento chiaro: i titoli
    inline juce::Colour violetDark  { 0xff6b4bd6 };
    inline juce::Colour magenta     { 0xffe07cff }; // il secondo colore: cavi audio, il LED del chip
    inline juce::Colour red         { 0xffd8343c }; // solo per gli avvisi
    inline juce::Colour redLight    { 0xffff5a60 };
    inline juce::Colour lilac       { 0xffcbbfe0 }; // le etichette chiare delle uscite

    // Il metallo del pannello, dall'alto in basso; la grana; quanto si scuriscono le sezioni; il bagliore in basso
    inline juce::Colour faceTop     { 0xff15111f };
    inline juce::Colour faceMiddle  { 0xff0f0c17 };
    inline juce::Colour faceBottom  { 0xff0b0911 };
    inline juce::Colour veil        { 0xff2a1a4a }; // il velo dietro la barra in alto
    inline juce::Colour glow        { 0x00000000 }; // il bagliore che sale dal basso (Neon Dusk)
    inline float brushedAmount = 1.0f;
    inline float sectionShade = 0.0f;

    // I misuratori (basso, medio, alto) e lo scope (traccia, scie)
    inline juce::Colour meterLow    { 0xff6b4bd6 };
    inline juce::Colour meterMiddle { 0xffb07cff };
    inline juce::Colour meterHigh   { 0xffe07cff };
    inline juce::Colour scopeTrace  { 0xffcfa8ff };
    inline juce::Colour scopeTrail  { 0xffb07cff };
}

namespace ImplantDraw
{
    juce::Font font (float size, bool bold = false);
    juce::Font mono (float size);

    // Quanto si ingrandiscono le scritte della serigrafia (text): la finestra si rimpicciolisce sugli schermi piccoli
    inline constexpr float textScale = 1.2f;

    // Testo spaziato (come la serigrafia): x è il punto di partenza, il centro o la fine secondo justification
    void text (juce::Graphics&, const juce::String&, float x, float y, float size, juce::Colour, juce::Justification = juce::Justification::centred,
               float spacing = 0.15f, bool bold = false);

    // Un pannello "HUD": filo sottile e angoli a squadra luminosi; il titolo in alto a sinistra
    void hud (juce::Graphics&, juce::Rectangle<float>, const juce::String& title = {}, juce::Colour corners = ImplantColours::violet);

    // Una vite a croce (angle in gradi)
    void screw (juce::Graphics&, float x, float y, float radius, float angle);

    // Un LED da 5 mm: cornice cromata, cupola, alone quando è acceso (level 0…1)
    void led (juce::Graphics&, float x, float y, juce::Colour, float level);

    // Un bagliore: la stessa forma, più larga e trasparente, tre volte
    void glowStroke (juce::Graphics&, const juce::Path&, juce::Colour, float thickness);

    // Un'ombra morbida sotto un cerchio o un rettangolo
    void softShadow (juce::Graphics&, juce::Rectangle<float>, float spread, float alpha = 0.7f);

    // Il metallo spazzolato del pannello (una volta sola per misura)
    juce::Image brushedMetal (int width, int height);

    // Un chip DIP visto dall'alto: corpo nero, piedini, tacca, scritta (ready = falso: spento, di una fase futura)
    void chip (juce::Graphics&, juce::Rectangle<float> body, int pinsPerSide, const juce::String& name, const juce::String& sub, bool ready = true);
}

class ImplantLook final : public juce::LookAndFeel_V4
{
public:
    ImplantLook();

    // I colori dei menu e dei suggerimenti, dalla skin
    void applySkin();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float position, float startAngle, float endAngle, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float position, float minPosition, float maxPosition,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Font getPopupMenuFont() override { return ImplantDraw::font (16.0f); }
    int getSliderThumbRadius (juce::Slider&) override { return 8; }
};
