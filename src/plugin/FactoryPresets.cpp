#include "ImplantParams.h"
#include "ImplantPresets.h"
#include "PlayerTricks.h"
#include "../chips/ChipDsp.h"
#include "../patch/Patchbay.h"

#include <cmath>

// I preset di fabbrica di IMPLANT e Generate.
// Ogni preset si scrive con un piccolo "costruttore" per chip (Sid, Ay, Pa, Pk): parte da Init con tutte le voci spente e
// accende quello che serve. I tempi del SID sono i suoi 16 gradini (0 = 2 ms … 15 = 8 s per l'attack; 0 = 6 ms … 15 =
// 24 s per decay e release), quelli dell'AY e di Paula in millisecondi.
// Intorno al chip (la patchbay): envFilter (il filtro della patchbay aperto dal suo inviluppo), lfoFilter (mosso
// dall'LFO), tremolo (l'LFO sul VCA). Il chip resta com'è: la patchbay lavora dopo.
// I campioni di Paula di fabbrica non sono file: si sintetizzano qui (archi, coro, piano, batteria...) a 16574 Hz e
// diventano 8 bit come un WAV caricato. Quelli intonati sono un Do centrale; i loop durano un numero intero di periodi,
// così girano senza scatti.
namespace ImplantPresets
{
    namespace
    {
        using namespace ImplantParams;
        constexpr double twoPi = 2.0 * ChipDsp::pi;

        enum { chipModule = Patchbay::chip, keysModule = Patchbay::keys, oscModule = Patchbay::oscillator, filterModule = Patchbay::filter,
               envModule = Patchbay::envelope, vcaModule = Patchbay::vca, lfoModule = Patchbay::lfo, outModule = Patchbay::output };

        enum LfoShape { sine, triangle, saw, square, random };

        template <typename Self>
        struct Builder
        {
            Preset p;

            Self& self() { return static_cast<Self&> (*this); }
            Self& set (const juce::String& id, float value) { p.values[id] = value; return self(); }

            Self& mono()  { return set ("play_mode", 0.0f); }
            Self& layer() { return set ("play_mode", 1.0f); }
            Self& poly()  { return set ("play_mode", 2.0f); }
            Self& chips (int n) { return set ("chips", (float) n); }

            Self& cable (int fromModule, int fromPort, int toModule, int toPort)
            {
                p.cables.push_back ({ fromModule, fromPort, toModule, toPort });
                return self();
            }

            // Il filtro della patchbay dopo il chip, aperto dal suo inviluppo (amount: 1 = 5 ottave)
            Self& envFilter (float cutoff, float resonance, float amount, float a, float d, float s, float r)
            {
                cable (vcaModule, 0, outModule, 0);
                set ("patch_filter_cutoff", cutoff).set ("patch_filter_resonance", resonance).set ("patch_filter_mod_amount", amount);
                return set ("patch_envelope_attack", a).set ("patch_envelope_decay", d).set ("patch_envelope_sustain", s).set ("patch_envelope_release", r);
            }

            // Il filtro della patchbay dopo il chip, mosso dall'LFO
            Self& lfoFilter (float cutoff, float resonance, float amount, float rate, LfoShape shape = sine)
            {
                cable (vcaModule, 0, outModule, 0).cable (lfoModule, 0, filterModule, 1);
                set ("patch_filter_cutoff", cutoff).set ("patch_filter_resonance", resonance).set ("patch_filter_mod_amount", amount);
                return set ("patch_lfo_rate", rate).set ("patch_lfo_shape", (float) shape);
            }

            // Il volume mosso dall'LFO (depth fino a 0,5)
            Self& tremolo (float rate, float depth, LfoShape shape = sine)
            {
                cable (chipModule, 9, vcaModule, 0).cable (lfoModule, 0, vcaModule, 1).cable (vcaModule, 0, outModule, 0);
                set ("patch_vca_level", 1.0f - depth).set ("patch_vca_cv_amount", depth);
                return set ("patch_lfo_rate", rate).set ("patch_lfo_shape", (float) shape);
            }

            Self& level (float outputLevel) { return set ("patch_output_level", outputLevel); }

            // I trucchi da player (vedi PlayerTricks). Le voci contano da 1; Self::prefix dà il nome delle manopole della voce
            Self& arp (int chord, int speed = 1)               { return set ("arp_chord", (float) chord).set ("arp_speed", (float) speed); }
            Self& vibratoShape (float rate, float delayMs)     { return set ("vibrato_rate", rate).set ("vibrato_delay", delayMs); }
            Self& glide (float ms)                             { return set ("glide", ms); }
            Self& vibrato (int v, int cents)                   { return set (Self::prefix (v - 1) + "vibrato", (float) cents); }
            Self& noArp (int v)                                { return set (Self::prefix (v - 1) + "arp", 0.0f); }
            Self& slide (int v, int semitones, float ms)
            {
                return set (Self::prefix (v - 1) + "slide", (float) semitones).set (Self::prefix (v - 1) + "slide_time", ms);
            }

            operator Preset() const { return p; }
        };

        // ---------------- SID ----------------

        struct Sid : Builder<Sid>
        {
            Sid (const char* name, const char* category, const char* description)
            {
                p.name = name; p.chip = "SID"; p.category = category; p.description = description;

                for (int v = 0; v < 3; ++v)
                    set (voiceId (v, "on"), 0.0f).set (voiceId (v, "pulse"), 0.0f).set (voiceId (v, "sawtooth"), 0.0f).set (voiceId (v, "fine"), 0.0f);
            }

            // waves: T triangolo, S dente di sega, P impulso, N rumore (anche insieme: le forme combinate)
            Sid& voice (int v, const char* waves, int a, int d, int s, int r)
            {
                const juce::String w (waves);
                --v;
                set (voiceId (v, "on"), 1.0f);
                set (voiceId (v, "triangle"), w.containsChar ('T') ? 1.0f : 0.0f);
                set (voiceId (v, "sawtooth"), w.containsChar ('S') ? 1.0f : 0.0f);
                set (voiceId (v, "pulse"), w.containsChar ('P') ? 1.0f : 0.0f);
                set (voiceId (v, "noise"), w.containsChar ('N') ? 1.0f : 0.0f);
                return set (voiceId (v, "attack"), (float) a).set (voiceId (v, "decay"), (float) d)
                      .set (voiceId (v, "sustain"), (float) s).set (voiceId (v, "release"), (float) r);
            }

            // Una voce spenta che gira lo stesso: la sorgente di sync e ring (la voce 3 per la 1, la 1 per la 2, la 2 per la 3)
            Sid& source (int v, int transpose, int cents = 0) { return tune (v, transpose, cents); }

            Sid& pw (int v, int width)                 { return set (voiceId (v - 1, "pulse_width"), (float) width); }
            Sid& tune (int v, int semitones, int cents = 0)
            {
                return set (voiceId (v - 1, "transpose"), (float) semitones).set (voiceId (v - 1, "fine"), (float) cents);
            }
            Sid& sync (int v)  { return set (voiceId (v - 1, "sync"), 1.0f); }
            Sid& ring (int v)  { return set (voiceId (v - 1, "ring"), 1.0f); }

            // Il filtro del chip: le voci che ci passano ("12"), i modi ("L", "B", "H", anche insieme), cutoff 0-2047, risonanza 0-15
            Sid& filter (const char* voices, const char* modes, int cutoff, int resonance)
            {
                const juce::String v (voices), m (modes);

                for (int i = 0; i < 3; ++i)
                    set (voiceId (i, "filter"), v.containsChar ((juce::juce_wchar) ('1' + i)) ? 1.0f : 0.0f);

                set ("lowpass", m.containsChar ('L') ? 1.0f : 0.0f).set ("bandpass", m.containsChar ('B') ? 1.0f : 0.0f)
                    .set ("highpass", m.containsChar ('H') ? 1.0f : 0.0f);
                return set ("cutoff", (float) cutoff).set ("resonance", (float) resonance);
            }

            static juce::String prefix (int v) { return voiceId (v, ""); }
            Sid& noiseHit (int v, int frames)            { return set (voiceId (v - 1, "noise_hit"), (float) frames); }
            Sid& pwm (int v, int depth, float rate)      { return set (voiceId (v - 1, "pwm"), (float) depth).set (voiceId (v - 1, "pwm_rate"), rate); }
            Sid& sweep (int amount, float ms)            { return set ("filter_sweep", (float) amount).set ("filter_sweep_time", ms); }

            Sid& m6581()          { return set ("model", 1.0f); }
            Sid& ntsc()           { return set ("clock", 1.0f); }
            Sid& volume (int v)   { return set ("volume", (float) v); }
            Sid& voice3Off()      { return set ("voice3off", 1.0f); }
        };

        // ---------------- AY ----------------

        struct Ay : Builder<Ay>
        {
            Ay (const char* name, const char* category, const char* description)
            {
                p.name = name; p.chip = "AY"; p.category = category; p.description = description;
                set ("chip", 1.0f);

                for (int v = 0; v < 3; ++v)
                    set (ayVoiceId (v, "on"), 0.0f);
            }

            // mix: T quadra, N rumore, B buzz (l'inviluppo hardware al posto del volume)
            Ay& voice (int v, const char* mix, int volume, float a, float d, int s, float r)
            {
                const juce::String m (mix);
                --v;
                set (ayVoiceId (v, "on"), 1.0f);
                set (ayVoiceId (v, "tone"), m.containsChar ('T') ? 1.0f : 0.0f);
                set (ayVoiceId (v, "noise"), m.containsChar ('N') ? 1.0f : 0.0f);
                set (ayVoiceId (v, "buzz"), m.containsChar ('B') ? 1.0f : 0.0f);
                set (ayVoiceId (v, "volume"), (float) volume);
                return set (ayVoiceId (v, "attack"), a).set (ayVoiceId (v, "decay"), d).set (ayVoiceId (v, "sustain"), (float) s)
                      .set (ayVoiceId (v, "release"), r);
            }

            Ay& tune (int v, int semitones, int cents = 0)
            {
                return set (ayVoiceId (v - 1, "transpose"), (float) semitones).set (ayVoiceId (v - 1, "fine"), (float) cents);
            }

            static juce::String prefix (int v) { return ayVoiceId (v, ""); }
            Ay& noiseHit (int v, int frames)  { return set (ayVoiceId (v - 1, "noise_hit"), (float) frames); }

            Ay& noise (int period)            { return set ("ay_noise", (float) period); }
            Ay& buzz (int shape, int octave)  { return set ("ay_shape", (float) shape).set ("ay_buzz_octave", (float) octave); }
            Ay& machine (int m)               { return set ("ay_clock", (float) m); } // 0 Spectrum 128, 1 CPC, 2 MSX, 3 Atari ST
            Ay& ym()                          { return set ("ay_model", 1.0f); }
            Ay& frames60()                    { return set ("ay_frame_rate", 1.0f); }
        };

        // ---------------- POKEY ----------------

        enum PokeyDistortion { pure, buzz, gritty, rough, noise, crackle };
        enum PokeyLayout { eightBit, sixteenBit, mixed, filtered };

        struct Pk : Builder<Pk>
        {
            Pk (const char* name, const char* category, const char* description)
            {
                p.name = name; p.chip = "POKEY"; p.category = category; p.description = description;
                set ("chip", 3.0f);

                for (int v = 0; v < 4; ++v)
                    set (pokeyVoiceId (v, "on"), 0.0f);
            }

            // Una voce: la distorsione, il volume (0-15), l'inviluppo software (ms, sustain 0-15)
            Pk& voice (int v, PokeyDistortion d, int volume, float a, float dms, int s, float r)
            {
                --v;
                set (pokeyVoiceId (v, "on"), 1.0f).set (pokeyVoiceId (v, "distortion"), (float) d).set (pokeyVoiceId (v, "volume"), (float) volume);
                return set (pokeyVoiceId (v, "attack"), a).set (pokeyVoiceId (v, "decay"), dms).set (pokeyVoiceId (v, "sustain"), (float) s)
                      .set (pokeyVoiceId (v, "release"), r);
            }

