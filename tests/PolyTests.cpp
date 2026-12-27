// Test della polifonia (Fase 2): MONO usa il primo chip; LAYER una nota per chip (la quinta ruba la più vecchia);
// VOICE una nota per voce, solo sulle voci accese; la nota nuova va al posto libero da più tempo; la stessa nota
// riparte nello stesso posto; cambiare modo chiude tutto; più note suonano più forte, senza superare Safe Output.

#include "../src/plugin/ImplantProcessor.h"
#include "TestCheck.h"

namespace
{
    void set (ImplantProcessor& p, const char* id, float plain)
    {
        auto* param = p.parameters.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
    }

    // Un blocco con questi eventi (note > 0: note on, < 0: note off); restituisce il volume del blocco
    float run (ImplantProcessor& p, std::initializer_list<int> notes = {}, int blocks = 1)
    {
        juce::AudioBuffer<float> buffer (2, 512);
        float level = 0.0f;

        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer midi;
            int position = 0;

            if (b == 0)
                for (const auto n : notes)
                    midi.addEvent (n > 0 ? juce::MidiMessage::noteOn (1, n, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, -n), position++);

            buffer.clear();
            p.processBlock (buffer, midi);
            level = std::max (level, buffer.getRMSLevel (0, 0, 512));
        }

        return level;
    }

    std::unique_ptr<ImplantProcessor> make (int mode, int chips)
    {
        auto p = std::make_unique<ImplantProcessor>();
        set (*p, "play_mode", (float) mode);
        set (*p, "chips", (float) chips);
        set (*p, "hard_restart", 0.0f); // le note subito: qui si guarda dove vanno, non quando
        p->prepareToPlay (48000.0, 512);
        run (*p); // il primo blocco legge modo e chip
        return p;
    }
}

void runPolyTests()
{
    std::cout << "\nPolifonia\n";

    {
        auto p = make (0, 4);
        run (*p, { 60, 64 }, 4);
        check (p->getPlayMode() == ImplantProcessor::PlayMode::mono && ! p->slotGate (0) && ! p->slotGate (1),
               "MONO: le note non usano i posti della polifonia (suona il primo chip, come nella Fase 1)");
    }

    {
        // LAYER, 4 chip: quattro note su quattro chip; la quinta ruba la più vecchia
        auto p = make (1, 4);
        run (*p, { 60, 64, 67, 71 }, 2);
        const auto four = p->slotGate (0) && p->slotGate (1) && p->slotGate (2) && p->slotGate (3)
                       && p->slotNote (0) == 60 && p->slotNote (1) == 64 && p->slotNote (2) == 67 && p->slotNote (3) == 71;
        run (*p, { 74 }, 1);
        check (four && p->slotNote (0) == 74 && p->slotNote (1) == 64, "LAYER: quattro note su quattro chip; la quinta prende il posto della più vecchia");

        // Si lascia 64 poi 67: la nota nuova va dove si è lasciato prima (64), le code finiscono in pace
        run (*p, { -64 }, 1);
        run (*p, { -67 }, 1);
        run (*p, { 76 }, 1);
        check (p->slotNote (1) == 76 && ! p->slotGate (2), "LAYER: la nota nuova va al chip libero da più tempo");

        // La stessa nota ancora suonata riparte nello stesso posto
        run (*p, { 71 }, 1);
        check (p->slotNote (3) == 71 && p->slotGate (3) && p->slotNote (2) == 67, "LAYER: la stessa nota riparte nello stesso chip");
    }

    {
        // VOICE, 2 chip: sei posti con le tre voci accese; con la voce 3 spenta solo quattro
        auto p = make (2, 2);
        set (*p, "v2_on", 1.0f);
        set (*p, "v3_on", 1.0f);
        run (*p, { 60, 62, 64, 65, 67, 69 }, 2);
        bool six = true;

        for (int s = 0; s < 6; ++s)
            six = six && p->slotGate (s);

        auto q = make (2, 2);
        set (*q, "v2_on", 1.0f);
        run (*q, { 60, 62, 64, 65, 67 }, 2);
        const auto skipsThree = q->slotGate (0) && q->slotGate (1) && ! q->slotGate (2) && q->slotGate (3) && q->slotGate (4) && ! q->slotGate (5);
        check (six && skipsThree, "VOICE: una nota per voce (2 chip = 6 note); le voci spente non si usano");
    }

    {
        // Cambiare modo chiude tutte le note
        auto p = make (1, 4);
        run (*p, { 60, 64 }, 2);
        set (*p, "play_mode", 2.0f);
        run (*p, {}, 1);
        check (! p->slotGate (0) && ! p->slotGate (1), "cambiare modo chiude tutte le note");
    }

    {
        // Un accordo in LAYER suona più forte di una nota sola, e Safe Output tiene le punte
        auto one = make (1, 4);
        const auto single = run (*one, { 48 }, 20);
        auto chord = make (1, 4);
        set (*chord, "v2_on", 1.0f);
        set (*chord, "v3_on", 1.0f);
        juce::AudioBuffer<float> buffer (2, 512);
        float peak = 0.0f;
        run (*chord, { 48, 55, 60, 64 }, 1);

        for (int b = 0; b < 40; ++b)
        {
            juce::MidiBuffer none;
            buffer.clear();
            chord->processBlock (buffer, none);
            peak = std::max (peak, buffer.getMagnitude (0, 512));
        }

        const auto full = run (*chord, {}, 1);
        check (full > single * 1.3f && peak <= 0.892f, juce::String::fromUTF8 ("accordo di 4 note con 3 voci: più forte di una nota (")
               + juce::String (full, 3) + " contro " + juce::String (single, 3) + "), punte sotto -1 dB (" + juce::String (peak, 3) + ")");
    }
}
