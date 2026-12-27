// I preset: quelli di fabbrica sono 160 (40 per chip, ogni categoria piena), ogni manopola che dicono esiste ed è nei
// suoi limiti, ognuno suona (né muto né oltre il tetto); salvati e ricaricati tornano uguali (anche i campioni di
// Paula); toccare una manopola li segna come cambiati; la DAW li vede come programmi; Generate fa suoni che suonano.
// Per ascoltarli: test-wav/preset-<chip>-<categoria>.wav, i preset della categoria uno dopo l'altro.

#include "../src/plugin/ImplantProcessor.h"
#include "TestAudio.h"
#include "TestCheck.h"

namespace
{
    static constexpr double rate = TestAudio::sampleRate;
    static constexpr int block = 256;

    struct Played
    {
        std::vector<float> left, right;
        float peak = 0.0f;
        double rms = 0.0;
    };

    // Una frase per categoria: (secondo, nota, durata)
    struct Note { double at; int note; double length; };

    std::vector<Note> phraseFor (const juce::String& category)
    {
        if (category == "Lead")  return { { 0.0, 72, 0.35 }, { 0.4, 76, 0.35 }, { 0.8, 79, 0.35 }, { 1.2, 84, 0.9 } };
        if (category == "Bass")  return { { 0.0, 48, 0.3 }, { 0.4, 48, 0.15 }, { 0.6, 55, 0.3 }, { 1.0, 51, 0.3 }, { 1.4, 53, 0.6 } };
        if (category == "Pad")   return { { 0.0, 60, 2.2 }, { 0.0, 64, 2.2 }, { 0.0, 67, 2.2 } };
        if (category == "Keys & Plucks")
            return { { 0.0, 60, 0.3 }, { 0.25, 64, 0.3 }, { 0.5, 67, 0.3 }, { 0.75, 72, 0.3 }, { 1.0, 67, 0.3 }, { 1.25, 64, 0.8 } };
        if (category == "Drums") return { { 0.0, 60, 0.1 }, { 0.3, 60, 0.1 }, { 0.6, 60, 0.1 }, { 0.75, 60, 0.1 }, { 0.9, 60, 0.1 } };
        return { { 0.0, 60, 2.0 } };
    }

    Played play (ImplantProcessor& plugin, const juce::String& category, double seconds = 3.0)
    {
        plugin.prepareToPlay (rate, block);
        const auto phrase = phraseFor (category);
        Played out;
        juce::AudioBuffer<float> buffer (2, block);
        double sum = 0.0;
        const auto blocks = (int) (seconds * rate / block);

        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer midi;
            const auto start = (juce::int64) b * block;

            for (const auto& n : phrase)
            {
                const auto on = (juce::int64) (n.at * rate), off = (juce::int64) ((n.at + n.length) * rate);

                if (on >= start && on < start + block)
                    midi.addEvent (juce::MidiMessage::noteOn (1, n.note, (juce::uint8) 100), (int) (on - start));

                if (off >= start && off < start + block)
                    midi.addEvent (juce::MidiMessage::noteOff (1, n.note), (int) (off - start));
            }

            buffer.clear();
            plugin.processBlock (buffer, midi);

            for (int s = 0; s < block; ++s)
            {
                const auto l = buffer.getSample (0, s), r = buffer.getSample (1, s);
                out.left.push_back (l);
                out.right.push_back (r);
                out.peak = std::max ({ out.peak, std::abs (l), std::abs (r) });
                sum += (double) l * l + (double) r * r;
            }
        }

        out.rms = std::sqrt (sum / (2.0 * (double) out.left.size()));
        return out;
    }

    bool parametersMatch (ImplantProcessor& a, ImplantProcessor& b)
    {
        for (auto* p : a.getParameters())
            if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (p))
                if (auto* other = b.parameters.getParameter (param->getParameterID()))
                    if (std::abs (param->getValue() - other->getValue()) > 1.0e-4f)
                        return false;

        return true;
    }
}

