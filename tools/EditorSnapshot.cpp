// Disegna la finestra del plugin in un'immagine PNG, per guardarla senza aprire una DAW. Suona prima qualche nota
// (così scope, misuratori e LED hanno qualcosa da mostrare) e collega i cavi del disegno di prova.
// Uso: EditorSnapshot <file.png> [larghezza altezza [animation | animation-ay | animation-paula | skin=<numero> | ay | paula]]

#include "../src/plugin/ImplantEditor.h"

namespace
{
    void set (ImplantProcessor& plugin, const juce::String& id, float plain)
    {
        auto* param = plugin.parameters.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
    }
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;

    if (argc < 2)
        return 2;

    ImplantProcessor plugin;
    plugin.prepareToPlay (48000.0, 512);
    plugin.getPatch().connect ({ Patchbay::lfo, 0 }, { Patchbay::filter, 1 });
    plugin.getPatch().connect ({ Patchbay::chip, 5 }, { Patchbay::oscillator, 1 });
    plugin.getPatch().connect ({ Patchbay::vca, 0 }, { Patchbay::output, 0 });
    plugin.parameters.getParameter ("v2_on")->setValueNotifyingHost (1.0f);
    plugin.parameters.getParameter ("v1_filter")->setValueNotifyingHost (1.0f);
    plugin.parameters.getParameter ("v3_filter")->setValueNotifyingHost (1.0f);
    plugin.parameters.getParameter ("model")->setValueNotifyingHost (1.0f);

    // L'AY nel cassettino (con due canali accesi e il buzz sul primo)
    const juce::String mode = argc >= 5 ? argv[4] : "";

    if (mode == "ay")
    {
        set (plugin, "chip", 1.0f);
        plugin.parameters.getParameter ("ay2_on")->setValueNotifyingHost (1.0f);
        plugin.parameters.getParameter ("ay1_buzz")->setValueNotifyingHost (1.0f);
        plugin.parameters.getParameter ("ay1_tone")->setValueNotifyingHost (0.0f);
    }

    // Paula nel cassettino: un campione (un pad a dente di sega, col loop) sul canale B, il rumore sul C, il filtro LED
    if (mode == "paula")
    {
        set (plugin, "chip", 2.0f);
        std::vector<float> pad (44100);

        for (size_t n = 0; n < pad.size(); ++n)
        {
            const auto t = (double) n / 44100.0;
            pad[n] = (float) ((1.0 - 2.0 * std::fmod (t * 220.0, 1.0)) * 0.4 + std::sin (t * 2.0 * 3.14159265 * 330.0) * 0.4) * (float) std::min (1.0, t * 8.0)
                   * (float) (0.6 + 0.4 * std::cos (t * 9.0));
        }

        plugin.setPaulaSample (1, PaulaSamples::convert ("Dusty pad", pad, 44100.0, 22050, 44100, false));
        set (plugin, "pa2_on", 1.0f);
        set (plugin, "pa2_wave", (float) PaulaSamples::numWaves());
        set (plugin, "pa3_on", 1.0f);
        set (plugin, "pa3_wave", (float) PaulaSamples::numWaves() - 1);
        set (plugin, "pa3_decay", 120.0f);
        set (plugin, "pa3_sustain", 0.0f);
        set (plugin, "pa_led", 1.0f);
    }

    // POKEY nel cassettino: il layout di serie (16 bit + 2 × 8 bit), la voce 2 accesa con Buzz, il rumore a 9 bit
    if (mode == "pokey" || mode == "pokey-filter")
    {
        set (plugin, "chip", 3.0f);
        set (plugin, "pk2_on", 1.0f);
        set (plugin, "pk2_distortion", 1.0f);
        set (plugin, "pk3_distortion", 4.0f);
        set (plugin, "pk3_decay", 120.0f);
        set (plugin, "pk3_sustain", 0.0f);

        if (mode == "pokey-filter")
            set (plugin, "pk_layout", 3.0f);
    }

    // Una skin per la foto, senza toccare la preferenza salvata
    // La pagina PLAYER (con "player-ay" e "player-paula" per gli altri chip), con qualche trucco acceso
    if (mode.startsWith ("player"))
    {
        plugin.showsPlayerPage = true;
        set (plugin, "chip", mode == "player-ay" ? 1.0f : (mode == "player-paula" ? 2.0f : (mode == "player-pokey" ? 3.0f : 0.0f)));
        set (plugin, "arp_chord", 4.0f);
        set (plugin, "v1_vibrato", 30.0f);
        set (plugin, "v1_pwm", 1200.0f);
        set (plugin, "filter_sweep", 900.0f);
        set (plugin, "ay2_slide", 12.0f);
        set (plugin, "pa3_slide", -7.0f);
        set (plugin, "pk1_noise_hit", 2.0f);
    }

    // Un preset di fabbrica, per nome: "preset=Tracker Strings"
    if (mode.startsWith ("preset="))
        for (const auto& preset : ImplantPresets::factory())
            if (preset.name == mode.fromFirstOccurrenceOf ("=", false, false))
            {
                plugin.applyPreset (preset);
                break;
            }

    if (argc >= 5 && juce::String (argv[4]).startsWith ("skin="))
    {
        ImplantSkins::loadSaved();
        ImplantSkins::apply (juce::String (argv[4]).fromFirstOccurrenceOf ("=", false, false).getIntValue(), false);
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditor());
    auto* implant = dynamic_cast<ImplantEditor*> (editor.get());

    if (argc >= 4)
        editor->setSize (juce::String (argv[2]).getIntValue(), juce::String (argv[3]).getIntValue());

    juce::AudioBuffer<float> block (2, 512);

    for (int b = 0; b < 30; ++b)
    {
        juce::MidiBuffer midi;

        if (b == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, 45, (juce::uint8) 100), 0);

        block.clear();
        plugin.processBlock (block, midi);

        if (b > 20 && implant != nullptr)
            implant->refreshNow();
    }

    auto save = [&editor] (const juce::File& file)
    {
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat png;
        return png.writeImageToStream (image, stream);
    };

    const juce::File file (argv[1]);
    auto ok = save (file);

    // Con un quinto argomento "animation": si cambia chip (6581 → 8580) e si fotografa l'animazione a vari istanti
    if (mode == "animation" || mode == "animation-ay" || mode == "animation-paula")
    {
        if (mode == "animation")
            set (plugin, "model", 0.0f);
        else
            set (plugin, "chip", mode == "animation-ay" ? 1.0f : 2.0f);

        const auto start = juce::Time::getMillisecondCounterHiRes();

        for (const auto at : { 150, 420, 650, 900, 1100, 1700 })
        {
            const auto wait = (int) (start + at - juce::Time::getMillisecondCounterHiRes());
            juce::MessageManager::getInstance()->runDispatchLoopUntil (std::max (1, wait));
            ok = save (file.getSiblingFile (file.getFileNameWithoutExtension() + "-" + juce::String (at) + "ms.png")) && ok;
        }
    }

    editor = nullptr;
    return ok ? 0 : 1;
}