            Pk& tune (int v, int semitones, int cents = 0)
            {
                return set (pokeyVoiceId (v - 1, "transpose"), (float) semitones).set (pokeyVoiceId (v - 1, "fine"), (float) cents);
            }

            static juce::String prefix (int v) { return pokeyVoiceId (v, ""); }
            Pk& noiseHit (int v, int frames) { return set (pokeyVoiceId (v - 1, "noise_hit"), (float) frames); }

            Pk& layout (PokeyLayout l) { return set ("pk_layout", (float) l); }
            Pk& slow()                 { return set ("pk_base", 1.0f); }  // le voci a 8 bit a 15 kHz
            Pk& poly9()                { return set ("pk_poly9", 1.0f); }
            Pk& shift (int amount)     { return set ("pk_filter_shift", (float) amount); }
            Pk& ntsc()                 { return set ("pk_clock", 1.0f); }
        };

        // ---------------- Paula ----------------

        struct Pa : Builder<Pa>
        {
            Pa (const char* name, const char* category, const char* description)
            {
                p.name = name; p.chip = "Paula"; p.category = category; p.description = description;
                set ("chip", 2.0f);

                for (int c = 0; c < 4; ++c)
                    set (paulaVoiceId (c, "on"), 0.0f);
            }

            // Un canale con una forma di fabbrica (A = 1). Volume 0-64, sustain 0-64
            Pa& channel (int c, const char* wave, int volume, float a, float d, int s, float r)
            {
                const auto index = PaulaSamples::waveNames().indexOf (wave);
                jassert (index >= 0);
                return voice (c, (float) index, volume, a, d, s, r);
            }

            // Un canale col suo campione (sintetizzato qui)
            Pa& sample (int c, PaulaSamples::Sample sample, int volume, float a, float d, int s, float r)
            {
                p.samples.push_back ({ c - 1, std::move (sample) });
                return voice (c, (float) PaulaSamples::numWaves(), volume, a, d, s, r);
            }

            Pa& tune (int c, int semitones, int cents = 0)
            {
                return set (paulaVoiceId (c - 1, "transpose"), (float) semitones).set (paulaVoiceId (c - 1, "fine"), (float) cents);
            }

            static juce::String prefix (int c) { return paulaVoiceId (c, ""); }

            Pa& a1200()          { return set ("pa_model", 1.0f); }
            Pa& ntsc()           { return set ("pa_clock", 1.0f); }
            Pa& led()            { return set ("pa_led", 1.0f); }
            Pa& width (float w)  { return set ("pa_width", w); }

        private:
            Pa& voice (int c, float wave, int volume, float a, float d, int s, float r)
            {
                --c;
                set (paulaVoiceId (c, "on"), 1.0f).set (paulaVoiceId (c, "wave"), wave).set (paulaVoiceId (c, "volume"), (float) volume);
                return set (paulaVoiceId (c, "attack"), a).set (paulaVoiceId (c, "decay"), d).set (paulaVoiceId (c, "sustain"), (float) s)
                      .set (paulaVoiceId (c, "release"), r);
            }
        };

        // ---------------- I campioni di Paula, sintetizzati ----------------

        constexpr double rate = PaulaSamples::userRate;
        constexpr double middleC = 261.6255653;

        // Per i loop: 25340 campioni = 400 periodi esatti di 261,62 Hz (il Do centrale, a 0,04 cent)
        constexpr int loopLength = 25340, loopCycles = 400;

        PaulaSamples::Sample finish (const char* name, std::vector<float> sound, bool loops)
        {
            return PaulaSamples::convert (name, sound, rate, 0, loops ? (int64_t) sound.size() : 0, false);
        }

        // Un suono di parziali armoniche che girano in loop: per ogni voce (spostata di qualche periodo sul loop, per il
        // coro) l'ampiezza di ogni armonica
        std::vector<float> additiveLoop (std::initializer_list<int> cycleOffsets, const std::function<double (int harmonic, double hz)>& amplitude)
        {
            std::vector<double> sum ((size_t) loopLength, 0.0);
            juce::Random phases (0x1a2b);

            for (const auto offset : cycleOffsets)
            {
                const auto cycles = loopCycles + offset;
                const auto hz = cycles * rate / loopLength;

                for (int h = 1; h * hz < 7000.0; ++h)
                {
                    const auto a = amplitude (h, h * hz);

                    if (a < 1.0e-4)
                        continue;

                    const auto phase = phases.nextDouble() * twoPi;
                    const auto step = twoPi * h * cycles / loopLength;

                    for (int n = 0; n < loopLength; ++n)
                        sum[(size_t) n] += a * std::sin (step * n + phase);
                }
            }

            std::vector<float> out (sum.begin(), sum.end());
            return out;
        }

        double formant (double hz, double centre, double width) { return std::exp (-std::pow ((hz - centre) / width, 2.0)); }

        PaulaSamples::Sample makeStrings()
        {
            return finish ("Strings", additiveLoop ({ 0, 1, -1 }, [] (int h, double) { return std::pow ((double) h, -1.25); }), true);
        }

        PaulaSamples::Sample makeChoir()
        {
            // Una "a": formanti a 700, 1220, 2600 Hz
            return finish ("Choir", additiveLoop ({ 0, 2, -2 }, [] (int h, double hz)
            {
                return (formant (hz, 700.0, 160.0) + 0.6 * formant (hz, 1220.0, 180.0) + 0.25 * formant (hz, 2600.0, 260.0) + 0.04) / std::sqrt ((double) h);
            }), true);
        }

        PaulaSamples::Sample makeWarmPad()
        {
            return finish ("Warm pad", additiveLoop ({ 0, 1, -1, 3 }, [] (int h, double)
            {
                return (h % 2 == 1 ? 1.0 : 0.45) / (h * (1.0 + h * h / 30.0));
            }), true);
        }

        // Un colpo di parziali che si spengono: (rapporto con la fondamentale, ampiezza, secondi per scendere di 60 dB)
        struct Partial { double ratio, amplitude, decay; };

        std::vector<float> struck (double hz, double seconds, std::initializer_list<Partial> partials, double attackMs = 2.0)
        {
            const auto count = (size_t) (seconds * rate);
            std::vector<float> out (count, 0.0f);

            for (const auto& partial : partials)
            {
                if (partial.ratio * hz > 7000.0)
                    continue;

                const auto fall = std::log (1000.0) / partial.decay;

                for (size_t n = 0; n < count; ++n)
                {
                    const auto t = (double) n / rate;
                    const auto rise = std::min (1.0, t * 1000.0 / attackMs);
                    out[n] += (float) (partial.amplitude * rise * std::exp (-fall * t) * std::sin (twoPi * partial.ratio * hz * t));
                }
            }

            return out;
        }

        PaulaSamples::Sample makePiano()
        {
            // Un poco stirate in alto, come le corde vere; un colpo di martelletto all'inizio
            auto sound = struck (middleC, 2.0, { { 1.0, 1.0, 1.8 }, { 2.001, 0.55, 1.3 }, { 3.004, 0.35, 1.0 }, { 4.008, 0.22, 0.8 },
                                                 { 5.013, 0.14, 0.6 }, { 6.02, 0.1, 0.5 }, { 7.03, 0.06, 0.4 }, { 8.04, 0.05, 0.35 } });
            juce::Random noise (7);

            for (size_t n = 0; n < 160; ++n)
                sound[n] += (float) ((noise.nextDouble() * 2.0 - 1.0) * 0.25 * (1.0 - n / 160.0));

            return finish ("Piano", sound, false);
        }

        PaulaSamples::Sample makeGuitar()
        {
            // Pizzicata a un quinto della corda: le armoniche multiple di 5 mancano
            std::vector<Partial> partials;

            for (int h = 1; h <= 20; ++h)
                partials.push_back ({ (double) h, std::abs (std::sin (h * ChipDsp::pi * 0.2)) / h, 2.2 / (1.0 + 0.35 * h) });

            auto sound = std::vector<float> ((size_t) (1.8 * rate), 0.0f);

            for (const auto& partial : partials)
            {
                const auto one = struck (middleC, 1.8, { partial }, 0.5);

                for (size_t n = 0; n < sound.size(); ++n)
                    sound[n] += one[n];
            }

            return finish ("Guitar", sound, false);
        }

        PaulaSamples::Sample makeMarimba()
        {
            return finish ("Marimba", struck (middleC, 1.0, { { 1.0, 1.0, 0.7 }, { 3.93, 0.4, 0.25 }, { 9.8, 0.15, 0.08 } }, 1.0), false);
        }

        PaulaSamples::Sample makeBell()
        {
            // FM: la portante e la modulante a 3,5 volte, l'indice che scende
            const auto count = (size_t) (3.0 * rate);
            std::vector<float> out (count);

            for (size_t n = 0; n < count; ++n)
            {
                const auto t = (double) n / rate;
                const auto index = 0.6 + 3.5 * std::exp (-t * 3.0);
                out[n] = (float) (std::exp (-t * 1.6) * std::sin (twoPi * middleC * t + index * std::sin (twoPi * middleC * 3.5 * t)));
            }

            return finish ("Bell", out, false);
        }

        PaulaSamples::Sample makeOrchestraHit()
        {
            // Un accordo di Do maggiore di ottoni e archi, tutto insieme, con un soffio di rumore
            const auto count = (size_t) (0.9 * rate);
            std::vector<float> out (count, 0.0f);
            juce::Random noise (11);

            for (const auto ratio : { 0.5, 1.0, 1.2599, 1.4983, 2.0 })
                for (int h = 1; h * ratio * middleC < 6000.0; ++h)
                    for (size_t n = 0; n < count; ++n)
                    {
                        const auto t = (double) n / rate;
                        out[n] += (float) (std::sin (twoPi * h * ratio * middleC * t) / h * std::exp (-t * (3.0 + h * 0.4)));
                    }

            for (size_t n = 0; n < count; ++n)
                out[n] += (float) ((noise.nextDouble() * 2.0 - 1.0) * 1.2 * std::exp (-(double) n / rate * 25.0));

            return finish ("Orchestra hit", out, false);
        }

        // ---- Batteria ----

        // Un filtro a due poli semplice, per colorare il rumore (passa-banda o passa-alto)
        struct TwoPole
        {
            double b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;

            static TwoPole band (double hz, double q)
            {
                TwoPole f;
                const auto w = twoPi * hz / rate, alpha = std::sin (w) / (2.0 * q), a0 = 1.0 + alpha;
                f.b0 = alpha / a0; f.b1 = 0; f.b2 = -alpha / a0; f.a1 = -2.0 * std::cos (w) / a0; f.a2 = (1.0 - alpha) / a0;
                return f;
            }

            static TwoPole high (double hz)
            {
                TwoPole f;
                const auto w = twoPi * hz / rate, alpha = std::sin (w) / (2.0 * 0.707), c = std::cos (w), a0 = 1.0 + alpha;
                f.b0 = (1.0 + c) / 2.0 / a0; f.b1 = -(1.0 + c) / a0; f.b2 = f.b0; f.a1 = -2.0 * c / a0; f.a2 = (1.0 - alpha) / a0;
                return f;
            }

            double process (double x)
            {
                const auto y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
                x2 = x1; x1 = x; y2 = y1; y1 = y;
                return y;
            }
        };

        PaulaSamples::Sample makeKick()
        {
            const auto count = (size_t) (0.5 * rate);
            std::vector<float> out (count);
            double phase = 0.0;

            for (size_t n = 0; n < count; ++n)
            {
                const auto t = (double) n / rate;
                const auto hz = 45.0 + 140.0 * std::exp (-t * 28.0);
                phase += twoPi * hz / rate;
                out[n] = (float) (std::sin (phase) * std::exp (-t * 7.0) + (n < 40 ? 0.4 * (1.0 - n / 40.0) : 0.0));
            }

            return finish ("Kick", out, false);
        }

