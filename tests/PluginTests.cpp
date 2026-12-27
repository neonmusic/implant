// Test del plugin senza DAW: una nota MIDI suona, le manopole e i cavi si salvano e si ricaricano (criterio 5),
// il plugin dice il suo ritardo.

#include "../src/plugin/ImplantProcessor.h"
#include "TestCheck.h"

namespace
{
    double playNote (ImplantProcessor& plugin)
    {
        juce::AudioBuffer<float> block (2, 512);
        double sum = 0.0;
        int count = 0;

        for (int b = 0; b < 40; ++b)
        {
            juce::MidiBuffer midi;

            if (b == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0);

            block.clear();
            plugin.processBlock (block, midi);

            if (b > 2)
            {
                sum += block.getRMSLevel (0, 0, 512);
                ++count;
            }
        }

        return sum / count;
    }
}

void runPluginTests()
{
    std::cout << "\nPlugin\n";

    ImplantProcessor first;
    first.prepareToPlay (48000.0, 512);
    check (first.getLatencySamples() == 16 + 1920, "il plugin dice alla DAW il suo ritardo: 16 campioni del chip + 40 ms di Hard restart ("
           + juce::String (first.getLatencySamples()) + ")");
    check (playNote (first) > 0.05, "una nota MIDI suona (voce 1, impulso)");

    // Manopole e cavi diversi da quelli di serie, salvati e rimessi in un plugin nuovo
    first.parameters.getParameter ("model")->setValueNotifyingHost (1.0f);
    first.parameters.getParameter ("v2_on")->setValueNotifyingHost (1.0f);
    first.parameters.getParameter ("patch_filter_cutoff")->setValueNotifyingHost (0.3f);
    first.getPatch().connect ({ Patchbay::lfo, 0 }, { Patchbay::filter, 1 });
    first.getPatch().connect ({ Patchbay::vca, 0 }, { Patchbay::output, 0 });
    juce::MemoryBlock state;
    first.getStateInformation (state);

    ImplantProcessor second;
    second.prepareToPlay (48000.0, 512);
    second.setStateInformation (state.getData(), (int) state.getSize());
    const auto& cables = second.getPatch().cables();
    const auto sameCables = cables.size() == 2 && cables[0].from == Patchbay::Jack { Patchbay::lfo, 0 } && cables[0].to == Patchbay::Jack { Patchbay::filter, 1 }
                         && cables[1].from == Patchbay::Jack { Patchbay::vca, 0 } && cables[1].to == Patchbay::Jack { Patchbay::output, 0 };
    const auto sameKnobs = second.parameters.getParameter ("model")->getValue() > 0.5f && second.parameters.getParameter ("v2_on")->getValue() > 0.5f
                        && std::abs (second.parameters.getParameter ("patch_filter_cutoff")->getValue() - 0.3f) < 0.001f;
    check (sameCables && sameKnobs, "stato salvato e ricaricato: manopole (modello 6581, voce 2, cutoff della patchbay) e i due cavi");
    check (playNote (second) > 0.01, "il plugin ricaricato suona, con i suoi cavi");

    // Uno stato rovinato non rompe niente
    second.setStateInformation ("niente", 6);
    check (second.getPatch().cables().size() == 2, "uno stato rovinato viene ignorato");
}
