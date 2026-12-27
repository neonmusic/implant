// Registra un giro della finestra del plugin, fotogramma per fotogramma, senza aprire una DAW: per i video.
// Il plugin suona davvero (scope, misuratori e LED si muovono), le animazioni del cassettino girano col loro tempo.
// Uso: EditorTour <giro.txt> <cartella> [larghezza altezza]
//   → <cartella>/f00000.jpg … e times.txt (numero del fotogramma e secondi), da montare con uno script.
// Il giro: una riga per comando, "<secondi> <comando> …" (# per i commenti):
//   set <parametro> <valore>            ramp <parametro> <da> <a> <secondi>   (rampn: da e a fra 0 e 1)
//   insert sid8580|sid6581|ay8910|ym2149|paula|pokey      drawer (apre o chiude)
//   player on|off                       skin <numero>
//   connect <modulo> <presa> <modulo> <presa>              cables off
//   preset <nome>                       generate <chip> <categoria>
//   seq <passo in secondi> <note…>      (in giro; "-" pausa; "seq off" ferma)
//   area <x> <y> <larghezza> <altezza> <scala>   (cosa si fotografa, in punti della pagina 1360 × 860; di serie tutta)
//   end
// I comandi a tempi negativi preparano la scena: il giro gira già, ma i fotogrammi si salvano da 0 secondi.

#include "../src/plugin/ImplantEditor.h"

#include <map>

namespace
{
    struct Command
    {
        double at = 0.0;
        juce::StringArray words;
    };

    struct Ramp
    {
        juce::String id;
        float from = 0.0f, to = 0.0f;
        double start = 0.0, length = 1.0;
        bool normalised = false;
    };

    void set (ImplantProcessor& plugin, const juce::String& id, float plain)
    {
        if (auto* param = plugin.parameters.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (plain));
        else
            std::cerr << "Manca il parametro " << id << "\n";
    }

    std::optional<ImplantUi::ChipKind> kindNamed (const juce::String& name)
    {
        using K = ImplantUi::ChipKind;
        static const std::map<juce::String, K> kinds { { "sid8580", K::sid8580 }, { "sid6581", K::sid6581 }, { "ay8910", K::ay8910 },
                                                       { "ym2149", K::ym2149 }, { "paula", K::paula }, { "pokey", K::pokey } };
        if (const auto found = kinds.find (name); found != kinds.end())
            return found->second;

        return std::nullopt;
    }
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;

    if (argc < 3)
    {
        std::cerr << "Uso: EditorTour <giro.txt> <cartella> [larghezza altezza]\n";
        return 2;
    }

    std::vector<Command> script;

    for (auto line : juce::StringArray::fromLines (juce::File (argv[1]).loadFileAsString()))
    {
        line = line.upToFirstOccurrenceOf ("#", false, false).trim();

        if (line.isEmpty())
            continue;

        auto words = juce::StringArray::fromTokens (line, " ", "\"");
        words.removeEmptyStrings();
        script.push_back ({ words[0].getDoubleValue(), juce::StringArray (words.begin() + 1, words.size() - 1) });
    }

    std::stable_sort (script.begin(), script.end(), [] (const Command& a, const Command& b) { return a.at < b.at; });

    const juce::File folder (argv[2]);
    folder.createDirectory();

    for (const auto& old : folder.findChildFiles (juce::File::findFiles, false, "f*.jpg"))
        old.deleteFile();