        PaulaSamples::Sample makeSnare()
        {
            const auto count = (size_t) (0.35 * rate);
            std::vector<float> out (count);
            juce::Random noise (3);
            auto colour = TwoPole::band (3000.0, 0.6);

            for (size_t n = 0; n < count; ++n)
            {
                const auto t = (double) n / rate;
                const auto body = (std::sin (twoPi * 190.0 * t) + 0.5 * std::sin (twoPi * 330.0 * t)) * std::exp (-t * 30.0);
                const auto rattle = colour.process (noise.nextDouble() * 2.0 - 1.0) * 2.5 * std::exp (-t * 14.0);
                out[n] = (float) (0.7 * body + rattle);
            }

            return finish ("Snare", out, false);
        }

        PaulaSamples::Sample makeHat (bool open)
        {
            const auto count = (size_t) ((open ? 0.6 : 0.12) * rate);
            std::vector<float> out (count);
            juce::Random noise (5);
            auto bright = TwoPole::high (6000.0);

            for (size_t n = 0; n < count; ++n)
            {
                const auto t = (double) n / rate;
                out[n] = (float) (bright.process (noise.nextDouble() * 2.0 - 1.0) * std::exp (-t * (open ? 7.0 : 45.0)));
            }

            return finish (open ? "Open hat" : "Closed hat", out, false);
        }

        PaulaSamples::Sample makeClap()
        {
            const auto count = (size_t) (0.4 * rate);
            std::vector<float> out (count);
            juce::Random noise (9);
            auto colour = TwoPole::band (1200.0, 1.2);

            for (size_t n = 0; n < count; ++n)
            {
                const auto t = (double) n / rate;
                double envelope = 0.8 * std::exp (-std::max (0.0, t - 0.03) * 18.0) * (t >= 0.03 ? 1.0 : 0.0);

                for (const auto burst : { 0.0, 0.011, 0.022 })
                    if (t >= burst)
                        envelope += std::exp (-(t - burst) * 250.0);

                out[n] = (float) (colour.process (noise.nextDouble() * 2.0 - 1.0) * envelope);
            }

            return finish ("Clap", out, false);
        }

        PaulaSamples::Sample makeTom()
        {
            const auto count = (size_t) (0.6 * rate);
            std::vector<float> out (count);
            double phase = 0.0;

            for (size_t n = 0; n < count; ++n)
            {
                const auto t = (double) n / rate;
                phase += twoPi * (middleC * 0.5 + 40.0 * std::exp (-t * 15.0)) / rate;
                out[n] = (float) (std::sin (phase) * std::exp (-t * 6.0));
            }

            return finish ("Tom", out, false);
        }

        // Ognuno si sintetizza una volta sola, anche se lo usano più canali e più preset
        template <PaulaSamples::Sample (*make)()>
        const PaulaSamples::Sample& once()
        {
            static const auto sample = make();
            return sample;
        }

        const PaulaSamples::Sample& strings() { return once<makeStrings>(); }
        const PaulaSamples::Sample& choir() { return once<makeChoir>(); }
        const PaulaSamples::Sample& warmPad() { return once<makeWarmPad>(); }
        const PaulaSamples::Sample& piano() { return once<makePiano>(); }
        const PaulaSamples::Sample& guitar() { return once<makeGuitar>(); }
        const PaulaSamples::Sample& marimba() { return once<makeMarimba>(); }
        const PaulaSamples::Sample& bell() { return once<makeBell>(); }
        const PaulaSamples::Sample& orchestraHit() { return once<makeOrchestraHit>(); }
        const PaulaSamples::Sample& kick() { return once<makeKick>(); }
        const PaulaSamples::Sample& snare() { return once<makeSnare>(); }
        const PaulaSamples::Sample& clap() { return once<makeClap>(); }
        const PaulaSamples::Sample& tom() { return once<makeTom>(); }
        PaulaSamples::Sample makeClosedHat() { return makeHat (false); }
        PaulaSamples::Sample makeOpenHat() { return makeHat (true); }
        const PaulaSamples::Sample& hat (bool open) { return open ? once<makeOpenHat>() : once<makeClosedHat>(); }

        // ---------------- I preset ----------------

        const char* lead = "Lead";
        const char* bass = "Bass";
        const char* pad = "Pad";
        const char* keys = "Keys & Plucks";
        const char* drums = "Drums";
        const char* fx = "FX";

        void addSid (std::vector<Preset>& list)
        {
            // Lead
            list.push_back (Sid ("Breadbin Lead", lead, "Pulse and a detuned saw through the 8580 low-pass").mono().vibrato (1, 25).vibrato (2, 25).vibratoShape (5.5f, 280.0f)
                                .voice (1, "P", 0, 9, 12, 8).pw (1, 1400).voice (2, "S", 0, 9, 10, 8).tune (2, 0, 9)
                                .filter ("12", "L", 1300, 6));
            list.push_back (Sid ("Sync Scream", lead, "Voice 1 hard-synced to voice 3 an octave and a fifth below").mono().glide (70.0f).vibrato (1, 20).vibratoShape (6.0f, 300.0f)
                                .voice (1, "S", 0, 9, 13, 8).tune (1, 19).sync (1).source (3, 0));
            list.push_back (Sid ("Ring Glass", lead, "Ring-modulated triangle: a metallic, glassy line").mono().vibrato (1, 18).vibratoShape (5.0f, 200.0f)
                                .voice (1, "T", 0, 10, 12, 9).ring (1).source (3, 5, 31).voice (2, "T", 2, 9, 8, 8).tune (2, 12));
            list.push_back (Sid ("Square Hero", lead, "Square wave with an octave above, bright and simple").mono().vibrato (1, 30).vibrato (2, 30).vibratoShape (5.5f, 250.0f)
                                .voice (1, "P", 0, 8, 13, 7).voice (2, "P", 0, 8, 7, 7).tune (2, 12, 4));
            list.push_back (Sid ("6581 Grit", lead, "Saw and pulse through the 6581's growling band-pass").mono().glide (50.0f).pwm (2, 700, 0.9f).m6581()
                                .voice (1, "S", 0, 9, 13, 8).voice (2, "P", 0, 9, 11, 8).pw (2, 900).tune (2, -12, 6)
                                .filter ("12", "LB", 820, 12));
            list.push_back (Sid ("Hollow Flute", lead, "Triangles with a soft attack").mono().vibrato (1, 22).vibrato (2, 22).vibratoShape (4.8f, 350.0f)
                                .voice (1, "T", 4, 9, 13, 9).voice (2, "T", 5, 9, 6, 9).tune (2, 12, 3));
            list.push_back (Sid ("Saw Brass", lead, "Three saws, the patchbay filter opening on each note").mono()
                                .voice (1, "S", 1, 9, 13, 8).voice (2, "S", 1, 9, 12, 8).tune (2, 0, 11).voice (3, "S", 1, 9, 10, 8).tune (3, -12, -6)
                                .envFilter (500.0f, 0.25f, 0.55f, 40.0f, 500.0f, 0.45f, 300.0f));
            list.push_back (Sid ("Breathy Pulse", lead, "A narrow pulse with a whisper of filtered noise").mono().pwm (1, 900, 0.7f).vibrato (1, 15).vibratoShape (5.0f, 400.0f)
                                .voice (1, "P", 1, 9, 12, 9).pw (1, 2700).voice (2, "N", 3, 8, 5, 8).tune (2, 24)
                                .filter ("2", "B", 1200, 8));

            // Bass
            list.push_back (Sid ("Pulse Bass", bass, "The classic C64 bass: pulse into a resonant low-pass").mono().pwm (1, 700, 1.6f).sweep (450, 180.0f)
                                .voice (1, "P", 0, 7, 9, 3).pw (1, 1024).tune (1, -12).filter ("1", "L", 620, 10));
            list.push_back (Sid ("6581 Saw Bass", bass, "Saw and pulse, dirty in the 6581 filter").mono().m6581()
                                .voice (1, "S", 0, 7, 10, 3).tune (1, -12).voice (2, "P", 0, 7, 9, 3).pw (2, 1800).tune (2, -12, 5)
                                .filter ("12", "L", 560, 13));
            list.push_back (Sid ("Sync Bass", bass, "A synced saw that barks").mono().glide (40.0f)
                                .voice (1, "S", 0, 6, 10, 3).tune (1, 2).sync (1).source (3, -12).filter ("1", "L", 900, 6));
            list.push_back (Sid ("Triangle Sub", bass, "Pure low triangle with a quiet pulse an octave down").mono()
                                .voice (1, "T", 0, 8, 14, 4).tune (1, -12).voice (2, "P", 0, 8, 6, 4).pw (2, 2048).tune (2, -24));
            list.push_back (Sid ("Funk Pluck", bass, "Short pulse with a resonant filter").mono().sweep (900, 160.0f).level (0.75f)
                                .voice (1, "P", 0, 5, 0, 2).pw (1, 1200).tune (1, -12).voice (2, "S", 0, 4, 0, 2).tune (2, -12, 4)
                                .filter ("12", "L", 980, 14));
            list.push_back (Sid ("Acid Squelch", bass, "Saw into the patchbay filter, high resonance, snappy envelope").mono().glide (90.0f)
                                .voice (1, "S", 0, 9, 12, 3).tune (1, -12)
                                .envFilter (180.0f, 0.85f, 0.6f, 2.0f, 220.0f, 0.15f, 120.0f));
            list.push_back (Sid ("Metal Bass", bass, "Ring-modulated triangle with a pulse under it").mono()
                                .voice (1, "T", 0, 7, 10, 3).tune (1, -12).ring (1).source (3, -5)
                                .voice (2, "P", 0, 7, 8, 3).pw (2, 1600).tune (2, -12));
            list.push_back (Sid ("Combined Bass", bass, "Saw and triangle together: the SID's combined waveform").mono()
                                .voice (1, "TS", 0, 8, 12, 3).tune (1, -12).voice (2, "P", 0, 8, 9, 3).pw (2, 2048).tune (2, -12, 3));

            // Pad
            list.push_back (Sid ("Breadbin Strings", pad, "Three detuned saws, slow, through the low-pass").layer().vibrato (2, 10).vibrato (3, 10).vibratoShape (4.5f, 0.0f).level (0.7f)
                                .voice (1, "S", 10, 10, 12, 10).voice (2, "S", 10, 10, 12, 10).tune (2, 0, 9)
                                .voice (3, "S", 10, 10, 12, 10).tune (3, 0, -9).filter ("123", "L", 950, 3));
            list.push_back (Sid ("Glass Pad", pad, "Triangles stacked in octave and twelfth").layer().level (0.7f)
                                .voice (1, "T", 10, 10, 13, 10).voice (2, "T", 10, 10, 10, 10).tune (2, 12, 6)
                                .voice (3, "P", 11, 10, 6, 10).pw (3, 3200).tune (3, 19));
            list.push_back (Sid ("Dark Choir", pad, "Two pulses in the 6581 band-pass, like voices").layer().pwm (1, 600, 0.35f).pwm (2, 500, 0.5f).m6581()
                                .voice (1, "P", 10, 10, 13, 10).pw (1, 3000).voice (2, "P", 10, 10, 13, 10).pw (2, 1100).tune (2, 0, 7)
                                .filter ("12", "B", 700, 9));
            list.push_back (Sid ("Slow Sweep", pad, "Saws with the patchbay filter swaying on the LFO").layer().level (0.7f)
                                .voice (1, "S", 10, 10, 12, 10).voice (2, "S", 10, 10, 12, 10).tune (2, 0, 8)
                                .voice (3, "P", 10, 10, 10, 10).tune (3, -12)
                                .lfoFilter (900.0f, 0.45f, 0.25f, 0.12f));
            list.push_back (Sid ("Organ Pad", pad, "Triangles as organ drawbars: unison, octave, twelfth").layer().level (0.7f)
                                .voice (1, "T", 9, 9, 15, 9).voice (2, "T", 9, 9, 12, 9).tune (2, 12).voice (3, "T", 9, 9, 9, 9).tune (3, 19));
            list.push_back (Sid ("Pulse Shimmer", pad, "Pulse pad with a gentle tremolo").layer().pwm (1, 1200, 0.4f).pwm (2, 900, 0.55f).level (0.7f)
                                .voice (1, "P", 9, 10, 12, 10).pw (1, 1800).voice (2, "P", 9, 10, 11, 10).pw (2, 2600).tune (2, 12, -7)
                                .tremolo (5.0f, 0.3f));

            // Keys & Plucks
            list.push_back (Sid ("Chip Piano", keys, "Pulse with a falling envelope and a triangle overtone").layer()
                                .voice (1, "P", 0, 10, 0, 9).pw (1, 1500).voice (2, "T", 0, 8, 0, 8).tune (2, 12));
            list.push_back (Sid ("Harpsichord", keys, "Saw and pulse, short and bright through the high-pass").layer()
                                .voice (1, "S", 0, 9, 0, 7).voice (2, "P", 0, 7, 0, 6).pw (2, 600).tune (2, 12).filter ("12", "LH", 600, 4));
            list.push_back (Sid ("Bell Keys", keys, "Ring-modulated triangles that ring out").layer()
                                .voice (1, "T", 0, 11, 0, 10).ring (1).source (3, 7, 12).voice (2, "T", 0, 10, 0, 9).tune (2, 24));
            list.push_back (Sid ("Saw Pluck", keys, "A saw through a resonant low-pass").layer().sweep (700, 220.0f)
                                .voice (1, "S", 0, 6, 0, 6).voice (2, "S", 0, 6, 0, 6).tune (2, 0, 7).filter ("12", "L", 1100, 7));
            list.push_back (Sid ("Chord Arp", keys, "The C64's fake chord: one voice jumping through a major chord every frame").layer()
                                .voice (1, "P", 0, 9, 10, 7).pw (1, 1200).pwm (1, 800, 1.2f).arp (4, 1));
            list.push_back (Sid ("Chip Organ", keys, "Square, octave and twelfth, on and off like a real organ").layer()
                                .voice (1, "P", 0, 0, 15, 3).voice (2, "P", 0, 0, 10, 3).tune (2, 12).voice (3, "T", 0, 0, 9, 3).tune (3, 19));

            // Drums
            list.push_back (Sid ("C64 Snare", drums, "The C64 way: two frames of noise, then a pulse falling fast, with noise under it").layer()
                                .voice (1, "P", 0, 5, 0, 5).pw (1, 2048).noiseHit (1, 2).slide (1, 12, 90.0f)
                                .voice (2, "N", 0, 6, 0, 6).tune (2, 24));
            list.push_back (Sid ("Hi-Hat", drums, "High noise through the high-pass, very short").layer()
                                .voice (1, "N", 0, 3, 0, 3).tune (1, 24).voice (2, "N", 0, 2, 0, 2).tune (2, 12).filter ("12", "H", 1500, 0));
            list.push_back (Sid ("Tom", drums, "Triangle and pulse falling fast; plays in tune with the keys").layer().slide (1, 7, 220.0f).slide (2, 7, 220.0f)
                                .voice (1, "T", 0, 7, 0, 7).voice (2, "P", 0, 5, 0, 5).pw (2, 2048).tune (2, -12));
            list.push_back (Sid ("C64 Kick", drums, "One frame of noise, then a triangle diving two octaves: the classic C64 kick").layer()
                                .voice (1, "T", 0, 7, 0, 7).tune (1, -12).noiseHit (1, 1).slide (1, 24, 110.0f)
                                .voice (2, "T", 0, 7, 0, 7).tune (2, -12, 8).slide (2, 24, 110.0f));
            list.push_back (Sid ("Clap", drums, "Noise through the resonant band-pass").layer()
                                .voice (1, "N", 0, 5, 0, 5).tune (1, 24).filter ("1", "B", 900, 10));
            list.push_back (Sid ("Cowbell", drums, "Two pulses a fifth apart, short, through the band-pass").layer()
                                .voice (1, "P", 0, 5, 0, 5).tune (1, 12).voice (2, "P", 0, 5, 0, 5).tune (2, 19, 10).filter ("12", "B", 1000, 6));

            // FX
            list.push_back (Sid ("Wind", fx, "Noise in the resonant band-pass, the patchbay filter swaying").layer()
                                .voice (1, "N", 12, 12, 15, 12).filter ("1", "B", 600, 15).lfoFilter (2500.0f, 0.3f, 0.35f, 0.2f, triangle));
            list.push_back (Sid ("Computer Talk", fx, "Random steps of the patchbay filter on a pulse, like an old computer thinking").mono().level (0.7f)
                                .voice (1, "P", 0, 9, 13, 6).pw (1, 800).voice (2, "S", 0, 9, 10, 6).tune (2, 7)
                                .lfoFilter (900.0f, 0.75f, 0.45f, 9.0f, random));
            list.push_back (Sid ("Ring Alarm", fx, "Ring modulation and a square tremolo").mono()
                                .voice (1, "T", 0, 9, 14, 6).ring (1).source (3, -7, 40).tremolo (6.0f, 0.5f, square));
            list.push_back (Sid ("Digital Rain", fx, "6581 noise at the edge of its band-pass").layer().m6581()
                                .voice (1, "N", 9, 11, 10, 11).tune (1, 12).voice (2, "N", 10, 11, 8, 11).tune (2, -12).filter ("12", "BH", 1300, 13));
            list.push_back (Sid ("Deep Space", fx, "Low saws and the filter breathing slowly").layer().vibrato (3, 35).vibratoShape (0.7f, 0.0f)
                                .voice (1, "S", 13, 12, 15, 13).tune (1, -12).voice (2, "S", 13, 12, 15, 13).tune (2, -12, 14)
                                .voice (3, "P", 13, 12, 12, 13).tune (3, 7).filter ("123", "L", 380, 15).lfoFilter (700.0f, 0.5f, 0.4f, 0.08f));
            list.push_back (Sid ("Laser", fx, "A synced pulse diving three octaves").mono()
                                .voice (1, "P", 0, 9, 0, 6).pw (1, 600).tune (1, 12).sync (1).source (3, -12).slide (1, 36, 350.0f));
        }

