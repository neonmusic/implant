// I trucchi da player: prima il motore da solo (un passo per fotogramma: arpeggio, slide, glide, vibrato col ritardo,
// colpo di rumore, PWM, filter sweep), poi attraverso il plugin intero, misurando l'altezza nel suono che esce (SID, AY,
// Paula). Scrive i WAV da ascoltare: tricks-*.wav.

#include "../src/plugin/ImplantProcessor.h"
#include "TestAudio.h"
#include "TestCheck.h"

namespace
{
    static constexpr double rate = TestAudio::sampleRate;
    static constexpr int block = 256;

    void set (ImplantProcessor& p, const juce::String& id, float plain)
    {
        auto* param = p.parameters.getParameter (id);
        jassert (param != nullptr);
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
    }

    struct Note { double at; int note; double length; };

    std::vector<float> render (ImplantProcessor& plugin, std::initializer_list<Note> notes, double seconds)
    {
        plugin.prepareToPlay (rate, block);
        std::vector<float> out;
        juce::AudioBuffer<float> buffer (2, block);

        for (int b = 0; b < (int) (seconds * rate / block); ++b)
        {
            juce::MidiBuffer midi;
            const auto start = (juce::int64) b * block;

            for (const auto& n : notes)
            {
                const auto on = (juce::int64) (n.at * rate), off = (juce::int64) ((n.at + n.length) * rate);
                if (on >= start && on < start + block)   midi.addEvent (juce::MidiMessage::noteOn (1, n.note, (juce::uint8) 100), (int) (on - start));
                if (off >= start && off < start + block) midi.addEvent (juce::MidiMessage::noteOff (1, n.note), (int) (off - start));
            }

            buffer.clear();
            plugin.processBlock (buffer, midi);

            for (int s = 0; s < block; ++s)
                out.push_back (0.5f * (buffer.getSample (0, s) + buffer.getSample (1, s)));
        }

        return out;
    }

    // L'altezza di ogni periodo (in semitoni MIDI) fra from e to secondi: i passaggi per lo zero in salita, con
    // isteresi e interpolati
    std::vector<float> periodsAsNotes (const std::vector<float>& sound, double from, double to)
    {
        std::vector<float> notes;
        double last = -1.0;
        bool armed = false;
        float peak = 0.0f;

        for (auto x : sound)
            peak = std::max (peak, std::abs (x));

        const auto threshold = peak * 0.1f;

        for (auto n = (size_t) (from * rate) + 1; n < std::min (sound.size(), (size_t) (to * rate)); ++n)
        {
            if (sound[n] < -threshold)
                armed = true;

            if (armed && sound[n - 1] < 0.0f && sound[n] >= 0.0f)
            {
                const auto crossing = (double) (n - 1) + sound[n - 1] / (sound[n - 1] - sound[n]);

                if (last >= 0.0)
                    notes.push_back ((float) (69.0 + 12.0 * std::log2 (rate / (crossing - last) / 440.0)));

                last = crossing;
                armed = false;
            }
        }

        return notes;
    }

    // Quanti periodi stanno a mezzo semitono da una nota
    double share (const std::vector<float>& notes, float target)
    {
        const auto near = std::count_if (notes.begin(), notes.end(), [target] (float n) { return std::abs (n - target) < 0.5f; });
        return notes.empty() ? 0.0 : (double) near / (double) notes.size();
    }

    std::unique_ptr<ImplantProcessor> makeSid()
    {
        auto p = std::make_unique<ImplantProcessor>();
        set (*p, "play_mode", 0.0f);
        set (*p, "hard_restart", 0.0f);   // niente 40 ms di anticipo nelle misure
        set (*p, "authentic_adsr", 0.0f); // le note legate non si fermano a zero (vedi SidEnvelope)
        set (*p, "v1_pulse", 0.0f);
        set (*p, "v1_triangle", 1.0f);
        set (*p, "v1_sustain", 15.0f);
        return p;
    }
}

