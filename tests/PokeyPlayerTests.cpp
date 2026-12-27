// Test del player di POKEY, attraverso il plugin intero (consegna 2): i divisori intonati (8 e 16 bit, Pure e Buzz), la
// nota giusta che esce nei quattro LAYOUT, quante note in VOICE per ogni layout, il cambio di layout che chiude le note,
// il filtro (con lo spostamento a zero tace), il colpo di rumore, l'arpeggio sui registri, PAL e NTSC, il volume.
// Scrive i WAV da ascoltare.

#include "../src/plugin/ImplantProcessor.h"
#include "TestAudio.h"
#include "TestCheck.h"

#include <set>

namespace
{
    static constexpr int block = 512;
    static constexpr double rate = 48000.0;

    void set (ImplantProcessor& p, const juce::String& id, float plain)
    {
        auto* param = p.parameters.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
    }

    std::unique_ptr<ImplantProcessor> makePokey (int layout, int mode, int chips = 4, double sampleRate = rate)
    {
        auto p = std::make_unique<ImplantProcessor>();
        set (*p, "chip", 3.0f);
        set (*p, "pk_layout", (float) layout);
        set (*p, "play_mode", (float) mode);
        set (*p, "chips", (float) chips);
        p->prepareToPlay (sampleRate, block);
        return p;
    }

    struct Played { std::vector<float> left, voice[4]; };

    Played play (ImplantProcessor& p, double seconds, const std::vector<std::pair<int, int>>& events, double sampleRate = rate)
    {
        Played out;
        juce::AudioBuffer<float> buffer (2, block);
        const auto total = (int) (seconds * sampleRate);

        for (int done = 0; done < total; done += block)
        {
            juce::MidiBuffer midi;

            for (const auto& [at, note] : events)
                if (at >= done && at < done + block)
                    midi.addEvent (note > 0 ? juce::MidiMessage::noteOn (1, note, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, -note), at - done);

            buffer.clear();
            p.processBlock (buffer, midi);
            const auto& chips = p.getChips();
            out.left.insert (out.left.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + block);

            for (int v = 0; v < 4; ++v)
                out.voice[v].insert (out.voice[v].end(), chips.voiceOutput (v), chips.voiceOutput (v) + block);
        }

        return out;
    }

    // L'altezza con l'autocorrelazione: il primo ritardo dove il suono torna uguale (serve per Buzz, che non è un'onda
    // semplice: le salite non dicono la nota)
    double pitchOf (const std::vector<float>& x, size_t from, size_t to, double lowest, double highest, double sampleRate = rate)
    {
        double mean = 0.0;

        for (size_t n = from; n < to; ++n)
            mean += x[n];

        mean /= (double) (to - from);
        const auto minLag = (int) (sampleRate / highest), maxLag = (int) (sampleRate / lowest);
        std::vector<double> score ((size_t) maxLag + 2, 0.0);
        double best = 0.0;

        for (int lag = minLag; lag <= maxLag + 1; ++lag)
        {
            double sum = 0.0, a = 0.0, b = 0.0;

            for (size_t n = from; n + (size_t) lag < to; ++n)
            {
                const auto x0 = x[n] - mean, x1 = x[n + (size_t) lag] - mean;
                sum += x0 * x1;
                a += x0 * x0;
                b += x1 * x1;
            }

            score[(size_t) lag] = sum / std::sqrt (std::max (1.0e-12, a * b));
            best = std::max (best, score[(size_t) lag]);
        }

        // Il primo picco vicino al migliore, affinato con una parabola
        for (int lag = minLag + 1; lag <= maxLag; ++lag)
        {
            const auto s = score[(size_t) lag];

            if (s >= 0.9 * best && s >= score[(size_t) lag - 1] && s >= score[(size_t) lag + 1])
            {
                const auto l = score[(size_t) lag - 1], r = score[(size_t) lag + 1];
                const auto curve = l - 2.0 * s + r; // negativo su un picco
                const auto shift = curve < -1.0e-12 ? 0.5 * (l - r) / curve : 0.0;
                return sampleRate / ((double) lag + shift);
            }
        }

        return 0.0;
    }