    constexpr double rate = 48000.0;
    constexpr int block = 256;
    ImplantProcessor plugin;
    plugin.prepareToPlay (rate, block);

    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditor());
    auto* implant = dynamic_cast<ImplantEditor*> (editor.get());
    editor->setSize (argc >= 5 ? juce::String (argv[3]).getIntValue() : ImplantEditor::pageWidth,
                     argc >= 5 ? juce::String (argv[4]).getIntValue() : ImplantEditor::pageHeight);

    // I fotogrammi si salvano su più thread: fotografare è veloce, scrivere il JPEG no
    juce::ThreadPool writers (6);
    juce::String times;
    std::vector<Ramp> ramps;
    juce::StringArray sequence;
    double step = 0.125, sequenceStart = 0.0;
    int lastNote = -1, lastStep = -1;
    size_t next = 0;
    int64_t samplesDone = 0;
    double end = script.empty() ? 5.0 : script.back().at;
    juce::AudioBuffer<float> audio (2, block);
    juce::Random random (2026);
    juce::Rectangle<int> area;
    float areaScale = 1.0f;

    const auto first = script.empty() ? 0.0 : std::min (0.0, script.front().at);
    const auto start = juce::Time::getMillisecondCounterHiRes();
    int frame = 0;

    for (;;)
    {
        const auto now = (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0 + first;

        // I comandi arrivati
        for (; next < script.size() && script[next].at <= now; ++next)
        {
            const auto& w = script[next].words;
            const auto& what = w[0];

            if (what == "set")
                set (plugin, w[1], (float) w[2].getDoubleValue());
            else if (what == "ramp" || what == "rampn")
                ramps.push_back ({ w[1], (float) w[2].getDoubleValue(), (float) w[3].getDoubleValue(), now, std::max (0.01, w[4].getDoubleValue()),
                                   what == "rampn" });
            else if (what == "insert" && implant != nullptr)
            {
                if (const auto kind = kindNamed (w[1]))
                    implant->insertChip (*kind);
            }
            else if (what == "drawer" && implant != nullptr)
                implant->toggleDrawer();
            else if (what == "player" && implant != nullptr)
                implant->showPlayerPage (w[1] == "on");
            else if (what == "skin")
                ImplantSkins::apply (w[1].getIntValue(), false);
            else if (what == "connect")
                plugin.getPatch().connect ({ w[1].getIntValue(), w[2].getIntValue() }, { w[3].getIntValue(), w[4].getIntValue() });
            else if (what == "cables")
                plugin.getPatch().clearCables();
            else if (what == "preset")
            {
                const auto name = w.joinIntoString (" ", 1);

                // Lo stesso nome su più chip: il primo (SID, AY, POKEY, Paula nell'ordine dei preset)
                for (const auto& preset : ImplantPresets::factory())
                    if (preset.name == name)
                    {
                        plugin.applyPreset (preset);
                        break;
                    }
            }
            else if (what == "generate")
                plugin.applyPreset (ImplantPresets::generate (w[1], w[2], random));
            else if (what == "seq")
            {
                sequence = juce::StringArray (w.begin() + 2, w.size() - 2);
                step = w[1].getDoubleValue();
                sequenceStart = now;
                lastStep = -1;

                if (w[1] == "off")
                    sequence.clear();
            }
            else if (what == "area")
            {
                area = { w[1].getIntValue(), w[2].getIntValue(), w[3].getIntValue(), w[4].getIntValue() };
                areaScale = (float) w[5].getDoubleValue();
            }
            else if (what == "end")
                end = script[next].at;
        }

        // Le manopole che girano piano
        for (auto r = ramps.begin(); r != ramps.end();)
        {
            const auto t = juce::jlimit (0.0, 1.0, (now - r->start) / r->length);
            const auto value = r->from + (r->to - r->from) * (float) t;

            if (! r->normalised)
                set (plugin, r->id, value);
            else if (auto* param = plugin.parameters.getParameter (r->id))
                param->setValueNotifyingHost (value);

            r = t >= 1.0 ? ramps.erase (r) : r + 1;
        }

        // Il suono fino ad adesso, con le note della sequenza
        const auto samplesDue = (int64_t) ((now - first) * rate);

        while (samplesDone + block <= samplesDue)
        {
            juce::MidiBuffer midi;
            const auto blockTime = (double) samplesDone / rate + first;

            if (sequence.isEmpty() && lastNote >= 0)
            {
                midi.addEvent (juce::MidiMessage::noteOff (1, lastNote), 0);
                lastNote = -1;
            }
            else if (! sequence.isEmpty() && blockTime >= sequenceStart)
            {
                const auto index = (int) ((blockTime - sequenceStart) / step);

                if (index != lastStep)
                {
                    lastStep = index;

                    if (lastNote >= 0)
                        midi.addEvent (juce::MidiMessage::noteOff (1, lastNote), 0);

                    const auto& note = sequence[index % sequence.size()];
                    lastNote = note == "-" ? -1 : note.getIntValue();

                    if (lastNote >= 0)
                        midi.addEvent (juce::MidiMessage::noteOn (1, lastNote, (juce::uint8) 110), 1);
                }
            }

            audio.clear();
            plugin.processBlock (audio, midi);
            samplesDone += block;
        }

        // Timer e animazioni, poi la foto
        juce::MessageManager::getInstance()->runDispatchLoopUntil (1);

        if (implant != nullptr)
            implant->refreshNow();

        if (now < 0.0)
            continue;

        // La pagina è disegnata in scala dentro la finestra: l'area si porta nella misura della finestra
        const auto pageScale = (float) editor->getWidth() / (float) ImplantEditor::pageWidth;
        const auto grab = area.isEmpty() ? editor->getLocalBounds() : (area.toFloat() * pageScale).getSmallestIntegerContainer();
        const auto image = editor->createComponentSnapshot (grab, true, area.isEmpty() ? 1.0f : areaScale / pageScale);
        const auto file = folder.getChildFile ("f" + juce::String (frame).paddedLeft ('0', 5) + ".jpg");
        writers.addJob ([image, file]
        {
            juce::FileOutputStream stream (file);
            juce::JPEGImageFormat jpeg;
            jpeg.setQuality (0.93f);
            jpeg.writeImageToStream (image, stream);
        });

        times << frame++ << " " << juce::String (now, 4) << "\n";

        if (now >= end)
            break;
    }

    // Si aspetta che tutti i JPEG siano scritti
    while (writers.getNumJobs() > 0)
        juce::Thread::sleep (20);

    folder.getChildFile ("times.txt").replaceWithText (times);
    editor = nullptr;
    return 0;
}
