// Prova di IMPLANT come lo vede una DAW: carica il plugin (VST3 o LV2) dal file, suona una nota, cambia una
// manopola e un cavo, salva lo stato, lo rimette in un plugin nuovo e controlla che sia uguale.
// Uso: HostCheck <percorso del .vst3 o del .lv2> [wav da scrivere]

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  OK     " : "  ERRORE ") << what << "\n";
        failures += ok ? 0 : 1;
    }

    juce::AudioBuffer<float> play (juce::AudioPluginInstance& plugin, double rate, int seconds)
    {
        juce::AudioBuffer<float> all (2, (int) rate * seconds), block (2, 512);
        juce::MidiBuffer midi;

        for (int done = 0; done < all.getNumSamples(); done += 512)
        {
            midi.clear();

            // Un evento nel blocco in cui cade il suo momento
            auto at = [&] (double when, const juce::MidiMessage& message)
            {
                const auto sample = (int) (when * rate);

                if (sample >= done && sample < done + 512)
                    midi.addEvent (message, sample - done);
            };

            at (0.0, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100));
            at (0.5, juce::MidiMessage::noteOn (1, 55, (juce::uint8) 100));
            at (1.0, juce::MidiMessage::noteOff (1, 55));
            at (1.0, juce::MidiMessage::noteOff (1, 48));

            block.clear();
            plugin.processBlock (block, midi);

            for (int c = 0; c < 2; ++c)
                all.copyFrom (c, done, block, c, 0, std::min (512, all.getNumSamples() - done));
        }

        return all;
    }

    juce::AudioProcessorParameter* findParam (juce::AudioPluginInstance& plugin, const juce::String& name)
    {
        for (auto* p : plugin.getParameters())
            if (p->getName (100) == name)
                return p;

        return nullptr;
    }
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;

    if (argc < 2)
    {
        std::cout << "Uso: HostCheck <plugin> [wav]\n";
        return 2;
    }

    juce::AudioPluginFormatManager formats;
    juce::addDefaultFormatsToManager (formats);
    const juce::String path = juce::File (argv[1]).getFullPathName();
    juce::OwnedArray<juce::PluginDescription> found;

    for (auto* format : formats.getFormats())
        if (format->fileMightContainThisPluginType (path))
            format->findAllTypesForFile (found, path);

    check (found.size() == 1, "trovato in " + path + " (" + juce::String (found.size()) + ")");

    if (found.isEmpty())
        return 1;

    const auto& description = *found[0];
    std::cout << "  (" << description.pluginFormatName << ": nome \"" << description.name << "\", marca \"" << description.manufacturerName
              << "\", categoria \"" << description.category << "\", strumento " << (description.isInstrument ? "sì" : "no") << ")\n";
    // LV2: il caricatore di JUCE riconosce uno strumento solo se conosce la famiglia del plugin, cioè se nel sistema c'è la
    // descrizione di base dell'LV2 (pacchetto lv2-dev). Senza, nessun synth LV2 risulta strumento: non è colpa del plugin
    const auto isLv2 = description.pluginFormatName == "LV2";
    check ((description.isInstrument || isLv2) && description.name == "IMPLANT" && description.manufacturerName == "Neon",
           description.pluginFormatName + ": " + description.name + " di " + description.manufacturerName
               + (description.isInstrument ? ", strumento" : (isLv2 ? " (strumento non riconosciuto: manca lv2-dev nel sistema)" : "")));

    constexpr double rate = 48000.0;
    juce::String error;
    auto plugin = formats.createPluginInstance (description, rate, 512, error);
    check (plugin != nullptr, "si apre" + (error.isNotEmpty() ? " (" + error + ")" : juce::String()));

    if (plugin == nullptr)
        return 1;

    plugin->setPlayConfigDetails (0, 2, rate, 512);
    plugin->prepareToPlay (rate, 512);

    check (plugin->getParameters().size() > 60, juce::String (plugin->getParameters().size()) + " manopole per la DAW");

    const auto sound = play (*plugin, rate, 2);

    // Il ritardo: VST3 lo dice subito, LV2 dopo il primo blocco (è una porta d'uscita del plugin)
    check (plugin->getLatencySamples() == 16 + 1920, "dice alla DAW il suo ritardo (chip + 40 ms di Hard restart): " + juce::String (plugin->getLatencySamples()) + " campioni");
    const auto during = sound.getRMSLevel (0, 2400, (int) rate - 2400), after = sound.getRMSLevel (0, (int) (rate * 1.6), (int) (rate * 0.4));
    check (during > 0.05 && after < 0.01, juce::String::fromUTF8 ("suona col tasto giù (") + juce::String (during, 3) + ") e tace dopo il release (" + juce::String (after, 4) + ")");

    if (argc > 2)
    {
        const juce::File wav (argv[2]);
        wav.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = wav.createOutputStream();
        juce::WavAudioFormat format;
        auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (16));
        check (writer != nullptr && writer->writeFromAudioSampleBuffer (sound, 0, sound.getNumSamples()), "scritto " + wav.getFileName());
    }

    // Lo stato: una manopola cambiata, salvata e rimessa in un plugin nuovo
    auto* cutoff = findParam (*plugin, "Filter Cutoff");
    auto* model = findParam (*plugin, "Chip model");
    check (cutoff != nullptr && model != nullptr, "manopole Filter Cutoff e Chip model trovate");

    if (cutoff == nullptr || model == nullptr)
        return 1;

    cutoff->setValueNotifyingHost (0.25f);
    model->setValueNotifyingHost (1.0f); // 6581

    // Come in una DAW vera: il plugin lavora ancora un po' prima che lo stato si salvi
    {
        juce::AudioBuffer<float> block (2, 512);
        juce::MidiBuffer none;
        plugin->processBlock (block, none);
    }
    juce::MemoryBlock state;
    plugin->getStateInformation (state);

    auto second = formats.createPluginInstance (description, rate, 512, error);
    second->setPlayConfigDetails (0, 2, rate, 512);
    second->prepareToPlay (rate, 512);
    second->setStateInformation (state.getData(), (int) state.getSize());

    // Un blocco dopo lo stato: alcuni formati (LV2) rimandano le manopole al programma solo quando il plugin lavora
    {
        juce::AudioBuffer<float> block (2, 512);
        juce::MidiBuffer none;
        second->processBlock (block, none);
    }
    auto* cutoff2 = findParam (*second, "Filter Cutoff");
    auto* model2 = findParam (*second, "Chip model");
    check (cutoff2 != nullptr && std::abs (cutoff2->getValue() - 0.25f) < 0.001f && model2->getCurrentValueAsText() == "SID 6581",
           "stato salvato e ricaricato: Filter Cutoff " + cutoff2->getCurrentValueAsText() + ", " + model2->getCurrentValueAsText());

    // I preset di fabbrica come programmi della DAW (l'LV2 di JUCE non li elenca: lì stanno nel menu della finestra)
    if (! isLv2)
    {
        const auto programs = second->getNumPrograms();
        second->setCurrentProgram (5);
        const auto name = second->getProgramName (second->getCurrentProgram());
        check (programs == 161 && name.startsWith ("SID Lead"), juce::String (programs) + " programmi nella DAW; il quinto preset scelto: " + name);
    }

    second->releaseResources();
    plugin->releaseResources();
    std::cout << (failures == 0 ? "Tutto bene.\n" : "Qualcosa non va.\n");
    return failures == 0 ? 0 : 1;
}