        void addAy (std::vector<Preset>& list)
        {
            // Lead
            list.push_back (Ay ("Spectrum Lead", lead, "The square lead of 128K games").mono().vibrato (1, 25).vibratoShape (5.5f, 280.0f)
                               .voice (1, "T", 15, 0.0f, 400.0f, 12, 200.0f));
            list.push_back (Ay ("Octave Lead", lead, "Square plus a quieter octave above").mono()
                               .voice (1, "T", 15, 0.0f, 400.0f, 12, 200.0f).voice (2, "T", 11, 0.0f, 400.0f, 10, 200.0f).tune (2, 12));
            list.push_back (Ay ("Chorus Lead", lead, "Two squares a few cents apart: they beat").mono().vibrato (1, 15).vibrato (2, 15).vibratoShape (5.0f, 200.0f)
                               .voice (1, "T", 14, 0.0f, 500.0f, 12, 250.0f).voice (2, "T", 14, 0.0f, 500.0f, 12, 250.0f).tune (2, 0, 14));
            list.push_back (Ay ("Buzz Lead", lead, "Square with the hardware envelope as a triangle wave, one octave up").mono().glide (50.0f)
                               .voice (1, "TB", 15, 0.0f, 300.0f, 13, 200.0f).buzz (10, 1));
            list.push_back (Ay ("Fifth Lead", lead, "Square and a fifth: an instant power interval").mono()
                               .voice (1, "T", 15, 0.0f, 400.0f, 12, 200.0f).voice (2, "T", 10, 0.0f, 400.0f, 9, 200.0f).tune (2, 7));
            list.push_back (Ay ("Soft Square", lead, "A gentle attack and a long release").mono().vibrato (1, 25).vibratoShape (5.0f, 350.0f)
                               .voice (1, "T", 13, 60.0f, 600.0f, 11, 500.0f));
            list.push_back (Ay ("Noisy Lead", lead, "Square with a dash of noise on the same channel").mono()
                               .voice (1, "TN", 15, 0.0f, 400.0f, 12, 200.0f).noise (3));
            list.push_back (Ay ("Atari Saw Lead", lead, "YM2149 in an Atari ST: square and a sawtooth buzz").mono().glide (60.0f).vibrato (1, 18).vibratoShape (6.0f, 300.0f).ym().machine (3)
                               .voice (1, "TB", 15, 0.0f, 300.0f, 13, 200.0f).buzz (8, 0));

            // Bass
            list.push_back (Ay ("Buzzer Bass", bass, "The famous AY bass: the hardware envelope as a sawtooth").mono()
                               .voice (1, "B", 15, 0.0f, 300.0f, 15, 80.0f).tune (1, -12).buzz (8, 0));
            list.push_back (Ay ("Triangle Buzz", bass, "The envelope as a triangle: rounder and deeper").mono()
                               .voice (1, "B", 15, 0.0f, 300.0f, 15, 80.0f).tune (1, -12).buzz (10, 0));
            list.push_back (Ay ("Square Bass", bass, "Plain square, an octave down").mono()
                               .voice (1, "T", 15, 0.0f, 300.0f, 13, 80.0f).tune (1, -12));
            list.push_back (Ay ("Sync Buzz", bass, "Square and buzz together, the envelope an octave up: a sync sound").mono().glide (40.0f)
                               .voice (1, "TB", 15, 0.0f, 300.0f, 15, 80.0f).tune (1, -12).buzz (8, 1));
            list.push_back (Ay ("Plucky Bass", bass, "A short square, falling fast").mono().slide (1, 12, 40.0f)
                               .voice (1, "T", 15, 0.0f, 180.0f, 0, 60.0f).tune (1, -12).voice (2, "T", 10, 0.0f, 120.0f, 0, 60.0f));
            list.push_back (Ay ("Octave Bass", bass, "Two squares, one and two octaves down").mono()
                               .voice (1, "T", 15, 0.0f, 300.0f, 13, 80.0f).tune (1, -12).voice (2, "T", 12, 0.0f, 300.0f, 12, 80.0f).tune (2, -24));
            list.push_back (Ay ("YM Saw Bass", bass, "YM2149's sawtooth buzz at 2 MHz").mono().ym().machine (3)
                               .voice (1, "B", 15, 0.0f, 300.0f, 15, 80.0f).tune (1, -12).buzz (12, 0));
            list.push_back (Ay ("CPC Bass", bass, "Amstrad CPC clock, square with a quiet buzz").mono().machine (1)
                               .voice (1, "T", 15, 0.0f, 300.0f, 13, 80.0f).tune (1, -12).voice (2, "B", 15, 0.0f, 300.0f, 15, 80.0f).tune (2, -12).buzz (14, 0));

            // Pad
            list.push_back (Ay ("Beeper Strings", pad, "Squares with a slow rise, detuned, an octave above").layer()
                               .voice (1, "T", 12, 800.0f, 1500.0f, 11, 1200.0f).voice (2, "T", 11, 900.0f, 1500.0f, 10, 1200.0f).tune (2, 0, 12)
                               .voice (3, "T", 8, 1000.0f, 1500.0f, 8, 1200.0f).tune (3, 12, -6));
            list.push_back (Ay ("Glow", pad, "Triangle buzz with a soft square on top").layer()
                               .voice (1, "B", 15, 0.0f, 400.0f, 15, 900.0f).buzz (14, 0).voice (2, "T", 8, 700.0f, 1500.0f, 8, 1000.0f).tune (2, 12));
            list.push_back (Ay ("Fifths Pad", pad, "Root, fifth and octave rising slowly").layer()
                               .voice (1, "T", 12, 600.0f, 1500.0f, 11, 1000.0f).voice (2, "T", 10, 700.0f, 1500.0f, 9, 1000.0f).tune (2, 7)
                               .voice (3, "T", 9, 800.0f, 1500.0f, 8, 1000.0f).tune (3, 12));
            list.push_back (Ay ("Noise Wash", pad, "Square and slow noise, like tape hiss behind a chord").layer()
                               .voice (1, "T", 11, 900.0f, 1500.0f, 10, 1500.0f).voice (2, "N", 6, 1500.0f, 1500.0f, 6, 1500.0f).noise (2));
            list.push_back (Ay ("Chorus Pad", pad, "Three squares, all slightly apart").layer()
                               .voice (1, "T", 11, 500.0f, 1500.0f, 10, 1200.0f).voice (2, "T", 11, 500.0f, 1500.0f, 10, 1200.0f).tune (2, 0, 9)
                               .voice (3, "T", 11, 500.0f, 1500.0f, 10, 1200.0f).tune (3, 0, -9));
            list.push_back (Ay ("Tremolo Pad", pad, "Two squares, an octave apart, with tremolo").layer()
                               .voice (1, "T", 12, 400.0f, 1500.0f, 11, 1000.0f).voice (2, "T", 9, 400.0f, 1500.0f, 8, 1000.0f).tune (2, 12)
                               .tremolo (4.5f, 0.35f));

            // Keys & Plucks
            list.push_back (Ay ("Beeper Piano", keys, "Square with a falling envelope").poly()
                               .voice (1, "T", 15, 0.0f, 900.0f, 0, 400.0f).voice (2, "T", 15, 0.0f, 900.0f, 0, 400.0f).voice (3, "T", 15, 0.0f, 900.0f, 0, 400.0f));
            list.push_back (Ay ("Music Box", keys, "High, short and clear").poly()
                               .voice (1, "T", 14, 0.0f, 500.0f, 0, 300.0f).tune (1, 12).voice (2, "T", 14, 0.0f, 500.0f, 0, 300.0f).tune (2, 12)
                               .voice (3, "T", 14, 0.0f, 500.0f, 0, 300.0f).tune (3, 12));
            list.push_back (Ay ("Spectrum Arp", keys, "A minor chord played by one channel, a note every frame").layer()
                               .voice (1, "T", 15, 0.0f, 700.0f, 9, 300.0f).arp (5, 1));
            list.push_back (Ay ("Chip Organ", keys, "Unison, octave and twelfth at full sustain").layer()
                               .voice (1, "T", 14, 0.0f, 0.0f, 15, 60.0f).voice (2, "T", 11, 0.0f, 0.0f, 15, 60.0f).tune (2, 12)
                               .voice (3, "T", 9, 0.0f, 0.0f, 15, 60.0f).tune (3, 19));
            list.push_back (Ay ("Pizzicato", keys, "Very short squares, for fast lines").poly()
                               .voice (1, "T", 15, 0.0f, 140.0f, 0, 80.0f).voice (2, "T", 15, 0.0f, 140.0f, 0, 80.0f).voice (3, "T", 15, 0.0f, 140.0f, 0, 80.0f));
            list.push_back (Ay ("Buzz Clav", keys, "The hardware envelope falling once: a clicky clavinet").mono()
                               .voice (1, "TB", 15, 0.0f, 300.0f, 15, 60.0f).buzz (0, -2));

            // Drums
            list.push_back (Ay ("Noise Snare", drums, "Two frames of noise, then a square falling, noise under it").layer()
                               .voice (1, "N", 15, 0.0f, 180.0f, 0, 100.0f).voice (2, "T", 13, 0.0f, 120.0f, 0, 60.0f).noiseHit (2, 2).slide (2, 12, 80.0f)
                               .noise (6));
            list.push_back (Ay ("Closed Hat", drums, "The finest noise, very short").layer()
                               .voice (1, "N", 13, 0.0f, 45.0f, 0, 30.0f).noise (0));
            list.push_back (Ay ("Open Hat", drums, "Fine noise that rings a little").layer()
                               .voice (1, "N", 13, 0.0f, 350.0f, 0, 200.0f).noise (1));
            list.push_back (Ay ("Kick", drums, "A frame of noise, then a square diving two octaves").layer()
                               .voice (1, "T", 15, 0.0f, 160.0f, 0, 60.0f).tune (1, -12).noiseHit (1, 1).slide (1, 24, 100.0f).noise (8)
                               .voice (2, "T", 15, 0.0f, 160.0f, 0, 60.0f).tune (2, -12).slide (2, 24, 100.0f));
            list.push_back (Ay ("Tom", drums, "A square falling fast; in tune with the keys").layer().slide (1, 7, 200.0f)
                               .voice (1, "T", 15, 0.0f, 250.0f, 0, 120.0f).voice (2, "N", 6, 0.0f, 60.0f, 0, 40.0f).noise (12));
            list.push_back (Ay ("Noise Clap", drums, "Coarse noise, short").layer()
                               .voice (1, "N", 15, 0.0f, 140.0f, 0, 80.0f).noise (10));

            // FX
            list.push_back (Ay ("Explosion", fx, "The coarsest noise with a long fall").layer()
                               .voice (1, "N", 15, 0.0f, 2500.0f, 0, 1500.0f).noise (31).voice (2, "N", 12, 0.0f, 1200.0f, 0, 800.0f));
            list.push_back (Ay ("Engine", fx, "A low sawtooth buzz, two octaves down").mono()
                               .voice (1, "B", 15, 0.0f, 300.0f, 15, 200.0f).tune (1, -24).buzz (8, 0).voice (2, "N", 6, 0.0f, 300.0f, 6, 200.0f).noise (25));
            list.push_back (Ay ("Laser Zap", fx, "A square diving three octaves").mono()
                               .voice (1, "T", 15, 0.0f, 400.0f, 0, 200.0f).tune (1, 12).slide (1, 36, 300.0f));
            list.push_back (Ay ("Phone Ring", fx, "Two squares a third apart, ringing at 60 frames").mono().frames60()
                               .voice (1, "T", 14, 0.0f, 300.0f, 13, 100.0f).tune (1, 12).voice (2, "T", 14, 0.0f, 300.0f, 13, 100.0f).tune (2, 16)
                               .tremolo (12.0f, 0.5f, square));
            list.push_back (Ay ("Alien Buzz", fx, "Square and buzz an octave and a fifth apart").mono()
                               .voice (1, "TB", 15, 0.0f, 300.0f, 15, 300.0f).buzz (14, 2).voice (2, "T", 9, 0.0f, 300.0f, 9, 300.0f).tune (2, 7, 30));
            list.push_back (Ay ("Static", fx, "Noise through the patchbay filter's random steps").layer()
                               .voice (1, "N", 15, 0.0f, 600.0f, 15, 600.0f).noise (4).lfoFilter (3500.0f, 0.5f, 0.4f, 11.0f, random));
        }

