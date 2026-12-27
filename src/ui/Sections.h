#pragma once

#include "../plugin/ImplantProcessor.h"
#include "Widgets.h"

// Le sezioni della macchina (posizioni in coordinate della pagina di 1360 × 860, come nel disegno di prova 2).
namespace ImplantUi
{
    // Una voce del SID, come un canale: tasti delle forme d'onda, PW / TUNE / FINE, lo schermo dell'inviluppo,
    // i fader ADSR, SYNC / RING / FILTER / KEYS, il misuratore a LED
    class VoiceStrip final : public juce::Component
    {
    public:
        VoiceStrip (ImplantProcessor&, int voice);

        void paint (juce::Graphics&) override;
        void refresh(); // dal timer della finestra: misuratore e schermo

    private:
        ImplantProcessor& processor;
        int voice;
        juce::OwnedArray<ImplantWidgets::LedButton> buttons;
        juce::OwnedArray<ImplantWidgets::Knob> knobs;
        juce::OwnedArray<ImplantWidgets::Fader> faders;
        ImplantWidgets::Light onLight;
        float meter = 0.0f;
        int shownEnvelope = -1, shownMeter = -1;

        bool isOn() const;
        int envelopeKey() const;
    };

    // Un canale dell'AY (A, B, C), come un canale: TONE / NOISE / BUZZ, VOLUME / TUNE / FINE, lo schermo dell'inviluppo
    // software (a gradini: un passo per fotogramma), i fader ADSR, KEYS, il misuratore a LED
    class AyVoiceStrip final : public juce::Component
    {
    public:
        AyVoiceStrip (ImplantProcessor&, int voice);

        void paint (juce::Graphics&) override;
        void refresh();

    private:
        ImplantProcessor& processor;
        int voice;
        juce::OwnedArray<ImplantWidgets::LedButton> buttons;
        juce::OwnedArray<ImplantWidgets::Knob> knobs;
        juce::OwnedArray<ImplantWidgets::Fader> faders;
        ImplantWidgets::Light onLight;
        float meter = 0.0f;
        int shownMeter = -1;
        juce::String shownEnvelope;

        bool isOn() const;
        juce::String envelopeKey() const;
    };

    // Il pannello del chip AY (al posto del filtro del SID, che l'AY non ha): il rumore, il buzz (forma disegnata,
    // ottava), i fotogrammi del player
    class AyPanel final : public juce::Component
    {
    public:
        explicit AyPanel (ImplantProcessor&);
        void paint (juce::Graphics&) override;
        void refresh();

    private:
        ImplantProcessor& processor;
        ImplantWidgets::Knob noise, octave, shape;
        ImplantWidgets::LedButton frames;
        int shownShape = -1;
    };

    // Un canale di Paula, come una scheda (quattro, due per riga): lo schermo della forma (quella di fabbrica o il campione
    // caricato, col suo loop; un clic apre il menu delle forme e "Load sample…", e un WAV ci si può trascinare sopra),
    // VOLUME / TUNE / FINE, i fader ADSR, KEYS, l'inviluppo software a gradini, il misuratore
    class PaulaChannel final : public juce::Component, public juce::FileDragAndDropTarget
    {
    public:
        PaulaChannel (ImplantProcessor&, int channel);

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void refresh();

        bool isInterestedInFileDrag (const juce::StringArray&) override;
        void fileDragEnter (const juce::StringArray&, int, int) override { dropping = true; repaint(); }
        void fileDragExit (const juce::StringArray&) override { dropping = false; repaint(); }
        void filesDropped (const juce::StringArray&, int, int) override;

        std::function<void (juce::PopupMenu&)> addCommonItems; // Reset, Skin, misura della finestra

    private:
        ImplantProcessor& processor;
        int channel;
        juce::OwnedArray<ImplantWidgets::LedButton> buttons;
        juce::OwnedArray<ImplantWidgets::Knob> knobs;
        juce::OwnedArray<ImplantWidgets::Fader> faders;
        ImplantWidgets::Light onLight;
        std::unique_ptr<juce::FileChooser> chooser;
        float meter = 0.0f;
        int shownMeter = -1, shownVersion = -1;
        juce::String shownKey;
        PaulaSamples::Sample sample; // la copia del campione caricato, per disegnarlo
        bool dropping = false;

        juce::String id (const char* name) const { return ImplantParams::paulaVoiceId (channel, name); }
        bool isOn() const;
        int wave() const;
        juce::String key() const;
        juce::Rectangle<float> waveScreen() const { return { 10.0f, 36.0f, 216.0f, 56.0f }; }
        void showMenu (bool everything);
        void chooseFile (bool dither);
        void load (const juce::File&, bool dither);
        void setWave (int);
        void drawWave (juce::Graphics&, juce::Rectangle<float>, bool on);
    };

