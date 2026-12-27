#pragma once

#include "PaulaSamples.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <map>
#include <optional>

// I preset di IMPLANT.
// - Un preset è un suono intero per un chip (SID, AY o Paula): il chip nel cassettino, tutte le sue manopole, come
//   suonano le note (MONO, LAYER, VOICE, quanti chip), le manopole della patchbay e i suoi cavi; per Paula anche i
//   campioni dei quattro canali. Tiene solo le manopole diverse da Init: le altre tornano come in Init.
// - Restano come sono, perché sono di chi suona e non del suono: Safe Output, il pitch bend, Hard restart (cambia il
//   ritardo che la DAW compensa), la skin, la misura della finestra.
// - Di fabbrica: scritti nel codice, quindi dentro il plugin (funzionano in ogni DAW). Anche la DAW li vede, come
//   lista dei "programmi" (il primo è Init).
// - "Mine": quelli salvati da chi suona, un file .implant per preset nella cartella dell'utente
//   (~/.config/IMPLANT/Presets su Linux, AppData\Roaming\IMPLANT\Presets su Windows), comune a tutte le DAW.
//   Export / Import: lo stesso file, da portare su un altro computer.
// - Generate: un suono nuovo per il chip nel cassettino, sempre dentro misure musicali.
namespace ImplantPresets
{
    using Values = std::map<juce::String, float>; // valori veri (non 0…1): 3 st, 400 ms, la scelta numero 2

    struct Cable
    {
        int fromModule = 0, fromPort = 0, toModule = 0, toPort = 0;
        bool operator== (const Cable& o) const
        {
            return fromModule == o.fromModule && fromPort == o.fromPort && toModule == o.toModule && toPort == o.toPort;
        }
    };

    enum class Source { init, factory, mine, generated };

    struct Preset
    {
        juce::String name, chip = "SID", category, description; // chip: "SID", "AY", "Paula"
        Source source = Source::factory;
        Values values;
        std::vector<Cable> cables;
        std::vector<std::pair<int, PaulaSamples::Sample>> samples; // Paula: (canale, campione)
        juce::File file;                                           // solo per "Mine"
    };

    const juce::StringArray& chips();      // SID, AY, Paula, POKEY
    const juce::StringArray& categories(); // Lead, Bass, Pad, Keys & Arps, Drums, FX

    // Le manopole che un preset non tocca
    bool isPlayerSetting (const juce::String& id);

    // Init per un chip: tutte le manopole come di serie, quel chip nel cassettino
    Preset init (const juce::String& chip);

    // Quelli di fabbrica, in ordine: SID, AY, Paula; dentro ogni chip le categorie nell'ordine di categories()
    const std::vector<Preset>& factory();

    // Generate: un suono nuovo per quel chip; category vuota = una categoria a caso
    Preset generate (const juce::String& chip, const juce::String& category, juce::Random&);

    // Il chip del parametro "chip" (0, 1, 2) e al contrario
    juce::String chipName (int family);
    int chipIndex (const juce::String& chip);

    // --- File (Mine, Export, Import) ---
    juce::File folder();
    juce::String extension(); // ".implant"
    juce::ValueTree toTree (const Preset&);
    std::optional<Preset> fromTree (const juce::ValueTree&);
    std::optional<Preset> loadFile (const juce::File&);
    bool saveFile (const Preset&, const juce::File&);
    std::vector<Preset> loadMine();                       // in ordine di nome
    juce::File saveMine (const Preset&);                  // il file scritto (vuoto se non è riuscito); stesso nome: lo rimpiazza
    juce::File fileFor (const juce::String& name);        // dove andrebbe un preset con quel nome

    // I campioni di Paula dentro un albero (per i preset e per lo stato del plugin)
    juce::ValueTree samplesToTree (const std::vector<std::pair<int, PaulaSamples::Sample>>&);
    std::vector<std::pair<int, PaulaSamples::Sample>> samplesFromTree (const juce::ValueTree&);
}
