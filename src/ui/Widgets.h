#pragma once

#include "ImplantLook.h"

#include <juce_audio_processors/juce_audio_processors.h>

// I comandi della macchina. Ognuno è legato a una manopola della DAW (automazione, salvataggio) e ha il suo menu
// col tasto destro (valore di serie, acceso/spento), perché ogni comando deve stare anche nel tasto destro.
namespace ImplantWidgets
{
    // Una manopola con il nome sotto e il valore sotto il nome
    class Knob final : public juce::Component
    {
    public:
        Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& label, float radius, bool showValue = true);

        void paint (juce::Graphics&) override;
        void resized() override;

        // La misura giusta intorno al centro della manopola
        void placeAt (juce::Point<float> centre);

        // Il testo del valore, se quello della manopola della DAW non basta (es. il cutoff in Hz secondo il modello)
        void setValueText (std::function<juce::String (double)> text) { dial.textFromValueFunction = std::move (text); repaint(); }

    private:
        class Dial final : public juce::Slider
        {
        public:
            explicit Dial (Knob& ownerToUse) : owner (ownerToUse) {}
            void mouseDown (const juce::MouseEvent&) override;
            Knob& owner;
        };

        juce::AudioProcessorValueTreeState& state;
        juce::String id, label;
        float radius;
        bool showValue;
        Dial dial { *this };
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

        friend class Dial;
        void showMenu();
    };

    // Un fader verticale con la lettera sotto e il valore
    class Fader final : public juce::Component
    {
    public:
        Fader (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& label, const juce::String& shortValueOf = {});

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        class Track final : public juce::Slider
        {
        public:
            explicit Track (Fader& ownerToUse) : owner (ownerToUse) {}
            void mouseDown (const juce::MouseEvent&) override;
            Fader& owner;
        };

        juce::AudioProcessorValueTreeState& state;
        juce::String id, label;
        Track track { *this };
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

        friend class Track;
        void showMenu();
    };

    // Un tasto retroilluminato col suo LED: una scritta o il disegno di una forma d'onda
    class LedButton final : public juce::Button
    {
    public:
        enum class Glyph { none, triangle, sawtooth, pulse, noise };

        LedButton (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& label, Glyph = Glyph::none);

        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        juce::String label;
        Glyph glyph;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
    };

    // Un LED da solo: chiede a level() quanto è acceso (0…1) e si ridisegna solo se cambia. Il colore è uno di
    // ImplantColours (segue la skin)
    class Light final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Light (const juce::Colour& colour, std::function<float()> level, const juce::String& label = {}, bool labelBelow = false);

        void paint (juce::Graphics&) override;
        void refresh();

        std::function<void()> onClick;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        const juce::Colour* colour;
        std::function<float()> level;
        juce::String label;
        bool labelBelow;
        float shown = -1.0f;
    };
}