        void addPokey (std::vector<Preset>& list)
        {
            // Lead
            list.push_back (Pk ("Atari Lead", lead, "A pure 16-bit tone, in tune, with a late vibrato").layout (sixteenBit).mono().vibrato (1, 20).vibratoShape (5.5f, 250.0f)
                               .voice (1, pure, 13, 0.0f, 400.0f, 11, 200.0f));
            list.push_back (Pk ("Twin Lead", lead, "Two 16-bit tones a few cents apart: they beat").layout (sixteenBit).mono()
                               .voice (1, pure, 11, 0.0f, 500.0f, 10, 250.0f).voice (2, pure, 11, 0.0f, 500.0f, 10, 250.0f).tune (2, 0, 10));
            list.push_back (Pk ("Gritty Lead", lead, "The 5-bit pattern on the tone: rough and buzzy").layout (sixteenBit).mono().vibrato (1, 15)
                               .voice (1, gritty, 13, 0.0f, 400.0f, 11, 200.0f).tune (1, 12));
            list.push_back (Pk ("Crooked Lead", lead, "One 8-bit channel: the Atari's crooked scale, like the games").layout (eightBit).mono().vibrato (1, 25)
                               .vibratoShape (6.0f, 200.0f).voice (1, pure, 13, 0.0f, 400.0f, 11, 200.0f));
            list.push_back (Pk ("Phaser Lead", lead, "The high-pass filter, clocked just off the note").layout (filtered).shift (1).mono()
                               .voice (1, pure, 14, 0.0f, 500.0f, 12, 250.0f));
            list.push_back (Pk ("Octave Lead", lead, "A 16-bit tone and an 8-bit one an octave up").mono()
                               .voice (1, pure, 13, 0.0f, 400.0f, 11, 200.0f).voice (2, pure, 8, 0.0f, 400.0f, 7, 200.0f).tune (2, 12));
            list.push_back (Pk ("Glide Lead", lead, "Pure 16-bit tone sliding between notes").layout (sixteenBit).mono().glide (90.0f).vibrato (1, 18)
                               .voice (1, pure, 13, 0.0f, 400.0f, 12, 200.0f));

            // Bass
            list.push_back (Pk ("Buzz Bass", bass, "The Atari bass: the 4-bit pattern, tuned four octaves down").layout (sixteenBit).mono()
                               .voice (1, buzz, 14, 0.0f, 300.0f, 13, 80.0f).tune (1, -12));
            list.push_back (Pk ("Motor Bass", bass, "Two buzz basses a few cents apart: a big engine").layout (sixteenBit).mono()
                               .voice (1, buzz, 12, 0.0f, 300.0f, 12, 80.0f).tune (1, -12).voice (2, buzz, 12, 0.0f, 300.0f, 12, 80.0f).tune (2, -12, 8));
            list.push_back (Pk ("Pure Bass", bass, "A plain 16-bit square, an octave down").layout (sixteenBit).mono()
                               .voice (1, pure, 14, 0.0f, 300.0f, 12, 80.0f).tune (1, -12));
            list.push_back (Pk ("Gritty Bass", bass, "The 5-bit pattern, low and growling").layout (sixteenBit).mono()
                               .voice (1, gritty, 14, 0.0f, 300.0f, 12, 80.0f).tune (1, -12));
            list.push_back (Pk ("Pluck Bass", bass, "A short square that drops into place").layout (sixteenBit).mono().slide (1, 12, 40.0f)
                               .voice (1, pure, 15, 0.0f, 200.0f, 0, 60.0f).tune (1, -12));
            list.push_back (Pk ("Buzz And Square", bass, "Buzz and a square on the same note").layout (sixteenBit).mono()
                               .voice (1, buzz, 12, 0.0f, 300.0f, 12, 80.0f).tune (1, -12).voice (2, pure, 9, 0.0f, 300.0f, 9, 80.0f).tune (2, -12));
            list.push_back (Pk ("Glide Buzz", bass, "Buzz bass sliding between notes").layout (sixteenBit).mono().glide (120.0f)
                               .voice (1, buzz, 14, 0.0f, 300.0f, 13, 80.0f).tune (1, -12));

            // Pad
            list.push_back (Pk ("Phaser Pad", pad, "Two filtered voices, the filter just off the note: the Atari phaser").layout (filtered).shift (1).layer()
                               .voice (1, pure, 13, 400.0f, 1500.0f, 12, 1000.0f).voice (2, pure, 9, 500.0f, 1500.0f, 8, 1000.0f).tune (2, 12));
            list.push_back (Pk ("Wobble Pad", pad, "The filter further from the note: it moves faster").layout (filtered).shift (3).layer()
                               .voice (1, pure, 13, 300.0f, 1500.0f, 12, 1000.0f).voice (2, pure, 9, 400.0f, 1500.0f, 8, 1000.0f).tune (2, 7));
            list.push_back (Pk ("Atari Strings", pad, "Two 16-bit tones, slow and slightly apart").layout (sixteenBit).layer()
                               .voice (1, pure, 12, 700.0f, 1500.0f, 11, 1200.0f).voice (2, pure, 10, 800.0f, 1500.0f, 9, 1200.0f).tune (2, 0, 12));
            list.push_back (Pk ("Glass Pad", pad, "Tone and octave with a slow tremolo").layout (sixteenBit).layer()
                               .voice (1, pure, 12, 400.0f, 1500.0f, 11, 1000.0f).voice (2, pure, 8, 400.0f, 1500.0f, 7, 1000.0f).tune (2, 12)
                               .tremolo (4.5f, 0.3f));
            list.push_back (Pk ("Organ Pad", pad, "Root, octave and twelfth rising slowly").layer()
                               .voice (1, pure, 12, 300.0f, 1500.0f, 12, 900.0f).voice (2, pure, 8, 300.0f, 1500.0f, 8, 900.0f).tune (2, 12)
                               .voice (3, pure, 7, 300.0f, 1500.0f, 7, 900.0f).tune (3, 19));
            list.push_back (Pk ("Noise Wind", pad, "Soft noise through the patchbay filter").layout (sixteenBit).layer()
                               .voice (1, noise, 9, 1200.0f, 1500.0f, 9, 1500.0f).tune (1, 12).lfoFilter (1800.0f, 0.6f, 0.4f, 0.3f));

            // Keys & Plucks
            list.push_back (Pk ("Atari Piano", keys, "Four 8-bit voices, falling: the crooked scale of the games").layout (eightBit).poly()
                               .voice (1, pure, 13, 0.0f, 900.0f, 0, 400.0f).voice (2, pure, 13, 0.0f, 900.0f, 0, 400.0f)
                               .voice (3, pure, 13, 0.0f, 900.0f, 0, 400.0f).voice (4, pure, 13, 0.0f, 900.0f, 0, 400.0f));
            list.push_back (Pk ("Music Box 800", keys, "High and short, four voices").layout (eightBit).poly()
                               .voice (1, pure, 12, 0.0f, 500.0f, 0, 300.0f).tune (1, 12).voice (2, pure, 12, 0.0f, 500.0f, 0, 300.0f).tune (2, 12)
                               .voice (3, pure, 12, 0.0f, 500.0f, 0, 300.0f).tune (3, 12).voice (4, pure, 12, 0.0f, 500.0f, 0, 300.0f).tune (4, 12));
            list.push_back (Pk ("RMT Arp", keys, "A major chord on one 16-bit voice, a note every frame").layout (sixteenBit).layer()
                               .voice (1, pure, 13, 0.0f, 700.0f, 9, 300.0f).arp (4, 1));
            list.push_back (Pk ("Minor Arp", keys, "A minor chord, a note every two frames").layout (sixteenBit).layer()
                               .voice (1, pure, 13, 0.0f, 700.0f, 9, 300.0f).arp (5, 2));
            list.push_back (Pk ("Chip Organ", keys, "Unison, octave and twelfth at full sustain").layer()
                               .voice (1, pure, 12, 0.0f, 0.0f, 15, 60.0f).voice (2, pure, 9, 0.0f, 0.0f, 15, 60.0f).tune (2, 12)
                               .voice (3, pure, 7, 0.0f, 0.0f, 15, 60.0f).tune (3, 19));
            list.push_back (Pk ("Buzz Clav", keys, "A short buzz: clicky and nasal").layout (sixteenBit).poly()
                               .voice (1, buzz, 14, 0.0f, 260.0f, 0, 80.0f).voice (2, buzz, 14, 0.0f, 260.0f, 0, 80.0f));
            list.push_back (Pk ("Pizzicato", keys, "Very short 8-bit notes, for fast lines").layout (eightBit).poly()
                               .voice (1, pure, 14, 0.0f, 140.0f, 0, 80.0f).voice (2, pure, 14, 0.0f, 140.0f, 0, 80.0f)
                               .voice (3, pure, 14, 0.0f, 140.0f, 0, 80.0f).voice (4, pure, 14, 0.0f, 140.0f, 0, 80.0f));

            // Drums
            list.push_back (Pk ("Kick", drums, "A frame of noise, then a 16-bit tone diving two octaves").layout (sixteenBit).layer()
                               .voice (1, pure, 15, 0.0f, 160.0f, 0, 60.0f).tune (1, -12).noiseHit (1, 1).slide (1, 24, 100.0f));
            list.push_back (Pk ("Noise Snare", drums, "17-bit noise and a falling tone").layout (sixteenBit).layer()
                               .voice (1, noise, 15, 0.0f, 180.0f, 0, 100.0f).tune (1, 12).voice (2, pure, 11, 0.0f, 120.0f, 0, 60.0f).slide (2, 12, 80.0f));
            list.push_back (Pk ("Closed Hat", drums, "Bright noise, very short").layout (sixteenBit).layer()
                               .voice (1, noise, 12, 0.0f, 45.0f, 0, 30.0f).tune (1, 24));
            list.push_back (Pk ("Open Hat", drums, "Bright noise that rings a little").layout (sixteenBit).layer()
                               .voice (1, noise, 12, 0.0f, 350.0f, 0, 200.0f).tune (1, 24));
            list.push_back (Pk ("Tom", drums, "A tone falling fast; in tune with the keys").layout (sixteenBit).layer().slide (1, 7, 200.0f)
                               .voice (1, pure, 15, 0.0f, 250.0f, 0, 120.0f).voice (2, noise, 7, 0.0f, 60.0f, 0, 40.0f).tune (2, 12));
            list.push_back (Pk ("Crackle Clap", drums, "5-bit and 17-bit noise together, short").layout (sixteenBit).layer()
                               .voice (1, crackle, 15, 0.0f, 140.0f, 0, 80.0f).tune (1, 24));
            list.push_back (Pk ("Metal Hit", drums, "5-bit and 4-bit patterns: a metallic clang").layout (sixteenBit).layer()
                               .voice (1, rough, 15, 0.0f, 320.0f, 0, 150.0f).tune (1, 12));

            // FX
            list.push_back (Pk ("Explosion", fx, "Low noise with a long fall").layout (sixteenBit).layer()
                               .voice (1, noise, 15, 0.0f, 2500.0f, 0, 1500.0f).tune (1, -24).voice (2, crackle, 11, 0.0f, 1200.0f, 0, 800.0f).tune (2, -12));
            list.push_back (Pk ("Engine", fx, "Buzz far down, with the 9-bit noise growling under it").layout (sixteenBit).mono().poly9()
                               .voice (1, buzz, 14, 0.0f, 300.0f, 14, 200.0f).tune (1, -24).voice (2, noise, 7, 0.0f, 300.0f, 7, 200.0f).tune (2, -12));
            list.push_back (Pk ("Laser", fx, "A 16-bit tone diving three octaves").layout (sixteenBit).mono()
                               .voice (1, pure, 15, 0.0f, 400.0f, 0, 200.0f).tune (1, 12).slide (1, 36, 300.0f));
            list.push_back (Pk ("Alarm", fx, "Two tones a third apart, switched on and off").layout (sixteenBit).mono()
                               .voice (1, pure, 13, 0.0f, 300.0f, 13, 100.0f).tune (1, 12).voice (2, pure, 13, 0.0f, 300.0f, 13, 100.0f).tune (2, 16)
                               .tremolo (8.0f, 0.5f, square));
            list.push_back (Pk ("Radar Ping", fx, "A high filtered ping fading out").layout (filtered).shift (1).mono()
                               .voice (1, pure, 15, 0.0f, 1500.0f, 0, 800.0f).tune (1, 24));
            list.push_back (Pk ("Static", fx, "Crackling noise through the patchbay filter's random steps").layout (sixteenBit).layer()
                               .voice (1, crackle, 14, 0.0f, 600.0f, 14, 600.0f).tune (1, 12).lfoFilter (3500.0f, 0.5f, 0.4f, 11.0f, random));
        }

