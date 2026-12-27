#pragma once

#include "../plugin/ImplantProcessor.h"
#include "Widgets.h"

namespace ImplantUi
{
    // La pagina PLAYER, nella sezione di destra al posto della patchbay: i trucchi da player del chip nel cassettino.
    // Sopra quelli di tutto il chip (arpeggio, vibrato, glide; col SID il filter sweep), sotto una riga per voce
    // (vibrato, slide, colpo di rumore; col SID il PWM) col tasto ARP. Tasto destro: tutto, più "Reset the player tricks".
    class PlayerPanel final : public juce::Component
    {
    public:
        using Family = ImplantProcessor::Family;

        explicit PlayerPanel (ImplantProcessor&);

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

        // Il chip nel cassettino: si vedono le sue voci e le sue manopole
        void showFamily (Family);

        std::function<void (juce::PopupMenu&)> addCommonItems;

        // Tutte le manopole dei trucchi di un chip (per Reset e per i test)
        static juce::StringArray parameterIds (Family);

    private:
        struct Row
        {
            juce::OwnedArray<ImplantWidgets::Knob> knobs;
            std::unique_ptr<ImplantWidgets::LedButton> arp;
        };

        ImplantProcessor& processor;
        Family shown = Family::sid;
        juce::OwnedArray<ImplantWidgets::Knob> chipKnobs, sweepKnobs;
        static constexpr int families = 4;
        std::array<std::array<Row, 4>, families> rows; // per chip (SID, AY, Paula, POKEY), per voce

        static constexpr float rowTop = 196.0f, rowHeight = 136.0f;
        int voiceCount() const { return shown == Family::paula || shown == Family::pokey ? 4 : 3; }
        void resetAll();
    };

    // Le due linguette in alto nella sezione di destra: PATCHBAY e PLAYER
    class PageTabs final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        PageTabs();
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

        bool showsPlayer() const { return player; }
        void setPlayer (bool);
        std::function<void (bool)> onChange;

    private:
        bool player = false;
        static constexpr float split = 150.0f; // dove finisce il tasto PATCHBAY
        juce::Rectangle<float> tabArea (bool playerTab) const;
    };
}