    double rms (const std::vector<float>& x, size_t from, size_t to)
    {
        double mean = 0.0, sum = 0.0;

        for (size_t n = from; n < to; ++n)
            mean += x[n];

        mean /= (double) (to - from);

        for (size_t n = from; n < to; ++n)
            sum += (x[n] - mean) * (x[n] - mean);

        return std::sqrt (sum / (double) (to - from));
    }

    double hzOf (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); }
    double cents (double a, double b) { return 1200.0 * std::abs (std::log2 (a / b)); }

    int gates (const ImplantProcessor& p)
    {
        int open = 0;

        for (int s = 0; s < 32; ++s)
            open += p.slotGate (s) ? 1 : 0;

        return open;
    }
}

void runPokeyPlayerTests()
{
    std::cout << "\nPOKEY, il player\n";

    {
        // I divisori: 16 bit intonati (Pure e Buzz), 8 bit vicini quanto si può (la scala storta), Buzz a 8 bit intonato
        // nel suo giro di 15
        double worst16 = 0.0, worstBuzz16 = 0.0, worst8 = 0.0, worstBuzz8 = 0.0;

        for (int note = 24; note <= 96; ++note)
        {
            const auto hz = hzOf (note);
            worst16 = std::max (worst16, cents (PokeyPlayer::pitchOf16 (PokeyPlayer::divider16 (hz, 0, PokeyClock::pal), 0, PokeyClock::pal), hz));

            if (note <= 72)
                worstBuzz16 = std::max (worstBuzz16, cents (PokeyPlayer::pitchOf16 (PokeyPlayer::divider16 (hz, 1, PokeyClock::pal), 1, PokeyClock::pal), hz));

            if (note >= 48 && note <= 84)
                worst8 = std::max (worst8, cents (PokeyPlayer::pitchOf8 (PokeyPlayer::divider8 (hz, 0, PokeyClock::pal, 28), 0, PokeyClock::pal, 28), hz));

            if (note >= 28 && note <= 52)
                worstBuzz8 = std::max (worstBuzz8, cents (PokeyPlayer::pitchOf8 (PokeyPlayer::divider8 (hz, 1, PokeyClock::pal, 28), 1, PokeyClock::pal, 28), hz));
        }

        check (worst16 < 2.0, "16 bit Pure, note 24-96: al massimo " + juce::String (worst16, 2) + " cent");
        // (le note alte hanno divisori piccoli: fra un divisore e l'altro ci sono già 7 cent)
        check (worstBuzz16 < 5.0, "16 bit Buzz, note 24-72: al massimo " + juce::String (worstBuzz16, 2) + " cent");
        check (worst8 < 60.0, "8 bit Pure a 64 kHz, note 48-84: al massimo " + juce::String (worst8, 1) + " cent (la scala storta dell'Atari)");
        check (worstBuzz8 < 60.0, "8 bit Buzz a 64 kHz, note 28-52: al massimo " + juce::String (worstBuzz8, 1) + " cent");
    }

    {
        // La nota giusta all'uscita, nei quattro layout (MONO, voce 1)
        struct Case { int layout; int distortion; int note; double tolerance; const char* name; };
        const Case cases[] { { 1, 0, 57, 5.0, "2 x 16 bit, Pure, La 220" },
                             { 1, 1, 45, 10.0, "2 x 16 bit, Buzz, La 110" },
                             { 2, 0, 40, 5.0, "16 + 2 x 8 bit, voce 1 a 16 bit, Mi 82" },
                             { 0, 0, 69, 40.0, "4 x 8 bit, Pure, La 440" },
                             { 0, 1, 45, 40.0, "4 x 8 bit, Buzz, La 110" },
                             { 3, 0, 69, 40.0, "2 x 8 bit + filtro, La 440" } };

        for (const auto& c : cases)
        {
            auto p = makePokey (c.layout, 0);
            set (*p, "pk1_distortion", (float) c.distortion);
            set (*p, "pk1_sustain", 15.0f);

            // Col filtro l'altezza non è un'onda semplice: qui basta che suoni (il filtro ha il suo test)
            if (c.layout == 3)
                set (*p, "pk_filter_shift", 4.0f);

            const auto out = play (*p, 1.0, { { 0, c.note } });
            const auto hz = hzOf (c.note);
            const auto measured = pitchOf (out.voice[0], 9600, 48000, hz / 1.5, hz * 1.5);
            check (c.layout == 3 ? rms (out.voice[0], 9600, 48000) > 0.05 : cents (measured, hz) < c.tolerance,
                   juce::String (c.name) + ": " + juce::String (measured, 2) + " Hz");
        }
    }

    {
        // Il filtro: spostamento 0 → il canale 3 conta come l'1 e il filtro lo tiene fermo (quasi silenzio);
        // spostamento 2 → suona
        const auto filtered = [] (float shift)
        {
            auto p = makePokey (3, 0);
            set (*p, "pk1_sustain", 15.0f);
            set (*p, "pk_filter_shift", shift);
            const auto out = play (*p, 1.0, { { 0, 64 } });
            return rms (out.voice[0], 9600, 48000);
        };

        const auto still = filtered (0.0f), moving = filtered (2.0f);
        check (still < 0.02 && moving > 0.1, "filtro: spostamento 0 tace (" + juce::String (still, 3) + "), 2 suona (" + juce::String (moving, 3) + ")");
    }

    {
        // VOICE: quante note per layout (4 chip; tutte le voci accese)
        const int expected[] { 16, 8, 12, 8 };

        for (int layout = 0; layout < 4; ++layout)
        {
            auto p = makePokey (layout, 2);

            for (int v = 0; v < 4; ++v)
                set (*p, "pk" + juce::String (v + 1) + "_on", 1.0f);

            std::vector<std::pair<int, int>> notes;

            for (int n = 0; n < 20; ++n)
                notes.push_back ({ n * 10, 40 + n });

            play (*p, 0.1, notes);
            check (gates (*p) == expected[layout], "VOICE, layout " + juce::String (layout) + ": " + juce::String (gates (*p)) + " note insieme (attese "
                                                       + juce::String (expected[layout]) + ")");
        }

        // Cambiare layout mentre suona chiude le note (e si riparte)
        auto p = makePokey (0, 2);
        play (*p, 0.05, { { 0, 60 }, { 10, 64 } });
        set (*p, "pk_layout", 1.0f);
        play (*p, 0.05, {});
        check (gates (*p) == 0, "cambiare layout chiude le note");
        play (*p, 0.05, { { 0, 67 } });
        check (gates (*p) == 1, "e la nota dopo suona");
    }

    {
        // Il colpo di rumore: i primi fotogrammi in Noise ($8), poi la distorsione della voce
        auto p = makePokey (1, 0);
        set (*p, "pk1_noise_hit", 3.0f);
        play (*p, 0.03, { { 0, 60 } });
        const auto& chip = p->getPokeyPlayer().bank().chip (0);
        const auto early = chip.readRegister (Pokey::audc (1)) & 0xe0;
        play (*p, 0.2, {});
        const auto late = chip.readRegister (Pokey::audc (1)) & 0xe0;
        check (early == 0x80 && late == 0xa0, "colpo di rumore: prima Noise, poi Pure");
    }

    {
        // L'arpeggio scrive tre divisori diversi, uno per fotogramma (Major, a 16 bit)
        auto p = makePokey (1, 0);
        set (*p, "arp_chord", 4.0f);
        play (*p, 0.01, { { 0, 60 } });
        std::set<int> dividers;

        for (int f = 0; f < 12; ++f)
        {
            play (*p, 0.02, {});
            const auto& chip = p->getPokeyPlayer().bank().chip (0);
            dividers.insert (chip.readRegister (Pokey::audf (0)) | (chip.readRegister (Pokey::audf (1)) << 8));
        }

        check (dividers.size() == 3, "arpeggio Major: tre divisori a 16 bit");
    }

    {
        // PAL e NTSC: il clock e i fotogrammi
        auto p = makePokey (1, 0);
        const auto pal = p->getPokeyPlayer().frameLength();
        set (*p, "pk_clock", 1.0f);
        play (*p, 0.02, {});
        check (pal == 960 && p->getPokeyPlayer().frameLength() == 800
                   && std::abs (p->getPokeyPlayer().bank().getClock() - PokeyClock::ntsc) < 1.0,
               "PAL 50 fotogrammi, NTSC 60 e il suo clock");
    }

    {
        // Suona di serie, e un accordo in LAYER non arriva al tetto
        auto p = makePokey (2, 1);
        const auto one = play (*p, 0.5, { { 0, 60 } });
        auto q = makePokey (2, 1);

        for (int v = 0; v < 3; ++v)
            set (*q, "pk" + juce::String (v + 1) + "_on", 1.0f);

        const auto chord = play (*q, 1.0, { { 0, 48 }, { 0, 55 }, { 0, 60 }, { 0, 64 } });
        float peak = 0.0f;

        for (const auto s : chord.left)
            peak = std::max (peak, std::abs (s));

        check (rms (one.left, 4800, 24000) > 0.02 && peak < 0.95, "di serie suona; quattro note in LAYER, picco " + juce::String (peak, 2));
    }

    {
        // Da ascoltare (44.1 kHz)
        static constexpr double wavRate = TestAudio::sampleRate;
        bool written = true;
        std::vector<float> all;
        const auto silence = std::vector<float> ((size_t) (0.5 * wavRate), 0.0f);

        auto save = [&] (const juce::String& name, const std::vector<float>& samples)
        {
            written = TestAudio::writeWav (name, samples) && written;
            all.insert (all.end(), samples.begin(), samples.end());
            all.insert (all.end(), silence.begin(), silence.end());
        };

        // Una sequenza di note: (inizio in sedicesimi, nota, lunghezza in sedicesimi), a 125 BPM
        using Steps = std::vector<std::tuple<int, int, int>>;
        auto events = [] (const Steps& steps)
        {
            std::vector<std::pair<int, int>> out;
            const auto sixteenth = wavRate * 60.0 / 125.0 / 4.0;

            for (const auto& [start, note, length] : steps)
            {
                out.push_back ({ (int) (start * sixteenth), note });
                out.push_back ({ (int) ((start + length) * sixteenth) - 64, -note });
            }

            std::sort (out.begin(), out.end());
            return out;
        };

        // 1. Una melodia intonata a 16 bit, Pure, col vibrato
        {
            auto p = makePokey (1, 0, 1, wavRate);
            set (*p, "pk1_vibrato", 25.0f);
            set (*p, "pk1_decay", 600.0f);
            const Steps melody { { 0, 72, 4 }, { 4, 74, 2 }, { 6, 76, 2 }, { 8, 79, 6 }, { 14, 76, 2 }, { 16, 74, 4 }, { 20, 72, 4 },
                                 { 24, 71, 4 }, { 28, 72, 8 } };
            save ("pokey-player-01-melody-16bit", play (*p, 4.5, events (melody), wavRate).left);
        }

        // 2. Il basso Buzz a 16 bit (il "motore" dell'Atari), intonato
        {
            auto p = makePokey (1, 0, 1, wavRate);
            set (*p, "pk1_distortion", 1.0f);
            set (*p, "pk1_sustain", 12.0f);
            set (*p, "pk1_release", 80.0f);
            Steps bass;
            const int line[] { 36, 36, 48, 36, 39, 39, 51, 39, 41, 41, 53, 41, 34, 34, 46, 34 };

            for (int i = 0; i < 16; ++i)
                bass.push_back ({ i * 2, line[i], 2 });

            save ("pokey-player-02-buzz-bass", play (*p, 4.2, events (bass), wavRate).left);
        }

        // 3. Accordi a 8 bit su quattro chip (LAYER), stonati come sull'Atari, e Gritty
        {
            auto p = makePokey (0, 1, 4, wavRate);
            set (*p, "pk1_decay", 900.0f);
            set (*p, "pk1_sustain", 6.0f);
            Steps chords;

            for (const auto& [at, root] : { std::pair { 0, 60 }, { 8, 57 }, { 16, 53 }, { 24, 55 } })
                for (const auto interval : { 0, 4, 7, 12 })
                    chords.push_back ({ at, root + (root == 57 && interval == 4 ? 3 : interval), 7 });

            auto first = play (*p, 4.0, events (chords), wavRate).left;
            set (*p, "pk1_distortion", 2.0f);
            const auto second = play (*p, 4.0, events (chords), wavRate).left;
            first.insert (first.end(), second.begin(), second.end());
            save ("pokey-player-03-chords-8bit", first);
        }

        // 4. Il pad col filtro (lo spostamento 1: il "phaser" lento), due voci
        {
            auto p = makePokey (3, 1, 2, wavRate);
            set (*p, "pk1_attack", 300.0f);
            set (*p, "pk1_release", 800.0f);
            set (*p, "pk1_sustain", 13.0f);
            set (*p, "pk_filter_shift", 1.0f);
            const Steps pad { { 0, 64, 15 }, { 0, 67, 15 }, { 16, 62, 15 }, { 16, 65, 15 } };
            save ("pokey-player-04-filter-pad", play (*p, 5.0, events (pad), wavRate).left);
        }

        // 5. La batteria, tre strumenti suonati a parte e sommati: cassa (Pure a 16 bit che scende, col colpo di rumore),
        // rullante (Noise), hi-hat (Crackle corto)
        {
            Steps kick, snare, hat;

            for (int bar = 0; bar < 2; ++bar)
                for (int s = 0; s < 16; ++s)
                {
                    const auto at = bar * 16 + s;

                    if (s % 4 == 0)       kick.push_back ({ at, 48, 1 });
                    else if (s % 8 == 6)  snare.push_back ({ at, 72, 1 });

                    if (s % 2 == 1)       hat.push_back ({ at, 96, 1 });
                }

            auto drum = [&] (const Steps& steps, int distortion, float decay, float volume, float slide)
            {
                auto p = makePokey (1, 0, 1, wavRate);
                set (*p, "pk1_distortion", (float) distortion);
                set (*p, "pk1_decay", decay);
                set (*p, "pk1_sustain", 0.0f);
                set (*p, "pk1_release", 0.0f);
                set (*p, "pk1_volume", volume);

                if (slide > 0.0f)
                {
                    set (*p, "pk1_slide", slide);
                    set (*p, "pk1_slide_time", 120.0f);
                    set (*p, "pk1_noise_hit", 1.0f);
                }

                return play (*p, 4.2, events (steps), wavRate).left;
            };

            auto mix = drum (kick, 0, 220.0f, 15.0f, 24.0f);
            const auto s = drum (snare, 4, 180.0f, 12.0f, 0.0f);
            const auto h = drum (hat, 5, 50.0f, 6.0f, 0.0f);

            for (size_t n = 0; n < mix.size(); ++n)
                mix[n] = 0.8f * (mix[n] + s[n] + h[n]);

            save ("pokey-player-05-drums", mix);
        }

        written = TestAudio::writeWav ("pokey-player-all", all) && written;
        check (written, "WAV del player di POKEY scritti in test-wav/");
    }
}