void runPresetTests()
{
    std::cout << "\nPreset\n";
    juce::ScopedJuceInitialiser_GUI messages; // i preset si cambiano dal thread della finestra
    using namespace ImplantPresets;

    const auto started = juce::Time::getMillisecondCounterHiRes();
    const auto& all = factory();
    const auto took = juce::Time::getMillisecondCounterHiRes() - started;
    std::cout << "        i preset di fabbrica si preparano in " << juce::roundToInt (took) << " ms (campioni di Paula compresi)\n";
    check (took < 1500.0, "i preset di fabbrica si preparano in fretta (meno di 1,5 s all'apertura del plugin)");
    check (all.size() == 160, "160 preset di fabbrica (sono " + juce::String ((int) all.size()) + ")");

    // 40 per chip, ogni categoria con almeno 6; nomi diversi dentro ogni chip
    for (const auto& chip : chips())
    {
        int count = 0, smallest = 1000;
        juce::StringArray names;

        for (const auto& category : categories())
        {
            int inCategory = 0;

            for (const auto& p : all)
                if (p.chip == chip && p.category == category)
                {
                    ++inCategory;
                    names.addIfNotAlreadyThere (p.name);
                }

            count += inCategory;
            smallest = std::min (smallest, inCategory);
        }

        check (count == 40 && smallest >= 6, chip + ": 40 preset, ogni categoria almeno 6 (" + juce::String (count) + ", la più piccola " + juce::String (smallest) + ")");
        check (names.size() == count, chip + ": i nomi sono tutti diversi");
    }

    // Ogni manopola che i preset dicono esiste ed è nei suoi limiti; i cavi si attaccano
    {
        ImplantProcessor plugin;
        juce::StringArray problems;

        for (const auto& preset : all)
        {
            for (const auto& [id, value] : preset.values)
            {
                auto* param = plugin.parameters.getParameter (id);

                if (param == nullptr)
                    problems.add (preset.name + ": " + id + " non esiste");
                else if (const auto range = param->getNormalisableRange(); value < range.start - 1.0e-4f || value > range.end + 1.0e-4f)
                    problems.add (preset.name + ": " + id + " = " + juce::String (value) + " fuori dai limiti");
                else if (isPlayerSetting (id))
                    problems.add (preset.name + ": " + id + " è di chi suona");
            }

            if (chipIndex (preset.chip) != (int) std::lround (preset.values.count ("chip") ? preset.values.at ("chip") : 0.0f))
                problems.add (preset.name + ": il chip non è quello della sua lista");

            plugin.getPatch().clearCables();

            for (const auto& c : preset.cables)
                if (! plugin.getPatch().connect ({ c.fromModule, c.fromPort }, { c.toModule, c.toPort }))
                    problems.add (preset.name + ": un cavo non si attacca");
        }

        for (const auto& problem : problems)
            std::cout << "        " << problem << "\n";

        check (problems.isEmpty(), "le manopole dei preset esistono e stanno nei limiti; i cavi si attaccano");
    }

    // Ogni preset suona: né muto né oltre il tetto. Un WAV per chip e categoria
    {
        juce::StringArray quiet, loud;
        juce::String levels;
        double quietest = 1.0, loudest = 0.0;
        juce::String quietestName, loudestName;

        for (const auto& chip : chips())
            for (const auto& category : categories())
            {
                std::vector<float> left, right;

                for (const auto& preset : all)
                {
                    if (preset.chip != chip || preset.category != category)
                        continue;

                    ImplantProcessor plugin;
                    plugin.applyPreset (preset);
                    const auto played = play (plugin, category);

                    // I colpi di batteria sono corti: per loro conta il picco
                    const auto tooQuiet = category == "Drums" ? played.peak < 0.12f : played.rms < 0.01;
                    levels << chip << "\t" << category << "\t" << preset.name << "\tRMS " << juce::String (played.rms, 3)
                           << "\tpeak " << juce::String (played.peak, 3) << "\n";

                    if (tooQuiet) quiet.add (preset.name + " (" + juce::String (played.rms, 4) + ", peak " + juce::String (played.peak, 3) + ")");
                    if (played.peak > 0.95f) loud.add (preset.name + " (" + juce::String (played.peak, 3) + ")");
                    if (played.rms < quietest) { quietest = played.rms; quietestName = chip + " " + preset.name; }
                    if (played.rms > loudest) { loudest = played.rms; loudestName = chip + " " + preset.name; }

                    left.insert (left.end(), played.left.begin(), played.left.end());
                    right.insert (right.end(), played.right.begin(), played.right.end());
                    left.insert (left.end(), (size_t) (0.4 * rate), 0.0f);
                    right.insert (right.end(), (size_t) (0.4 * rate), 0.0f);
                }

                TestAudio::writeWavStereo ("preset-" + chip.toLowerCase() + "-" + category.toLowerCase().replace (" & ", "-"), left, right);
            }

        TestAudio::folder().getChildFile ("preset-levels.txt").replaceWithText (levels);

        for (const auto& q : quiet) std::cout << "        troppo piano: " << q << "\n";
        for (const auto& l : loud) std::cout << "        troppo forte: " << l << "\n";
        std::cout << "        il più piano: " << quietestName << " (" << quietest << "), il più forte: " << loudestName << " (" << loudest << ")\n";
        check (quiet.isEmpty(), "ogni preset suona (RMS sopra 0,01; i colpi di batteria con un picco sopra 0,12)");
        check (loud.isEmpty(), "nessun preset arriva al tetto (picchi sotto 0,95)");
    }

    // Applicato: il preset è quello caricato e non risulta cambiato; una manopola toccata lo segna come cambiato
    {
        ImplantProcessor plugin;
        const auto& tom = all[30];
        plugin.applyPreset (tom);
        check (plugin.loadedPreset().name == tom.name && ! plugin.presetEdited(), "un preset applicato è quello caricato, senza asterisco");

        auto* cutoff = plugin.parameters.getParameter ("cutoff");
        cutoff->setValueNotifyingHost (cutoff->getValue() * 0.5f + 0.1f);
        check (plugin.presetEdited(), "una manopola toccata: il preset risulta cambiato");

        plugin.applyPreset (tom);
        plugin.getPatch().connect ({ Patchbay::lfo, 0 }, { Patchbay::vca, 1 });
        check (plugin.presetEdited(), "un cavo in più: il preset risulta cambiato");
    }

    // Salvato (con un campione di Paula) e ricaricato in un altro plugin: tutto uguale
    {
        ImplantProcessor first;
        const auto& strings = *std::find_if (all.begin(), all.end(), [] (const Preset& p) { return p.name == "Tracker Strings"; });
        first.applyPreset (strings);
        first.parameters.getParameter ("pa_width")->setValueNotifyingHost (0.4f);
        first.getPatch().connect ({ Patchbay::lfo, 0 }, { Patchbay::filter, 1 });
        const auto captured = first.capturePreset ("Test strings", "Pad");
        const auto file = juce::File::createTempFile (extension());
        check (saveFile (captured, file), "il preset si scrive in un file");

        const auto loaded = loadFile (file);
        file.deleteFile();
        check (loaded.has_value() && loaded->name == "Test strings" && loaded->chip == "Paula" && loaded->category == "Pad",
               "il file si rilegge con nome, chip e categoria");

        ImplantProcessor second;
        second.applyPreset (*loaded);
        check (parametersMatch (first, second), "le manopole ricaricate sono le stesse");
        check (second.getPatch().cables().size() == first.getPatch().cables().size(), "i cavi ricaricati sono gli stessi");
        check (second.paulaSample (0).data == first.paulaSample (0).data && ! second.paulaSample (0).data.empty(),
               "il campione di Paula torna identico");
        check (! second.presetEdited(), "ricaricato, non risulta cambiato");

        // Lo stato della DAW ricorda il preset caricato
        juce::MemoryBlock state;
        second.getStateInformation (state);
        ImplantProcessor third;
        third.setStateInformation (state.getData(), (int) state.getSize());
        check (third.loadedPreset().name == "Test strings" && ! third.presetEdited(), "lo stato del progetto ricorda il preset e che non è cambiato");
    }

    // La DAW: Init più i 160, coi nomi; un programma scelto si applica
    {
        ImplantProcessor plugin;
        check (plugin.getNumPrograms() == 161 && plugin.getProgramName (0) == "Init" && plugin.getProgramName (1).startsWith ("SID Lead: "),
               "la DAW vede 161 programmi: Init e i 160 di fabbrica");
        plugin.setCurrentProgram (45);
        check (plugin.getCurrentProgram() == 45 && plugin.loadedPreset().name == all[44].name, "un programma scelto dalla DAW si applica");
        plugin.setCurrentProgram (0);
        check (plugin.loadedPreset().source == Source::init && plugin.loadedPreset().chip == all[44].chip, "il programma 0 è Init (dello stesso chip)");
    }

    // Generate: 20 per chip, tutti nei limiti, tutti suonano
    {
        juce::Random random (4589);
        int silent = 0, wrong = 0;

        for (const auto& chip : chips())
            for (int i = 0; i < 20; ++i)
            {
                const auto preset = generate (chip, {}, random);
                ImplantProcessor plugin;

                for (const auto& [id, value] : preset.values)
                    if (auto* param = plugin.parameters.getParameter (id); param == nullptr || value < param->getNormalisableRange().start - 1.0e-4f
                                                                            || value > param->getNormalisableRange().end + 1.0e-4f)
                        ++wrong;

                plugin.applyPreset (preset);

                if (play (plugin, preset.category, 2.0).rms < 0.004)
                {
                    ++silent;
                    std::cout << "        muto: " << preset.chip << " " << preset.category << " " << preset.name << "\n";
                }
            }

        check (wrong == 0, "Generate: tutte le manopole nei limiti");
        check (silent == 0, "Generate: 60 suoni a caso, tutti suonano");
    }
}