        void addPaula (std::vector<Preset>& list)
        {
            // Lead
            list.push_back (Pa ("Amiga Square", lead, "The 8-bit square, left, in the A500's soft filter").mono().vibrato (1, 20).vibratoShape (5.5f, 300.0f)
                               .channel (1, "Square", 64, 0.0f, 400.0f, 50, 250.0f));
            list.push_back (Pa ("Stereo Saw", lead, "Two saws, one per side, a few cents apart").mono().vibrato (1, 18).vibrato (2, 18).vibratoShape (5.0f, 250.0f)
                               .channel (1, "Saw", 60, 0.0f, 500.0f, 48, 300.0f).channel (2, "Saw", 60, 0.0f, 500.0f, 48, 300.0f).tune (2, 0, 10));
            list.push_back (Pa ("Pulse Lead", lead, "25% pulse with a saw an octave up on the other side").mono()
                               .channel (1, "Pulse 25%", 64, 0.0f, 400.0f, 50, 250.0f).channel (2, "Saw", 40, 0.0f, 400.0f, 34, 250.0f).tune (2, 12));
            list.push_back (Pa ("Vox Lead", lead, "The stepped vowel wave, both sides").mono().vibrato (1, 30).vibrato (2, 30).vibratoShape (5.0f, 250.0f)
                               .channel (1, "Vox", 64, 20.0f, 500.0f, 52, 300.0f).channel (2, "Vox", 56, 20.0f, 500.0f, 46, 300.0f).tune (2, 0, -8));
            list.push_back (Pa ("Organ Lead", lead, "Organ wave, bright on the Amiga 1200").mono().a1200()
                               .channel (1, "Organ", 64, 0.0f, 300.0f, 56, 200.0f));
            list.push_back (Pa ("Hollow Lead", lead, "Odd harmonics only, like a clarinet").mono()
                               .channel (1, "Hollow", 64, 30.0f, 500.0f, 54, 300.0f).channel (2, "Hollow", 30, 30.0f, 500.0f, 26, 300.0f).tune (2, 12, 5));
            list.push_back (Pa ("Sine Lead", lead, "The 8-bit sine: soft but grainy").mono().glide (80.0f).vibrato (1, 25).vibrato (2, 25).vibratoShape (5.5f, 300.0f).a1200()
                               .channel (1, "Sine", 64, 10.0f, 600.0f, 56, 400.0f).channel (2, "Sine", 50, 10.0f, 600.0f, 44, 400.0f).tune (2, 0, 6));
            list.push_back (Pa ("Mellow Lead", lead, "Saw with the LED filter on: dark and round").mono().led()
                               .channel (1, "Saw", 64, 0.0f, 500.0f, 52, 300.0f).channel (2, "Square", 40, 0.0f, 500.0f, 32, 300.0f).tune (2, -12));

            // Bass
            list.push_back (Pa ("Chip Bass", bass, "The saw-plus-square bass wave").mono().glide (50.0f)
                               .channel (1, "Chip bass", 64, 0.0f, 300.0f, 54, 100.0f).tune (1, -12).channel (2, "Chip bass", 64, 0.0f, 300.0f, 54, 100.0f).tune (2, -12));
            list.push_back (Pa ("LED Saw Bass", bass, "A saw bass, warm with the LED filter").mono().led()
                               .channel (1, "Saw", 64, 0.0f, 300.0f, 52, 100.0f).tune (1, -12).channel (2, "Saw", 64, 0.0f, 300.0f, 52, 100.0f).tune (2, -12, 7));
            list.push_back (Pa ("Square Bass", bass, "Plain square, an octave down, centred").mono()
                               .channel (1, "Square", 64, 0.0f, 300.0f, 54, 100.0f).tune (1, -12).channel (2, "Square", 64, 0.0f, 300.0f, 54, 100.0f).tune (2, -12));
            list.push_back (Pa ("Thin Pulse Bass", bass, "12% pulse, nasal and punchy").mono()
                               .channel (1, "Pulse 12%", 64, 0.0f, 250.0f, 40, 100.0f).tune (1, -12).channel (2, "Pulse 12%", 64, 0.0f, 250.0f, 40, 100.0f).tune (2, -12));
            list.push_back (Pa ("Octave Bass", bass, "Saw and sine, one and two octaves down").mono()
                               .channel (1, "Saw", 56, 0.0f, 300.0f, 50, 100.0f).tune (1, -12).channel (2, "Sine", 64, 0.0f, 300.0f, 60, 100.0f).tune (2, -24));
            list.push_back (Pa ("Pluck Bass", bass, "A plucked string sample, two octaves down").mono()
                               .sample (1, guitar(), 64, 0.0f, 900.0f, 0, 150.0f).tune (1, -24).sample (2, guitar(), 64, 0.0f, 900.0f, 0, 150.0f).tune (2, -24));
            list.push_back (Pa ("Sub Sine", bass, "The 8-bit sine, deep").mono()
                               .channel (1, "Sine", 64, 0.0f, 300.0f, 64, 100.0f).tune (1, -12).channel (2, "Sine", 64, 0.0f, 300.0f, 64, 100.0f).tune (2, -12));
            list.push_back (Pa ("Hollow Bass", bass, "Odd harmonics with the patchbay filter opening on each note").mono()
                               .channel (1, "Hollow", 64, 0.0f, 300.0f, 54, 100.0f).tune (1, -12).channel (2, "Square", 40, 0.0f, 300.0f, 40, 100.0f).tune (2, -12)
                               .envFilter (300.0f, 0.5f, 0.5f, 2.0f, 300.0f, 0.2f, 150.0f));

            // Pad
            list.push_back (Pa ("Tracker Strings", pad, "A string ensemble sample, looped, on both sides").layer()
                               .sample (1, strings(), 60, 300.0f, 1500.0f, 54, 1000.0f).sample (2, strings(), 60, 300.0f, 1500.0f, 54, 1000.0f).tune (2, 0, 8));
            list.push_back (Pa ("Choir Ahh", pad, "A choir singing \"ah\", looped").layer()
                               .sample (1, choir(), 64, 400.0f, 1500.0f, 56, 1200.0f).sample (2, choir(), 60, 400.0f, 1500.0f, 52, 1200.0f).tune (2, 0, -7));
            list.push_back (Pa ("Wide Saws", pad, "Four saws spread left and right").layer().level (0.7f)
                               .channel (1, "Saw", 50, 600.0f, 1500.0f, 44, 1000.0f).channel (2, "Saw", 50, 600.0f, 1500.0f, 44, 1000.0f).tune (2, 0, 9)
                               .channel (3, "Saw", 50, 600.0f, 1500.0f, 44, 1000.0f).tune (3, 0, -9).channel (4, "Saw", 50, 600.0f, 1500.0f, 44, 1000.0f).tune (4, 12, 4)
                               .led());
            list.push_back (Pa ("Warm Pad", pad, "A soft analogue-style pad sample").layer()
                               .sample (1, warmPad(), 64, 500.0f, 1500.0f, 58, 1200.0f).sample (2, warmPad(), 64, 500.0f, 1500.0f, 58, 1200.0f).tune (2, 12, -5));
            list.push_back (Pa ("Glass Pad", pad, "Sine and triangle an octave apart").layer().a1200()
                               .channel (1, "Sine", 64, 500.0f, 1500.0f, 56, 1200.0f).channel (2, "Triangle", 44, 600.0f, 1500.0f, 40, 1200.0f).tune (2, 12, 6));
            list.push_back (Pa ("Vox Pad", pad, "Vowel waves rising slowly, with tremolo").layer()
                               .channel (1, "Vox", 60, 700.0f, 1500.0f, 54, 1200.0f).channel (2, "Vox", 60, 700.0f, 1500.0f, 54, 1200.0f).tune (2, 0, 11)
                               .tremolo (4.0f, 0.25f));

            // Keys & Plucks
            list.push_back (Pa ("Tracker Piano", keys, "A piano sample, as in the old modules").poly().chips (2)
                               .sample (1, piano(), 64, 0.0f, 2000.0f, 0, 400.0f).sample (2, piano(), 64, 0.0f, 2000.0f, 0, 400.0f)
                               .sample (3, piano(), 64, 0.0f, 2000.0f, 0, 400.0f).sample (4, piano(), 64, 0.0f, 2000.0f, 0, 400.0f));
            list.push_back (Pa ("Nylon Guitar", keys, "A plucked string sample").poly().chips (2)
                               .sample (1, guitar(), 64, 0.0f, 1800.0f, 0, 300.0f).sample (2, guitar(), 64, 0.0f, 1800.0f, 0, 300.0f)
                               .sample (3, guitar(), 64, 0.0f, 1800.0f, 0, 300.0f).sample (4, guitar(), 64, 0.0f, 1800.0f, 0, 300.0f));
            list.push_back (Pa ("Marimba", keys, "Wooden bars, a marimba sample").poly().chips (2)
                               .sample (1, marimba(), 64, 0.0f, 1000.0f, 0, 300.0f).sample (2, marimba(), 64, 0.0f, 1000.0f, 0, 300.0f)
                               .sample (3, marimba(), 64, 0.0f, 1000.0f, 0, 300.0f).sample (4, marimba(), 64, 0.0f, 1000.0f, 0, 300.0f));
            list.push_back (Pa ("Bell", keys, "An FM bell sample that rings out").poly().chips (2).a1200()
                               .sample (1, bell(), 64, 0.0f, 3000.0f, 0, 1500.0f).sample (2, bell(), 64, 0.0f, 3000.0f, 0, 1500.0f)
                               .sample (3, bell(), 64, 0.0f, 3000.0f, 0, 1500.0f).sample (4, bell(), 64, 0.0f, 3000.0f, 0, 1500.0f));
            list.push_back (Pa ("Tracker Arp", keys, "The tracker's 0xy arpeggio: a major chord on one channel, a note every frame").layer()
                               .channel (1, "Pulse 25%", 64, 0.0f, 800.0f, 40, 300.0f).channel (2, "Pulse 25%", 40, 0.0f, 800.0f, 26, 300.0f).tune (2, 12, 6)
                               .arp (4, 1));
            list.push_back (Pa ("Orchestra Hit", keys, "The big stab every Amiga demo had").layer()
                               .sample (1, orchestraHit(), 64, 0.0f, 900.0f, 0, 300.0f).sample (2, orchestraHit(), 64, 0.0f, 900.0f, 0, 300.0f).tune (2, 0, 6));

            // Drums (il Do centrale suona il colpo come è stato registrato)
            list.push_back (Pa ("Kick", drums, "A deep sampled kick; C4 plays it as recorded").layer()
                               .sample (1, kick(), 64, 0.0f, 600.0f, 0, 200.0f).sample (2, kick(), 64, 0.0f, 600.0f, 0, 200.0f));
            list.push_back (Pa ("Snare", drums, "A sampled snare; C4 plays it as recorded").layer()
                               .sample (1, snare(), 64, 0.0f, 400.0f, 0, 150.0f).sample (2, snare(), 64, 0.0f, 400.0f, 0, 150.0f));
            list.push_back (Pa ("Closed Hat", drums, "A short sampled hi-hat").layer()
                               .sample (1, hat (false), 64, 0.0f, 200.0f, 0, 100.0f).sample (2, hat (false), 64, 0.0f, 200.0f, 0, 100.0f));
            list.push_back (Pa ("Open Hat", drums, "A ringing sampled hi-hat").layer()
                               .sample (1, hat (true), 64, 0.0f, 700.0f, 0, 300.0f).sample (2, hat (true), 64, 0.0f, 700.0f, 0, 300.0f));
            list.push_back (Pa ("Clap", drums, "A sampled hand clap").layer()
                               .sample (1, clap(), 64, 0.0f, 500.0f, 0, 200.0f).sample (2, clap(), 64, 0.0f, 500.0f, 0, 200.0f));
            list.push_back (Pa ("Tom", drums, "A sampled tom; in tune with the keys").layer().slide (1, 5, 150.0f).slide (2, 5, 150.0f)
                               .sample (1, tom(), 64, 0.0f, 700.0f, 0, 200.0f).sample (2, tom(), 64, 0.0f, 700.0f, 0, 200.0f));

            // FX
            list.push_back (Pa ("Noise Sweep", fx, "Noise through the patchbay filter, swept by the LFO").layer()
                               .channel (1, "Noise", 64, 200.0f, 1500.0f, 56, 1500.0f).lfoFilter (1200.0f, 0.7f, 0.45f, 0.25f, triangle));
            list.push_back (Pa ("Stereo Wind", fx, "Noise on both sides, rising and falling").layer()
                               .channel (1, "Noise", 50, 1500.0f, 2000.0f, 44, 2000.0f).tune (1, -24).channel (2, "Noise", 50, 1800.0f, 2000.0f, 44, 2000.0f).tune (2, -19)
                               .led());
            list.push_back (Pa ("Metal Hit", fx, "The bell sample, three octaves down").layer().slide (1, 12, 600.0f)
                               .sample (1, bell(), 64, 0.0f, 3000.0f, 0, 2000.0f).tune (1, -24).sample (2, bell(), 64, 0.0f, 3000.0f, 0, 2000.0f).tune (2, -17, 20));
            list.push_back (Pa ("Space Choir", fx, "The choir sample far below, with the filter breathing").layer()
                               .sample (1, choir(), 64, 1200.0f, 2000.0f, 60, 2500.0f).tune (1, -12).sample (2, choir(), 64, 1200.0f, 2000.0f, 60, 2500.0f).tune (2, -5)
                               .lfoFilter (900.0f, 0.4f, 0.35f, 0.1f));
            list.push_back (Pa ("Bit Rumble", fx, "Saw and noise very low: the 8 bits you can hear").layer()
                               .channel (1, "Saw", 64, 300.0f, 1500.0f, 60, 1500.0f).tune (1, -24).channel (2, "Noise", 40, 300.0f, 1500.0f, 36, 1500.0f).tune (2, -24));
            list.push_back (Pa ("Robot Vox", fx, "Vowel wave chopped by a square tremolo").mono()
                               .channel (1, "Vox", 64, 0.0f, 400.0f, 60, 300.0f).channel (2, "Pulse 25%", 40, 0.0f, 400.0f, 36, 300.0f).tune (2, -12)
                               .tremolo (8.0f, 0.5f, square));
        }

