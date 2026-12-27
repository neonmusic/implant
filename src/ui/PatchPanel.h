#pragma once

#include "../plugin/ImplantProcessor.h"
#include "Widgets.h"

#include <optional>

// La patchbay disegnata, stile Neutron: in alto le manopole dei moduli, sotto le prese raggruppate per modulo
// (uscite con l'etichetta chiara, ingressi con quella scura) e i cavi di gomma che pendono.
// - Si trascina da una presa a un'altra per collegare. Da una presa che ha già un cavo lo si stacca e lo si porta
//   altrove; lasciato nel vuoto, il cavo si toglie.
// - I colori: magenta l'audio, viola la modulazione, lilla chiaro quello che va all'uscita.
// - Tasto destro su una presa: collegala a…, stacca; su un cavo: staccalo; nel vuoto: togli tutti i cavi.
namespace ImplantUi
{
    class PatchPanel final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit PatchPanel (ImplantProcessor&);

        // Dove sta una presa (coordinate del pannello), per i LED vicini
        juce::Point<float> jackPosition (int module, int port, bool output) const;

        std::function<void (juce::PopupMenu&)> addCommonItems; // la misura della finestra, ecc.

        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;

    private:
        struct JackSpot
        {
            int module, port;
            bool output;
            juce::Point<float> centre;
            juce::String label, group; // group: il nome del modulo sopra la prima presa del gruppo
        };

        ImplantProcessor& processor;
        juce::OwnedArray<ImplantWidgets::Knob> knobs;
        std::vector<JackSpot> jacks;
        std::vector<std::pair<juce::Rectangle<float>, juce::String>> groups; // i riquadri delle manopole
        std::vector<juce::Point<float>> separatorAt; // le righe verticali tra due moduli sulla stessa riga

        // Il cavo in mano: parte da fixed e finisce sotto il mouse
        std::optional<JackSpot> fixed;
        juce::Point<float> hand;
        const JackSpot* hovered = nullptr;

        const JackSpot* jackAt (juce::Point<float>) const;
        const JackSpot* findJack (int module, int port, bool output) const;
        juce::Colour cableColour (const Patchbay::Cable&) const;
        static juce::Path cablePath (juce::Point<float> a, juce::Point<float> b);
        std::optional<Patchbay::Cable> cableAt (juce::Point<float>) const;
        void drawCable (juce::Graphics&, juce::Point<float> a, juce::Point<float> b, juce::Colour) const;
        void drawJack (juce::Graphics&, const JackSpot&) const;
        void showJackMenu (const JackSpot&);
        void showMenu (juce::Point<float>);
        juce::String nameOf (const JackSpot&) const;
    };
}
