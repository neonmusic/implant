#include "ImplantPresets.h"

namespace ImplantPresets
{
    const juce::StringArray& chips()
    {
        static const juce::StringArray names { "SID", "AY", "Paula", "POKEY" };
        return names;
    }

    const juce::StringArray& categories()
    {
        static const juce::StringArray names { "Lead", "Bass", "Pad", "Keys & Plucks", "Drums", "FX" };
        return names;
    }

    bool isPlayerSetting (const juce::String& id)
    {
        return id == "safe_output" || id == "bend_range" || id == "hard_restart";
    }

    juce::String chipName (int family) { return chips()[juce::jlimit (0, chips().size() - 1, family)]; }
    int chipIndex (const juce::String& chip) { return juce::jmax (0, chips().indexOf (chip)); }

    Preset init (const juce::String& chip)
    {
        Preset preset;
        preset.name = "Init";
        preset.chip = chip;
        preset.source = Source::init;
        preset.description = "Every knob as it starts";

        if (chipIndex (chip) != 0)
            preset.values["chip"] = (float) chipIndex (chip);

        return preset;
    }

    // ---------------- File ----------------

    juce::File folder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("IMPLANT").getChildFile ("Presets");
    }

    juce::String extension() { return ".implant"; }

    juce::ValueTree samplesToTree (const std::vector<std::pair<int, PaulaSamples::Sample>>& samples)
    {
        juce::ValueTree tree ("PaulaSamples");

        for (const auto& [slot, sample] : samples)
        {
            if (sample.data.empty())
                continue;

            juce::ValueTree item ("Sample");
            item.setProperty ("slot", slot, nullptr);
            item.setProperty ("name", sample.name, nullptr);
            item.setProperty ("loopStart", (int) sample.loopStart, nullptr);
            item.setProperty ("loopBytes", (int) sample.loopBytes, nullptr);
            item.setProperty ("dithered", sample.dithered, nullptr);
            item.setProperty ("data", juce::MemoryBlock (sample.data.data(), sample.data.size()).toBase64Encoding(), nullptr);
            tree.appendChild (item, nullptr);
        }

        return tree;
    }

    std::vector<std::pair<int, PaulaSamples::Sample>> samplesFromTree (const juce::ValueTree& tree)
    {
        std::vector<std::pair<int, PaulaSamples::Sample>> samples;

        for (const auto& item : tree)
        {
            const auto slot = (int) item.getProperty ("slot", -1);

            if (slot < 0 || slot >= PaulaSamples::userSlots)
                continue;

            PaulaSamples::Sample sample;
            juce::MemoryBlock bytesIn;
            bytesIn.fromBase64Encoding (item.getProperty ("data").toString());
            const auto bytes = std::min (bytesIn.getSize(), (size_t) PaulaSamples::maxUserBytes) & ~(size_t) 1;
            const auto* begin = static_cast<const int8_t*> (bytesIn.getData());
            sample.data.assign (begin, begin + bytes);
            sample.name = item.getProperty ("name").toString();
            sample.loopStart = (uint32_t) (int) item.getProperty ("loopStart", 0);
            sample.loopBytes = (uint32_t) (int) item.getProperty ("loopBytes", 0);
            sample.dithered = item.getProperty ("dithered", false);

            // Un loop che esce dal campione non vale
            if (sample.loopStart + sample.loopBytes > sample.data.size())
                sample.loopStart = sample.loopBytes = 0;

            if (! sample.data.empty())
                samples.push_back ({ slot, std::move (sample) });
        }

        return samples;
    }

    juce::ValueTree toTree (const Preset& preset)
    {
        juce::ValueTree tree ("ImplantPreset");
        tree.setProperty ("version", 1, nullptr);
        tree.setProperty ("name", preset.name, nullptr);
        tree.setProperty ("chip", preset.chip, nullptr);
        tree.setProperty ("category", preset.category, nullptr);
        tree.setProperty ("description", preset.description, nullptr);

        juce::ValueTree values ("Values");

        for (const auto& [id, value] : preset.values)
            values.setProperty (id, value, nullptr);

        tree.appendChild (values, nullptr);

        juce::ValueTree cables ("Cables");

        for (const auto& c : preset.cables)
        {
            juce::ValueTree cable ("Cable");
            cable.setProperty ("fromModule", c.fromModule, nullptr);
            cable.setProperty ("fromPort", c.fromPort, nullptr);
            cable.setProperty ("toModule", c.toModule, nullptr);
            cable.setProperty ("toPort", c.toPort, nullptr);
            cables.appendChild (cable, nullptr);
        }

        tree.appendChild (cables, nullptr);

        if (! preset.samples.empty())
            tree.appendChild (samplesToTree (preset.samples), nullptr);

        return tree;
    }

    std::optional<Preset> fromTree (const juce::ValueTree& tree)
    {
        if (! tree.hasType ("ImplantPreset") || tree.getProperty ("name").toString().isEmpty())
            return std::nullopt;

        Preset preset;
        preset.source = Source::mine;
        preset.name = tree.getProperty ("name").toString();
        preset.chip = chips()[chipIndex (tree.getProperty ("chip", "SID").toString())];
        preset.category = tree.getProperty ("category").toString();
        preset.description = tree.getProperty ("description").toString();

        const auto values = tree.getChildWithName ("Values");

        for (int i = 0; i < values.getNumProperties(); ++i)
        {
            const auto id = values.getPropertyName (i);
            preset.values[id.toString()] = (float) values.getProperty (id);
        }

        for (const auto& c : tree.getChildWithName ("Cables"))
            preset.cables.push_back ({ (int) c.getProperty ("fromModule"), (int) c.getProperty ("fromPort"),
                                       (int) c.getProperty ("toModule"), (int) c.getProperty ("toPort") });

        preset.samples = samplesFromTree (tree.getChildWithName ("PaulaSamples"));
        return preset;
    }

    std::optional<Preset> loadFile (const juce::File& file)
    {
        const auto xml = juce::XmlDocument::parse (file);

        if (xml == nullptr)
            return std::nullopt;

        auto preset = fromTree (juce::ValueTree::fromXml (*xml));

        if (preset)
            preset->file = file;

        return preset;
    }

    bool saveFile (const Preset& preset, const juce::File& file)
    {
        const auto xml = toTree (preset).createXml();
        return xml != nullptr && file.getParentDirectory().createDirectory() && xml->writeTo (file);
    }

    juce::File fileFor (const juce::String& name)
    {
        return folder().getChildFile (juce::File::createLegalFileName (name.trim()) + extension());
    }

    std::vector<Preset> loadMine()
    {
        std::vector<Preset> list;

        for (const auto& file : folder().findChildFiles (juce::File::findFiles, false, "*" + extension()))
            if (auto preset = loadFile (file))
                list.push_back (std::move (*preset));

        std::sort (list.begin(), list.end(), [] (const Preset& a, const Preset& b) { return a.name.compareNatural (b.name) < 0; });
        return list;
    }

    juce::File saveMine (const Preset& preset)
    {
        const auto file = fileFor (preset.name);
        return saveFile (preset, file) ? file : juce::File();
    }
}