        // ---------------- Generate ----------------

        const char* adjectives[] { "Neon", "Rusty", "Cosmic", "Lost", "Velvet", "Broken", "Golden", "Hidden", "Frozen", "Electric", "Lunar",
                                   "Silent", "Wild", "Midnight", "Faded", "Crystal", "Burning", "Hollow", "Distant", "Tiny" };
        const char* nouns[] { "Signal", "Ghost", "Circuit", "Arcade", "Comet", "Cartridge", "Pixel", "Machine", "Orbit", "Mirror", "Engine",
                              "Satellite", "Tape", "Spark", "Garden", "Pulse", "Castle", "River", "Beacon", "Dream" };

        juce::String randomName (juce::Random& r)
        {
            return juce::String (adjectives[r.nextInt (20)]) + " " + nouns[r.nextInt (20)];
        }

        int pick (juce::Random& r, int low, int high) { return low + r.nextInt (high - low + 1); }
        float pickf (juce::Random& r, float low, float high) { return low + r.nextFloat() * (high - low); }

        // Le misure per categoria: (attack, decay, sustain 0…1, release) in "quanto è lento" da 0 a 1
        struct Shape { float attack, decay, sustain, release; };

        Shape shapeFor (const juce::String& category, juce::Random& r)
        {
            if (category == lead)  return { pickf (r, 0.0f, 0.15f), pickf (r, 0.4f, 0.6f), pickf (r, 0.6f, 0.9f), pickf (r, 0.35f, 0.55f) };
            if (category == bass)  return { 0.0f, pickf (r, 0.3f, 0.55f), pickf (r, 0.3f, 0.8f), pickf (r, 0.1f, 0.25f) };
            if (category == pad)   return { pickf (r, 0.6f, 0.8f), pickf (r, 0.6f, 0.7f), pickf (r, 0.7f, 0.95f), pickf (r, 0.6f, 0.75f) };
            if (category == keys)  return { 0.0f, pickf (r, 0.45f, 0.7f), 0.0f, pickf (r, 0.4f, 0.6f) };
            if (category == drums) return { 0.0f, pickf (r, 0.1f, 0.4f), 0.0f, pickf (r, 0.1f, 0.4f) };
            return { pickf (r, 0.0f, 0.8f), pickf (r, 0.4f, 0.8f), pickf (r, 0.3f, 1.0f), pickf (r, 0.4f, 0.8f) };
        }