    // Il pannello di Paula (al posto del filtro del SID: Paula non ne ha, i filtri stanno sulla scheda dell'Amiga): il
    // filtro LED con la luce dell'alimentazione che si accende con lui, la larghezza dello stereo, la chip RAM usata
    class PaulaPanel final : public juce::Component
    {
    public:
        explicit PaulaPanel (ImplantProcessor&);
        void paint (juce::Graphics&) override;
        void refresh();

    private:
        ImplantProcessor& processor;
        ImplantWidgets::LedButton ledFilter;
        ImplantWidgets::Knob width;
        juce::String shown;
        std::array<int, PaulaSamples::userSlots> versions { -1, -1, -1, -1 };
        std::array<size_t, PaulaSamples::userSlots> sizes {};
        juce::String key();
    };

    // Una voce di POKEY, come una scheda (quattro, due per riga, come Paula): lo schermo della distorsione (la sequenza
    // che esce davvero dal chip; un clic apre il menu), quali canali usa nel LAYOUT di adesso, VOLUME / TUNE / FINE,
    // i fader ADSR, KEYS, l'inviluppo software a gradini, il misuratore. Una voce che il layout non usa si spegne
    class PokeyVoice final : public juce::Component
    {
    public:
        PokeyVoice (ImplantProcessor&, int voice);

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void refresh();

        std::function<void (juce::PopupMenu&)> addCommonItems;

        // Quali canali usa una voce in un layout ("CH 1+2  16-BIT"); vuoto: nessuno
        static juce::String channelsOf (int layout, int voice);

    private:
        ImplantProcessor& processor;
        int voice;
        juce::OwnedArray<ImplantWidgets::LedButton> buttons;
        juce::OwnedArray<ImplantWidgets::Knob> knobs;
        juce::OwnedArray<ImplantWidgets::Fader> faders;
        ImplantWidgets::Light onLight;
        float meter = 0.0f;
        int shownMeter = -1;
        juce::String shownKey;

        juce::String id (const char* name) const { return ImplantParams::pokeyVoiceId (voice, name); }
        bool isOn() const;
        bool inLayout() const;
        int distortion() const;
        juce::String key() const;
        juce::Rectangle<float> screen() const { return { 10.0f, 36.0f, 216.0f, 56.0f }; }
        void showMenu (bool everything);
        void drawPattern (juce::Graphics&, juce::Rectangle<float>, bool on);
    };

    // Il pannello di POKEY (al posto del filtro del SID: POKEY ha il suo filtro passa-alto, dentro i LAYOUT): come si
    // usano i quattro canali (LAYOUT, quattro tasti, e la mappa dei canali), il rumore a 9 bit, lo spostamento del filtro
    class PokeyPanel final : public juce::Component
    {
    public:
        explicit PokeyPanel (ImplantProcessor&);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void refresh();

        std::function<void (juce::PopupMenu&)> addCommonItems;

    private:
        ImplantProcessor& processor;
        ImplantWidgets::LedButton poly9;
        ImplantWidgets::Knob shift;
        juce::String shown;

        static juce::Rectangle<float> layoutButton (int layout) { return { 16.0f, 50.0f + (float) layout * 29.0f, 160.0f, 25.0f }; }
        int layout() const;
        void setLayout (int);
    };

    // Lo schermo a caratteri: il chip, il clock, quanto suonano le tre voci
    class Lcd final : public juce::Component
    {
    public:
        explicit Lcd (ImplantProcessor&);
        void paint (juce::Graphics&) override;
        void refresh();

    private:
        ImplantProcessor& processor;
        std::array<float, 4> levels {};
        juce::String shown;
        juce::String line2() const;
    };

    // Lo scope di Chip mix: vetro curvo, righe, la traccia viola con le scie
    class Scope final : public juce::Component
    {
    public:
        explicit Scope (ImplantProcessor&);
        void paint (juce::Graphics&) override;
        void refresh();

    private:
        ImplantProcessor& processor;
        std::array<juce::Path, 4> traces; // [0] la più recente
        int lastWrite = -1;
    };

    // Il filtro del chip: CUTOFF, RESONANCE, VOLUME, i modi, la voce 3 spenta, le voci che ci passano
    class ChipFilter final : public juce::Component
    {
    public:
        explicit ChipFilter (ImplantProcessor&);
        void paint (juce::Graphics&) override;
        void refresh();

    private:
        ImplantProcessor& processor;
        ImplantWidgets::Knob cutoff, resonance, volume;
        juce::OwnedArray<ImplantWidgets::LedButton> buttons;
        juce::OwnedArray<ImplantWidgets::Light> voicesIn;
    };
}
