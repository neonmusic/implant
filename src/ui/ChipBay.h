#pragma once

#include "../plugin/ImplantProcessor.h"
#include "ImplantLook.h"

#include <optional>

// Il cassettino del chip, la spugna coi chip di scorta e lo strato dove il chip vola da uno all'altra.
// L'animazione dell'inserimento (circa un secondo e mezzo):
//   il cassetto si apre → la levetta dello zoccolo si alza → il chip vecchio si solleva e sparisce (torna nella
//   spugna) → il nuovo vola fin sopra lo zoccolo (dalla spugna, o da dove l'hai lasciato trascinandolo) → scende
//   e si siede: in quel momento il suono cambia chip (SID, AY, Paula o POKEY) e modello → la levetta si chiude, le fibre si accendono.
//   Il cassetto resta aperto (il chip si vede); se era chiuso, si richiude.
// Un clic sul frontale (o sulla fessura) apre e chiude il cassetto; il tasto destro ha tutti i comandi.
namespace ImplantUi
{
    // I chip che si possono avere in mano: i due SID, i due AY, Paula e POKEY
    enum class ChipKind { sid8580, sid6581, ay8910, ym2149, paula, pokey };

    juce::String chipName (ChipKind);
    juce::String chipSub (ChipKind);
    int chipPins (ChipKind);                 // piedini per lato: SID 14, AY 20, Paula 24, POKEY 20
    bool isAy (ChipKind);
    bool isPaula (ChipKind);
    bool isPokey (ChipKind);
    ChipKind kindIn (ImplantProcessor&);     // quello che dicono le manopole (chip, modello)

    // Sopra tutta la pagina: il chip che si trascina o che vola. Non prende i clic
    class ChipOverlay final : public juce::Component, private juce::Timer
    {
    public:
        ChipOverlay();

        void startDrag (ChipKind, juce::Point<float> at);
        void moveDrag (juce::Point<float> at);
        void endDrag();

        // Un volo da un punto all'altro (coordinate della pagina, centro del chip); done alla fine
        void fly (ChipKind, juce::Point<float> from, juce::Point<float> to, double ms, std::function<void()> done);

        std::optional<ChipKind> inHand() const { return shownModel; } // il chip che si vede volare o trascinare

        void paint (juce::Graphics&) override;

    private:
        std::optional<ChipKind> shownModel;
        juce::Point<float> position, flightFrom, flightTo;
        double flightStart = 0.0, flightLength = 0.0;
        std::function<void()> flightDone;
        float scale = 1.12f;

        void timerCallback() override;
    };

    class ChipBay final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        ChipBay (ImplantProcessor&, ChipOverlay&);

        // Dove sta un chip nella spugna (pagina): lo dice la spugna
        std::function<juce::Point<float> (ChipKind)> trayPositionOf;
        std::function<void()> onChange; // la spugna e il LED si ridisegnano

        void insert (ChipKind, std::optional<juce::Point<float>> fromPage = std::nullopt);
        void toggleDrawer();
        bool isBusy() const { return ! steps.empty(); }
        ChipKind seated() const { return seatedModel; }
        bool hasChip() const { return chipIn; }
        float chipLight() const { return chipIn ? 1.0f : 0.0f; }
        bool isOpen() const { return open > 0.5f; }

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        struct Step
        {
            double ms;
            std::function<void()> start;
            std::function<void (float)> update; // 0…1, già addolcito
            std::function<void()> end;
        };

        ImplantProcessor& processor;
        ChipOverlay& overlay;
        std::vector<Step> steps;
        double stepStart = 0.0;
        bool stepStarted = false;

        float open = 1.0f;     // il cassetto: 0 chiuso, 1 aperto (di serie aperto: il chip si vede)
        float lever = 0.0f;    // la levetta: 0 chiusa, 1 alzata
        float lift = 0.0f;     // il chip sollevato sopra lo zoccolo
        float fade = 1.0f;     // il chip vecchio che sparisce
        float glow = 0.0f;     // le fibre accese all'innesto
        bool chipIn = true;
        ChipKind seatedModel = ChipKind::sid8580;

        void run (std::vector<Step>);
        void timerCallback() override;
        juce::Point<float> socketCentre() const; // nella pagina
        juce::Rectangle<float> frontArea() const;
        void showMenu();
    };

    // La spugna antistatica coi chip di scorta. Si trascina un chip nel cassetto (o si sceglie col tasto destro)
    class ChipTray final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        ChipTray (ChipBay&, ChipOverlay&);

        juce::Point<float> chipCentre (ChipKind) const; // nella pagina

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        ChipBay& bay;
        ChipOverlay& overlay;
        std::optional<ChipKind> pressed;
        bool dragging = false;
        juce::Image foam;

        juce::Rectangle<float> slot (int index) const;
        std::optional<ChipKind> modelAt (juce::Point<float>) const;
    };
}
