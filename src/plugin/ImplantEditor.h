#pragma once

#include "../ui/ChipBay.h"
#include "../ui/PatchPanel.h"
#include "../ui/PlayerPanel.h"
#include "../ui/Sections.h"
#include "../ui/Skins.h"
#include "ImplantProcessor.h"

// La finestra di IMPLANT: la macchina del disegno di prova 2 (approvato il 25/12).
// In alto la barra come Aether (logo, nome, patch, modello e clock del chip, Authentic ADSR, Safe Output); sotto il
// pannello di metallo: a sinistra le tre voci (i tre canali dell'AY, le quattro schede dei canali di Paula o delle voci
// di POKEY), al centro il cassettino del chip, lo schermo, il filtro del chip (o il pannello dell'AY, di Paula, di
// POKEY), lo scope e la spugna coi
// chip; a destra la patchbay.
// Tutto è disegnato su una pagina di 1360 × 860 che si ingrandisce e si rimpicciolisce intera (come Aether).
// Tasto destro ovunque: il menu di quello che c'è sotto, e la misura della finestra.
class ImplantEditor final : public juce::AudioProcessorEditor,
                            private juce::Timer,
                            private juce::ChangeListener
{
public:
    explicit ImplantEditor (ImplantProcessor&);
    ~ImplantEditor() override;

    void resized() override;

    // Aggiorna subito misuratori, scope e LED (lo fa il timer; serve a chi fotografa la finestra)
    void refreshNow() { timerCallback(); }

    // Per chi registra un giro della finestra (tools/EditorTour): gli stessi comandi del cassettino e dei due tasti
    void insertChip (ImplantUi::ChipKind kind) { bay.insert (kind); }
    void toggleDrawer() { bay.toggleDrawer(); }
    void showPlayerPage (bool player) { pageTabs.setPlayer (player); }

    static constexpr int pageWidth = 1360, pageHeight = 860;

private:
    class Header;
    class Faceplate;

    ImplantProcessor& processor;
    ImplantLook look;
    juce::Component page;
    std::unique_ptr<Faceplate> faceplate;
    std::unique_ptr<Header> header;
    juce::OwnedArray<ImplantUi::VoiceStrip> voices;
    juce::OwnedArray<ImplantUi::AyVoiceStrip> ayVoices;
    juce::OwnedArray<ImplantUi::PaulaChannel> paulaChannels;
    juce::OwnedArray<ImplantUi::PokeyVoice> pokeyVoices;
    ImplantUi::ChipOverlay overlay;
    ImplantUi::ChipBay bay;
    ImplantUi::ChipTray tray;
    ImplantUi::Lcd lcd;
    ImplantUi::ChipFilter chipFilter;
    ImplantUi::AyPanel ayPanel { processor };
    ImplantUi::PaulaPanel paulaPanel { processor };
    ImplantUi::PokeyPanel pokeyPanel { processor };
    using Family = ImplantProcessor::Family;
    Family shownFamily = Family::sid;
    ImplantUi::Scope scope;
    ImplantUi::PatchPanel patchPanel;
    ImplantUi::PlayerPanel playerPanel { processor };
    ImplantUi::PageTabs pageTabs;
    ImplantWidgets::Light chipLight, gateLight, lfoLight, safeLight;
    juce::TooltipWindow tooltips { this, 600 };

    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void addCommonItems (juce::PopupMenu&);
    void resetToInit();

    // I preset: il menu (dal riquadro della patch e, come sottomenu, dal tasto destro ovunque), le frecce, Generate
    // (category vuota: la stessa del preset di adesso; "any": una a caso), salvare, esportare, importare
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Random generateRandom;
    void addPresetItems (juce::PopupMenu&);
    void showPresetMenu (juce::Component* target);
    void stepPreset (int direction);
    void generate (const juce::String& category);
    void savePreset();
    void saveAs (ImplantPresets::Preset);
    void exportPreset();
    void importPreset();
    void showChip (Family);
    juce::Point<int> fitToScreen() const;
};