        int sidStep (float slow) { return juce::jlimit (0, 15, juce::roundToInt (slow * 15.0f)); }
        float milliseconds (float slow, float longest) { return slow <= 0.0f ? 0.0f : longest * std::pow (slow, 2.5f); }

        // I trucchi da player per categoria: vibrato sui lead, glide sui bassi, arpeggi su keys e pad, slide su batteria ed FX
        template <typename Builder>
        void addTricks (Builder& b, const juce::String& category, int voices, juce::Random& r)
        {
            if (category == lead && r.nextInt (4) != 0)
            {
                b.vibratoShape (pickf (r, 4.5f, 6.5f), pickf (r, 150.0f, 400.0f));

                for (int v = 1; v <= voices; ++v)
                    b.vibrato (v, pick (r, 12, 35));
            }

            if ((category == lead || category == bass) && r.nextInt (3) == 0)
                b.glide (pickf (r, 30.0f, 150.0f));

            if ((category == keys || category == pad) && r.nextInt (3) == 0)
                b.arp (pick (r, 1, PlayerTricks::chordCount - 1), pick (r, 1, 3));

            if (category == drums)
                b.slide (1, pick (r, 5, 24), pickf (r, 60.0f, 200.0f));

            if (category == fx && r.nextBool())
                b.slide (1, pick (r, -36, 36), pickf (r, 150.0f, 1500.0f));
        }

        Preset generateSid (const juce::String& category, juce::Random& r)
        {
            Sid s (randomName (r).toRawUTF8(), category.toRawUTF8(), "Made by Generate");
            const auto isDrum = category == drums, isBass = category == bass, isPad = category == pad;
            const char* waves[] { "P", "S", "T", "P", "S", "TS", "PT" };
            const int voices = isDrum ? pick (r, 1, 2) : pick (r, 1, 3);

            if (category == lead || isBass) s.mono(); else s.layer();
            if (r.nextInt (3) == 0) s.m6581();

            for (int v = 1; v <= voices; ++v)
            {
                const auto shape = shapeFor (category, r);
                const auto* wave = isDrum ? (v == 1 ? "N" : "T") : waves[r.nextInt (7)];
                s.voice (v, wave, sidStep (shape.attack), sidStep (shape.decay), juce::roundToInt (shape.sustain * (v == 1 ? 15.0f : pickf (r, 8.0f, 13.0f))),
                         sidStep (shape.release));
                s.pw (v, pick (r, 600, 3400));

                const int intervals[] { 0, 0, 12, 7, -12, 19, 24 };
                const auto interval = v == 1 ? 0 : intervals[r.nextInt (7)];
                s.tune (v, interval + (isBass ? -12 : 0) + (isDrum && v == 1 ? 12 : 0), v == 1 ? 0 : pick (r, -12, 12));
            }

            if (! isDrum && r.nextInt (5) == 0)
                s.sync (1).source (3, pick (r, -12, 0)).tune (1, pick (r, 5, 19));
            else if (! isDrum && r.nextInt (5) == 0)
                s.voice (1, "T", 0, sidStep (shapeFor (category, r).decay), 12, 8).ring (1).source (3, pick (r, -7, 12), pick (r, 0, 40));

            if (r.nextInt (3) != 0)
            {
                const char* modes[] { "L", "L", "B", "LB", "H" };
                const juce::String routed = voices == 1 ? "1" : (voices == 2 ? "12" : "123");
                s.filter (routed.toRawUTF8(), modes[r.nextInt (5)], pick (r, isBass ? 300 : 500, isPad ? 1100 : 1600), pick (r, 2, 14));
            }

            if (category == fx && r.nextBool())
                s.lfoFilter (pickf (r, 400.0f, 2500.0f), pickf (r, 0.2f, 0.8f), pickf (r, 0.2f, 0.5f), pickf (r, 0.1f, 10.0f), (LfoShape) r.nextInt (5));

            addTricks (s, category, voices, r);

            if (r.nextInt (3) == 0)
                s.pwm (1, pick (r, 300, 1500), pickf (r, 0.2f, 2.0f));

            if (isDrum)
                s.noiseHit (1, pick (r, 1, 2));

            if ((isBass || category == keys) && r.nextInt (3) == 0)
                s.sweep (pick (r, 300, 1200), pickf (r, 80.0f, 400.0f));

            return s;
        }

        Preset generateAy (const juce::String& category, juce::Random& r)
        {
            Ay a (randomName (r).toRawUTF8(), category.toRawUTF8(), "Made by Generate");
            const auto isDrum = category == drums, isBass = category == bass;
            const int voices = isDrum ? pick (r, 1, 2) : pick (r, 1, 3);

            if (category == lead || isBass) a.mono(); else if (category == keys) a.poly(); else a.layer();
            if (r.nextInt (3) == 0) a.ym();
            a.machine (r.nextInt (4)).noise (pick (r, 0, isDrum ? 14 : 31));

            const int buzzShapes[] { 8, 10, 12, 14 };
            a.buzz (buzzShapes[r.nextInt (4)], pick (r, -1, 1));

            for (int v = 1; v <= voices; ++v)
            {
                const auto shape = shapeFor (category, r);
                const char* mixes[] { "T", "T", "T", "TB", "B", "TN" };
                const auto* mix = isDrum ? (v == 1 ? "N" : "T") : mixes[r.nextInt (6)];

                if (category == keys && juce::String (mix).containsChar ('B'))
                    mix = "T"; // il buzz è uno per chip: in VOICE si ruberebbero la forma

                a.voice (v, mix, v == 1 ? 15 : pick (r, 9, 13), milliseconds (shape.attack, 2000.0f), milliseconds (shape.decay, 2500.0f),
                         juce::roundToInt (shape.sustain * 15.0f), milliseconds (shape.release, 2500.0f));

                const int intervals[] { 0, 0, 12, 7, -12, 19 };
                a.tune (v, (v == 1 ? 0 : intervals[r.nextInt (6)]) + (isBass ? -12 : 0), v == 1 ? 0 : pick (r, -14, 14));
            }

            if (category == fx && r.nextBool())
                a.tremolo (pickf (r, 0.3f, 12.0f), pickf (r, 0.2f, 0.5f), (LfoShape) r.nextInt (5));

            addTricks (a, category, voices, r);

            if (isDrum)
                a.noiseHit (2, pick (r, 1, 2));

            return a;
        }

        Preset generatePaula (const juce::String& category, juce::Random& r)
        {
            Pa a (randomName (r).toRawUTF8(), category.toRawUTF8(), "Made by Generate");
            const auto isDrum = category == drums, isBass = category == bass;
            const int channels = pick (r, 1, 4);

            if (category == lead || isBass) a.mono(); else if (category == keys) a.poly(); else a.layer();
            if (r.nextInt (3) == 0) a.a1200();
            if (r.nextInt (3) == 0) a.led();

            for (int c = 1; c <= channels; ++c)
            {
                const auto shape = shapeFor (category, r);
                const auto wave = isDrum ? juce::String (c == 1 ? "Noise" : "Sine") : PaulaSamples::waveNames()[r.nextInt (PaulaSamples::numWaves() - 1)];
                a.channel (c, wave.toRawUTF8(), c == 1 ? 64 : pick (r, 36, 60), milliseconds (shape.attack, 2000.0f), milliseconds (shape.decay, 2500.0f),
                           juce::roundToInt (shape.sustain * 64.0f), milliseconds (shape.release, 2500.0f));

                const int intervals[] { 0, 0, 12, 7, -12, 19 };
                a.tune (c, (c == 1 ? 0 : intervals[r.nextInt (6)]) + (isBass ? -12 : 0), c == 1 ? 0 : pick (r, -12, 12));
            }

            if (category == fx && r.nextBool())
                a.lfoFilter (pickf (r, 400.0f, 2500.0f), pickf (r, 0.2f, 0.8f), pickf (r, 0.2f, 0.5f), pickf (r, 0.1f, 10.0f), (LfoShape) r.nextInt (5));

            addTricks (a, category, channels, r);
            return a;
        }
        Preset generatePokey (const juce::String& category, juce::Random& r)
        {
            Pk a (randomName (r).toRawUTF8(), category.toRawUTF8(), "Made by Generate");
            const auto isDrum = category == drums, isBass = category == bass;

            // Il layout: le voci intonate dove servono (bassi, lead), le quattro a 8 bit per i keys, a volte il filtro
            PokeyLayout shape = sixteenBit;

            if (category == keys)                        shape = r.nextBool() ? eightBit : mixed;
            else if (category == pad || category == fx)  shape = (PokeyLayout) r.nextInt (4);
            else if (category == lead)                   shape = r.nextInt (4) == 0 ? filtered : (r.nextBool() ? sixteenBit : mixed);

            a.layout (shape);

            if (shape == filtered)
                a.shift (pick (r, 1, 4));

            const auto available = shape == eightBit ? 4 : (shape == mixed ? 3 : 2);
            const int voices = isDrum ? 1 : pick (r, 1, available);

            if (category == lead || isBass) a.mono(); else if (category == keys) a.poly(); else a.layer();
            if (r.nextInt (4) == 0) a.poly9();

            for (int v = 1; v <= voices; ++v)
            {
                const auto shapeOf = shapeFor (category, r);
                const PokeyDistortion tonal[] { pure, pure, pure, gritty, buzz };
                const PokeyDistortion noisy[] { noise, crackle, rough };
                auto d = isDrum ? noisy[r.nextInt (3)] : (isBass ? (r.nextBool() ? buzz : tonal[r.nextInt (5)]) : tonal[r.nextInt (5)]);

                if (category == fx && r.nextInt (3) == 0)
                    d = (PokeyDistortion) r.nextInt (6);

                a.voice (v, d, v == 1 ? 14 : pick (r, 7, 11), milliseconds (shapeOf.attack, 2000.0f), milliseconds (shapeOf.decay, 2500.0f),
                         juce::roundToInt (shapeOf.sustain * 15.0f), milliseconds (shapeOf.release, 2500.0f));

                const int intervals[] { 0, 0, 12, 7, -12, 19 };
                a.tune (v, (v == 1 ? 0 : intervals[r.nextInt (6)]) + (isBass ? -12 : 0) + (isDrum ? pick (r, 0, 24) : 0), v == 1 ? 0 : pick (r, -12, 12));
            }

            if (category == fx && r.nextBool())
                a.lfoFilter (pickf (r, 400.0f, 2500.0f), pickf (r, 0.2f, 0.8f), pickf (r, 0.2f, 0.5f), pickf (r, 0.1f, 10.0f), (LfoShape) r.nextInt (5));

            addTricks (a, category, voices, r);
            return a;
        }
    }

    const std::vector<Preset>& factory()
    {
        static const std::vector<Preset> list = []
        {
            std::vector<Preset> all;
            addSid (all);
            addAy (all);
            addPaula (all);
            addPokey (all);
            return all;
        }();

        return list;
    }

    Preset generate (const juce::String& chip, const juce::String& category, juce::Random& random)
    {
        const auto chosen = category.isNotEmpty() ? category : categories()[random.nextInt (categories().size())];
        auto preset = chip == "AY" ? generateAy (chosen, random)
                    : chip == "Paula" ? generatePaula (chosen, random)
                    : chip == "POKEY" ? generatePokey (chosen, random)
                                      : generateSid (chosen, random);
        preset.source = Source::generated;
        return preset;
    }
}