void runTricksTests()
{
    std::cout << "\nTrucchi da player\n";

    // ---- Il motore da solo ----
    {
        PlayerTricks t;
        PlayerTricks::Voice v;
        PlayerTricks::Chip c;
        v.arp = true;
        c.chord = 4; // Major
        c.arpSpeed = 1;
        t.update (0, 0, true, false, 60.0f, v, c);
        std::vector<float> seen { t.pitch (0, 0) };

        for (int f = 0; f < 5; ++f)
        {
            t.frame ({ v }, c);
            seen.push_back (t.pitch (0, 0));
        }

        check (seen == std::vector<float> { 60, 64, 67, 60, 64, 67 }, "arpeggio maggiore, un fotogramma per nota: 60 64 67 60 64 67");

        c.arpSpeed = 2;
        t.update (0, 0, true, true, 60.0f, v, c);
        t.frame ({ v }, c);
        const auto stillRoot = t.pitch (0, 0);
        t.frame ({ v }, c);
        check (std::abs (stillRoot - 60.0f) < 1.0e-4f && std::abs (t.pitch (0, 0) - 64.0f) < 1.0e-4f, "speed 2: ogni nota dura due fotogrammi");

        v.arp = false;
        t.update (0, 0, true, true, 60.0f, v, c);
        check (std::abs (t.pitch (0, 0) - 60.0f) < 1.0e-4f, "una voce che non segue l'arpeggio resta sulla sua nota");
    }

    {
        PlayerTricks t;
        PlayerTricks::Voice v;
        PlayerTricks::Chip c;
        v.slide = 12.0f;
        v.slideFrames = 4;
        v.noiseFrames = 2;
        t.update (1, 2, true, false, 48.0f, v, c);
        std::vector<float> seen { t.pitch (1, 2) };
        std::vector<bool> noise { t.noise (1, 2) };

        for (int f = 0; f < 5; ++f)
        {
            t.frame ({ PlayerTricks::Voice(), PlayerTricks::Voice(), v }, c);
            seen.push_back (t.pitch (1, 2));
            noise.push_back (t.noise (1, 2));
        }

        check (seen == std::vector<float> { 60, 57, 54, 51, 48, 48 }, "slide di +12 in 4 fotogrammi: 60 57 54 51 48");
        check (noise == std::vector<bool> { true, true, false, false, false, false }, "colpo di rumore: i primi due fotogrammi");
    }

    {
        PlayerTricks t;
        PlayerTricks::Voice v;
        PlayerTricks::Chip c;
        c.glideFrames = 4;
        t.update (0, 0, true, false, 60.0f, v, c);
        t.update (0, 0, true, false, 68.0f, v, c); // legato: nuova altezza senza ripartire
        std::vector<float> seen { t.pitch (0, 0) };

        for (int f = 0; f < 5; ++f)
        {
            t.frame ({ v }, c);
            seen.push_back (t.pitch (0, 0));
        }

        check (seen == std::vector<float> { 60, 62, 64, 66, 68, 68 }, "glide di 4 fotogrammi da 60 a 68: 60 62 64 66 68");
    }

    {
        PlayerTricks t;
        PlayerTricks::Voice v;
        PlayerTricks::Chip c;
        v.vibrato = 50.0f;
        c.vibratoRate = 5.0f;
        c.vibratoDelay = 10;
        t.update (0, 0, true, false, 60.0f, v, c);
        float before = 0.0f, low = 99.0f, high = 0.0f;

        for (int f = 1; f <= 60; ++f)
        {
            t.frame ({ v }, c);

            if (f < 10) before = std::max (before, std::abs (t.pitch (0, 0) - 60.0f));
            else { low = std::min (low, t.pitch (0, 0)); high = std::max (high, t.pitch (0, 0)); }
        }

        check (before < 1.0e-4f, "vibrato: fermo durante il ritardo");
        check (std::abs (high - 60.5f) < 0.03f && std::abs (low - 59.5f) < 0.03f, "vibrato di 50 cent: da 59,5 a 60,5 (a gradini: un punto per fotogramma)");
    }

    {
        PlayerTricks t;
        PlayerTricks::Voice v;
        PlayerTricks::Chip c;
        v.pwm = 1000.0f;
        v.pwmRate = 5.0f; // 10 fotogrammi per giro a 50 Hz
        c.filterSweep = 800.0f;
        c.sweepFrames = 4;
        t.update (3, 0, true, false, 60.0f, v, c);
        std::vector<float> pwm { t.pwmOffset (3, 0) }, sweep { t.cutoffOffset (3) };

        for (int f = 0; f < 10; ++f)
        {
            t.frame ({ v }, c);
            pwm.push_back (t.pwmOffset (3, 0));
            sweep.push_back (t.cutoffOffset (3));
        }

        check (std::abs (pwm[5] - 1000.0f) < 0.5f && std::abs (pwm[10]) < 0.5f && std::abs (pwm[2] - 400.0f) < 0.5f,
               "PWM: un triangolo da 0 a 1000 e ritorno in 10 fotogrammi");
        check (std::abs (sweep[0] - 800.0f) < 0.5f && std::abs (sweep[2] - 400.0f) < 0.5f && std::abs (sweep[4]) < 0.5f,
               "filter sweep: da +800 a 0 in 4 fotogrammi");
        check (std::abs (t.cutoffOffset (0)) < 1.0e-6f, "filter sweep: solo sul chip della nota");
    }

    // ---- Attraverso il plugin: il suono che esce ----
    // SID: arpeggio maggiore su un Do alto
    {
        auto p = makeSid();
        set (*p, "arp_chord", 4.0f);
        const auto sound = render (*p, { { 0.05, 84, 1.0 } }, 1.2);
        const auto notes = periodsAsNotes (sound, 0.1, 1.0);
        TestAudio::writeWav ("tricks-sid-arpeggio", sound);
        check (share (notes, 84.0f) > 0.2 && share (notes, 88.0f) > 0.2 && share (notes, 91.0f) > 0.2,
               "SID: l'arpeggio maggiore suona Do, Mi e Sol (" + juce::String (share (notes, 84.0f), 2) + ", " + juce::String (share (notes, 88.0f), 2)
                   + ", " + juce::String (share (notes, 91.0f), 2) + ")");
    }

    // SID: vibrato, dopo il ritardo
    {
        auto p = makeSid();
        set (*p, "v1_vibrato", 50.0f);
        set (*p, "vibrato_delay", 300.0f);
        const auto sound = render (*p, { { 0.05, 81, 1.5 } }, 1.6);
        const auto early = periodsAsNotes (sound, 0.08, 0.3), late = periodsAsNotes (sound, 0.6, 1.5);
        const auto [earlyLow, earlyHigh] = std::minmax_element (early.begin(), early.end());
        const auto [lateLow, lateHigh] = std::minmax_element (late.begin(), late.end());
        TestAudio::writeWav ("tricks-sid-vibrato", sound);
        check (*earlyHigh - *earlyLow < 0.2f, "SID: niente vibrato nei primi 300 ms (" + juce::String (*earlyHigh - *earlyLow, 2) + " semitoni)");
        check (*lateHigh - *lateLow > 0.8f && *lateHigh - *lateLow < 1.3f,
               "SID: poi il vibrato di 50 cent (da " + juce::String (*lateLow, 2) + " a " + juce::String (*lateHigh, 2) + ")");
    }

    // SID: glide in MONO, legato
    {
        auto p = makeSid();
        set (*p, "glide", 300.0f);
        const auto sound = render (*p, { { 0.05, 72, 1.2 }, { 0.6, 79, 0.6 } }, 1.4);
        const auto during = periodsAsNotes (sound, 0.62, 0.85);
        const auto between = std::count_if (during.begin(), during.end(), [] (float n) { return n > 73.0f && n < 78.0f; });
        TestAudio::writeWav ("tricks-sid-glide", sound);
        check (between > 10, "SID: col glide l'altezza passa per le note in mezzo (" + juce::String ((int) between) + " periodi fra Do# e Fa#)");
    }

    // SID: una batteria come sul C64. Cassa: triangolo che scende di due ottave, colpo di rumore. Rullante: rumore, poi
    // impulso che scende. Hi-hat: solo rumore corto
    {
        auto p = std::make_unique<ImplantProcessor>();
        set (*p, "hard_restart", 0.0f);
        set (*p, "authentic_adsr", 0.0f);
        set (*p, "play_mode", 2.0f); // VOICE: una nota per voce
        set (*p, "chips", 1.0f);
        set (*p, "v1_on", 1.0f); set (*p, "v1_pulse", 0.0f); set (*p, "v1_triangle", 1.0f);
        set (*p, "v1_decay", 7.0f); set (*p, "v1_sustain", 0.0f); set (*p, "v1_release", 7.0f);
        set (*p, "v1_slide", 24.0f); set (*p, "v1_slide_time", 120.0f); set (*p, "v1_noise_hit", 1.0f);
        const auto sound = render (*p, { { 0.0, 36, 0.1 }, { 0.5, 36, 0.1 }, { 1.0, 36, 0.1 }, { 1.25, 36, 0.1 }, { 1.5, 36, 0.1 } }, 2.0);
        const auto start = periodsAsNotes (sound, 0.025, 0.06), end = periodsAsNotes (sound, 0.09, 0.16);
        TestAudio::writeWav ("tricks-sid-kick", sound);
        check (! start.empty() && ! end.empty() && start.front() > end.back() + 10.0f,
               "SID: la cassa scende (da " + juce::String (start.empty() ? 0.0f : start.front(), 1) + " a " + juce::String (end.empty() ? 0.0f : end.back(), 1) + ")");
    }

    // SID: PWM e filter sweep, da ascoltare
    {
        auto p = makeSid();
        set (*p, "v1_triangle", 0.0f); set (*p, "v1_pulse", 1.0f); set (*p, "v1_pulse_width", 400.0f);
        set (*p, "v1_pwm", 1600.0f); set (*p, "v1_pwm_rate", 0.8f);
        const auto pwm = render (*p, { { 0.0, 48, 2.4 } }, 2.6);
        TestAudio::writeWav ("tricks-sid-pwm", pwm);

        auto q = makeSid();
        set (*q, "v1_triangle", 0.0f); set (*q, "v1_sawtooth", 1.0f); set (*q, "v1_filter", 1.0f);
        set (*q, "cutoff", 250.0f); set (*q, "resonance", 12.0f);
        set (*q, "filter_sweep", 1400.0f); set (*q, "filter_sweep_time", 350.0f);
        const auto sweep = render (*q, { { 0.0, 36, 0.3 }, { 0.4, 36, 0.3 }, { 0.8, 43, 0.3 }, { 1.2, 39, 0.3 } }, 1.8);
        TestAudio::writeWav ("tricks-sid-filter-sweep", sweep);

        // Il sweep apre il filtro: all'inizio della nota passano più acute che alla fine
        auto brightness = [] (const std::vector<float>& s, double from, double to)
        {
            double edges = 0.0, energy = 0.0;

            for (auto n = (size_t) (from * rate) + 1; n < (size_t) (to * rate); ++n)
            {
                edges += std::pow (s[n] - s[n - 1], 2.0);
                energy += std::pow (s[n], 2.0);
            }

            return edges / std::max (energy, 1.0e-12);
        };

        check (brightness (sweep, 0.01, 0.06) > 1.4 * brightness (sweep, 0.22, 0.28), "SID: il filter sweep apre il filtro all'inizio della nota ("
               + juce::String (brightness (sweep, 0.01, 0.06) / brightness (sweep, 0.22, 0.28), 2) + " volte più acute)");
    }

    // AY: arpeggio minore, colpo di rumore
    {
        auto p = std::make_unique<ImplantProcessor>();
        set (*p, "chip", 1.0f);
        set (*p, "play_mode", 0.0f);
        set (*p, "ay1_sustain", 15.0f);
        set (*p, "arp_chord", 5.0f);
        const auto sound = render (*p, { { 0.05, 79, 1.0 } }, 1.2);
        const auto notes = periodsAsNotes (sound, 0.1, 1.0);
        TestAudio::writeWav ("tricks-ay-arpeggio", sound);
        check (share (notes, 79.0f) > 0.2 && share (notes, 82.0f) > 0.2 && share (notes, 86.0f) > 0.2,
               "AY: l'arpeggio minore suona Sol, Si bemolle e Re");

        set (*p, "arp_chord", 0.0f);
        set (*p, "ay1_slide", 19.0f); set (*p, "ay1_slide_time", 100.0f); set (*p, "ay1_noise_hit", 2.0f);
        set (*p, "ay1_decay", 200.0f); set (*p, "ay1_sustain", 0.0f);
        const auto drum = render (*p, { { 0.0, 40, 0.1 }, { 0.4, 47, 0.1 }, { 0.8, 40, 0.1 }, { 1.0, 52, 0.1 } }, 1.4);
        TestAudio::writeWav ("tricks-ay-drums", drum);
    }

    // Paula: vibrato e arpeggio sul canale A
    {
        auto p = std::make_unique<ImplantProcessor>();
        set (*p, "chip", 2.0f);
        set (*p, "play_mode", 0.0f);
        set (*p, "pa1_wave", 4.0f); // Triangle
        set (*p, "pa1_sustain", 64.0f);
        set (*p, "pa1_vibrato", 40.0f);
        set (*p, "vibrato_delay", 0.0f);
        const auto sound = render (*p, { { 0.05, 72, 1.2 } }, 1.4);
        const auto notes = periodsAsNotes (sound, 0.2, 1.2);
        const auto [low, high] = std::minmax_element (notes.begin(), notes.end());
        TestAudio::writeWav ("tricks-paula-vibrato", sound);
        check (*high - *low > 0.6f && *high - *low < 1.1f, "Paula: il vibrato di 40 cent muove il periodo (" + juce::String (*high - *low, 2) + " semitoni)");

        set (*p, "pa1_vibrato", 0.0f);
        set (*p, "arp_chord", 7.0f); // Minor 7
        set (*p, "arp_speed", 2.0f);
        const auto arp = render (*p, { { 0.0, 69, 1.0 }, { 1.0, 65, 1.0 } }, 2.2);
        TestAudio::writeWav ("tricks-paula-arpeggio", arp);
        check (share (periodsAsNotes (arp, 0.1, 0.9), 76.0f) > 0.15, "Paula: l'arpeggio passa per la quinta");
    }
}
