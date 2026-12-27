#pragma once

#include "../SafeOutput.h"
#include "../chips/sid/SidBank.h"
#include "../patch/Patchbay.h"
#include "AyPlayer.h"
#include "PaulaPlayer.h"
#include "PokeyPlayer.h"
#include "ImplantParams.h"
#include "ImplantPresets.h"
#include "TrickParams.h"

// IMPLANT come plugin strumento: il MIDI comanda i chip (scrivendo i loro registri, come un programma del C64),
// i chip suonano, la patchbay lavora intorno, Safe Output protegge all'uscita.
// Tre modi (Fase 2):
// - MONO: una nota alla volta sul primo chip, le tre voci a strati (l'ultima nota premuta vince; una nota nuova
//   riparte col gate, come nei programmi del C64).
// - LAYER: ogni nota prende un chip intero, con le tre voci a strati (4 chip = 4 note).
// - VOICE: ogni nota prende una voce (4 chip = 12 note), con le impostazioni della sua colonna (Voice 1, 2, 3);
//   si usano solo le voci accese che seguono la tastiera.
// Nota nuova: al posto libero da più tempo (le code finiscono in pace); tutti occupati: si ruba il più vecchio.
// Il chip nel cassettino (Fasi 3, 4 e 5): SID, AY, Paula o POKEY. Le note si assegnano allo stesso modo (Paula ha 4 voci
// per chip: in VOICE 4 chip = 16 note; POKEY 4, 2 o 3 secondo il suo LAYOUT); l'AY lo suona AyPlayer (volume a ogni
// fotogramma, buzz), Paula PaulaPlayer (campioni, volume a ogni fotogramma), POKEY PokeyPlayer, il SID i registri qui sotto.
// La patchbay è una sola per tutte le note: Keys dà il gate (un tasto giù), l'ultima nota e la sua velocity.
// Il ritardo dei chip (16 campioni) si dice alla DAW; la tastiera della patchbay è ritardata uguale.
// Hard restart (acceso di serie, 2026-12-26): come i programmi musicali del C64. Le note suonano 40 ms (due fotogrammi)
// dopo essere arrivate; appena una nota arriva si sa già quale voce la suonerà, e su quella voce si chiude il gate e
// si mette l'ADSR a zero. In 40 ms il contatore dell'inviluppo fa il suo giro (il bug dell'ADSR del chip vero) e torna
// piccolo: la nota parte puntuale. Il chip non si tocca: sono solo scritture dei registri. I 40 ms si dicono alla DAW
// (che li compensa); suonando dal vivo si sentono.
class ImplantProcessor final : public juce::AudioProcessor,
                               private juce::AsyncUpdater
{
public:
    ImplantProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "IMPLANT"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // I programmi della DAW: Init e i preset di fabbrica (quelli di chi suona stanno nel menu della finestra)
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Dalla finestra (thread della finestra): i cavi
    Patchbay& getPatch() { return patch; }

    // Per la finestra: scritti dal thread audio a ogni blocco, letti dalla finestra
    std::array<std::atomic<float>, 4> voicePeak {};   // il picco di Voice 1-4 nel blocco (la 4 solo con Paula)
    std::atomic<bool> gateLight { false };            // un tasto è giù
    std::atomic<float> lfoLight { 0.0f };             // l'uscita dell'LFO della patchbay (-1…1)
    std::atomic<bool> safeLight { false };            // Safe Output sta abbassando
    static constexpr int scopeSize = 8192;
    std::array<std::atomic<float>, scopeSize> scope {}; // Chip mix, a giro
    std::atomic<int> scopeWrite { 0 };

    // La misura della finestra (salvata con lo stato)
    juce::Point<int> editorSize;
    bool showsPlayerPage = false; // la sezione di destra della finestra mostra PLAYER invece della patchbay

    enum class PlayMode { mono, layer, voice };
    enum class Family { sid, ay, paula, pokey };

    // Per i test e la finestra: i posti delle note (LAYER: uno per chip; VOICE: chip × voci del chip + voce)
    int slotNote (int slot) const { return slots[(size_t) slot].note; }
    bool slotGate (int slot) const { return slots[(size_t) slot].gate; }
    PlayMode getPlayMode() const { return playMode; }
    // Le uscite dei chip che suonano (SID, AY o Paula), dell'ultimo blocco
    const RetroChip& getChips() const;
    Family getFamily() const { return family; }
    bool playsAy() const { return family == Family::ay; }
    bool playsPaula() const { return family == Family::paula; }
    bool playsPokey() const { return family == Family::pokey; }
    const AyPlayer& getAyPlayer() const { return ayPlayer; }
    const PaulaPlayer& getPaulaPlayer() const { return paulaPlayer; }
    const PokeyPlayer& getPokeyPlayer() const { return pokeyPlayer; }

    // Paula: il campione di ogni canale (A-D). Dal thread della finestra; il thread audio lo copia nella chip RAM al
    // blocco dopo. Si salva con lo stato (già a 8 bit, come sta nella chip RAM)
    bool loadPaulaSample (int slot, const juce::File&, bool dither);
    void setPaulaSample (int slot, PaulaSamples::Sample);
    juce::String paulaSampleName (int slot) const;
    PaulaSamples::Sample paulaSample (int slot) const;              // una copia (per disegnarlo)
    int paulaSampleVersion (int slot) const { return sampleVersions[(size_t) slot].load(); } // cambia a ogni campione nuovo

    // I preset (thread della finestra). applyPreset porta tutto il suono a quello del preset (le manopole che non dice
    // tornano come in Init); capturePreset fotografa il suono di adesso; presetEdited: qualcosa è cambiato dopo
    void applyPreset (const ImplantPresets::Preset&);
    ImplantPresets::Preset capturePreset (const juce::String& name, const juce::String& category) const;
    const ImplantPresets::Preset& loadedPreset() const { return loaded; }
    bool presetEdited() const;
    int presetVersion() const { return presetVersions.load(); } // cambia a ogni preset caricato

private:
    SidBank chip;
    Patchbay patch;

public:
    juce::AudioProcessorValueTreeState parameters;

private:
    AyPlayer ayPlayer { parameters };
    PaulaPlayer paulaPlayer { parameters };
    PokeyPlayer pokeyPlayer { parameters };
    Family family = Family::sid;
    int pokeyVoices = 3; // le voci per chip del layout di POKEY (cambiarle chiude le note, come cambiare modo)
    juce::int64 nextFrame = 0; // il prossimo fotogramma del player (AY, Paula o POKEY)

    // I campioni di Paula in arrivo dalla finestra (sotto il lucchetto; il thread audio lo prova soltanto)
    juce::SpinLock sampleLock;
    std::array<PaulaSamples::Sample, PaulaSamples::userSlots> paulaSamples;
    std::array<bool, PaulaSamples::userSlots> sampleDirty {};
    std::array<std::atomic<int>, PaulaSamples::userSlots> sampleVersions {};
    SafeOutput safeOutput;
    int maximumBlock = 512;

    // La tastiera
    std::array<int, 16> heldNotes {};
    int numHeld = 0;
    int currentNote = 60;
    float velocity = 0.0f, bend = 0.0f; // bend in semitoni
    bool gateOpen = false, retrigger = false;

    // I posti per le note: LAYER usa uno per chip (i primi), VOICE uno per voce (chip × voci del chip + voce)
    struct Slot
    {
        int note = 60;
        bool gate = false, retrigger = false;
        uint32_t age = 0; // più è basso, più è vecchio
    };

    using Slots = std::array<Slot, SidBank::maxChips * PaulaBank::voices>;
    Slots slots {};
    uint32_t ageCounter = 0;
    PlayMode playMode = PlayMode::layer;
    int chipCount = 4;

    // Hard restart: le note in arrivo aspettano qui il loro momento (campione assoluto); le voci in hard restart fino a
    // quando. Tutto a misura fissa: niente memoria presa nel thread audio
    struct Pending
    {
        juce::int64 time = 0;
        juce::MidiMessage message;
    };

    static constexpr int queueSize = 1024;
    std::array<Pending, queueSize> queue {};
    int queueStart = 0, queueCount = 0;
    std::array<std::array<juce::int64, 3>, SidBank::maxChips> restartUntil {};
    juce::int64 now = 0;  // il campione assoluto dove sta il chip
    juce::int64 restartedUpTo = -1; // gli arrivi fino a qui hanno già fatto il loro hard restart
    int lookahead = 0;    // i campioni di anticipo (40 ms con Hard restart, 0 senza)
    double rate = 48000.0;

    // I trucchi da player del SID (vibrato, arpeggio, slide, PWM, filter sweep...): un passo a ogni fotogramma
    TrickParams sidTrickKnobs;
    PlayerTricks sidTricks;
    double sidFramesPerSecond() const { return *clock > 0.5f ? 60.0 : 50.0; }

    // I registri già scritti di ogni chip, per scrivere solo quelli che cambiano
    std::array<std::array<int, 0x19>, SidBank::maxChips> written {};

    ChipDsp::LatencyDelay keyDelay[3];
    std::vector<float> keyLeft, keyRight;

    struct VoiceParams
    {
        std::atomic<float>* on; std::atomic<float>* triangle; std::atomic<float>* sawtooth; std::atomic<float>* pulse;
        std::atomic<float>* noise; std::atomic<float>* pulseWidth; std::atomic<float>* transpose; std::atomic<float>* fine;
        std::atomic<float>* attack; std::atomic<float>* decay; std::atomic<float>* sustain; std::atomic<float>* release;
        std::atomic<float>* sync; std::atomic<float>* ring; std::atomic<float>* filter; std::atomic<float>* keys;
    };

    VoiceParams voiceParams[3] {};
    std::atomic<float>* model = nullptr; std::atomic<float>* clock = nullptr; std::atomic<float>* cutoff = nullptr;
    std::atomic<float>* resonance = nullptr; std::atomic<float>* lowpass = nullptr; std::atomic<float>* bandpass = nullptr;
    std::atomic<float>* highpass = nullptr; std::atomic<float>* volume = nullptr; std::atomic<float>* voice3Off = nullptr;
    std::atomic<float>* authenticAdsr = nullptr; std::atomic<float>* safe = nullptr; std::atomic<float>* bendRange = nullptr;
    std::atomic<float>* playModeParam = nullptr; std::atomic<float>* chipsParam = nullptr; std::atomic<float>* hardRestart = nullptr;
    std::atomic<float>* chipFamily = nullptr;
    std::vector<std::pair<std::atomic<float>*, std::pair<int, int>>> patchParams; // valore, (modulo, manopola)

    void writeRegister (int chipIndex, int address, int value);
    void updateChip();
    void takeModeChanges();
    bool slotUsable (int slot) const;
    int slotCount() const;
    int allocate (Slots&, uint32_t& counter, int note) const; // il posto per la nota (-1: nessuno)
    void release (Slots&, uint32_t& counter, int note) const;
    void releaseAll();
    void startHardRestart (int note);
    void handleMidi (const juce::MidiMessage& message);
    void renderChip (int start, int count);
    RetroChip& activeChips() { return const_cast<RetroChip&> (getChips()); }
    Family familyFromParam() const;
    int voicesPerChip() const { return family == Family::paula ? PaulaBank::voices : (family == Family::pokey ? pokeyVoices : 3); }
    void takeSamples(); // i campioni arrivati dalla finestra, nella chip RAM

    template <size_t voices>
    NotePlans<voices> makePlans() const; // dove sta ogni nota, per ogni chip e voce

    // Il preset caricato (per il nome, le frecce, e per vedere se è stato cambiato); un programma chiesto dalla DAW
    // fuori dal thread della finestra aspetta qui
    ImplantPresets::Preset loaded = ImplantPresets::init ("SID");
    std::atomic<int> presetVersions { 0 };
    std::atomic<int> pendingProgram { -1 };
    juce::String loadedSamples; // i nomi dei campioni del preset caricato
    static juce::String samplesSignature (const ImplantPresets::Preset&);
    juce::String currentSamplesSignature() const;
    void handleAsyncUpdate() override;
};
