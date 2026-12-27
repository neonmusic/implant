#include "PlayerTricks.h"

#include <algorithm>

namespace
{
    // Le note degli accordi (fino a 4), -1 dove finiscono
    constexpr int chords[PlayerTricks::chordCount][4] {
        { 0, -1, -1, -1 },   // Off
        { 0, 12, -1, -1 },   // Octave
        { 0, 7, -1, -1 },    // Fifth
        { 0, 7, 12, -1 },    // Power
        { 0, 4, 7, -1 },     // Major
        { 0, 3, 7, -1 },     // Minor
        { 0, 4, 7, 11 },     // Major 7
        { 0, 3, 7, 10 },     // Minor 7
        { 0, 4, 7, 10 },     // Dominant 7
        { 0, 5, 7, -1 },     // Sus 4
        { 0, 3, 6, -1 },     // Diminished
    };

    constexpr double twoPi = 6.283185307179586;
}

const char* const* PlayerTricks::chordNames()
{
    static const char* const names[chordCount] { "Off", "Octave", "Fifth", "Power", "Major", "Minor", "Major 7", "Minor 7",
                                                 "Dominant 7", "Sus 4", "Diminished" };
    return names;
}

void PlayerTricks::reset()
{
    for (auto& chip : state)
        chip.fill ({});

    sweepAge.fill (0);
    sweep.fill (0.0f);
}

// Arpeggio, slide, vibrato e rumore per l'età della nota (in fotogrammi)
void PlayerTricks::compute (VoiceState& s, const Voice& v, const Chip& c)
{
    float offset = 0.0f;

    if (v.arp && c.chord > 0 && c.chord < chordCount)
    {
        const auto* notes = chords[c.chord];
        const auto length = (int) std::count_if (notes, notes + 4, [] (int n) { return n >= 0; });
        offset += (float) notes[(s.age / std::max (1, c.arpSpeed)) % length];
    }

    if (v.slideFrames > 0 && s.age < v.slideFrames)
        offset += v.slide * (1.0f - (float) s.age / (float) v.slideFrames);

    if (v.vibrato > 0.0f && s.age >= c.vibratoDelay)
    {
        const auto t = (double) (s.age - c.vibratoDelay) / c.framesPerSecond;
        offset += v.vibrato / 100.0f * (float) std::sin (twoPi * c.vibratoRate * t);
    }

    s.offset = offset;
    s.noise = s.age < v.noiseFrames;

    // Il PWM: un triangolo da 0 a pwm e ritorno, che riparte con la nota
    const auto phase = s.pwmPhase - std::floor (s.pwmPhase);
    s.pwm = v.pwm * (float) (phase < 0.5 ? phase * 2.0 : 2.0 - phase * 2.0);
}

void PlayerTricks::update (int chip, int voice, bool gate, bool retrigger, float pitch, const Voice& v, const Chip& c)
{
    auto& s = state[(size_t) chip][(size_t) voice];
    const auto starts = gate && (! s.gate || retrigger);
    s.gate = gate;

    // L'altezza: col glide scivola dalla nota di prima (anche a una nota nuova), senza saltare
    if (std::abs (pitch - s.target) > 1.0e-6f || ! s.known)
    {
        s.target = pitch;
        s.glideFrom = s.glide;
        s.glideAge = 0;

        if (c.glideFrames <= 0 || ! s.known)
            s.glide = pitch;

        s.known = true;
    }

    if (starts)
    {
        s.age = 0;
        s.pwmPhase = 0.0;
        sweepAge[(size_t) chip] = 0;
        sweep[(size_t) chip] = c.sweepFrames > 0 ? c.filterSweep : 0.0f;
        compute (s, v, c);
    }
}

void PlayerTricks::frame (const std::array<Voice, maxVoices>& voices, const Chip& c)
{
    for (size_t chip = 0; chip < state.size(); ++chip)
    {
        for (size_t v = 0; v < (size_t) maxVoices; ++v)
        {
            auto& s = state[chip][v];
            ++s.age;
            s.pwmPhase += voices[v].pwmRate / c.framesPerSecond;

            if (std::abs (s.glide - s.target) > 1.0e-6f)
            {
                ++s.glideAge;
                s.glide = c.glideFrames <= 0 || s.glideAge >= c.glideFrames
                              ? s.target
                              : s.glideFrom + (s.target - s.glideFrom) * (float) s.glideAge / (float) c.glideFrames;
            }

            compute (s, voices[v], c);
        }

        ++sweepAge[chip];
        sweep[chip] = c.sweepFrames > 0 && sweepAge[chip] < c.sweepFrames
                          ? c.filterSweep * (1.0f - (float) sweepAge[chip] / (float) c.sweepFrames)
                          : 0.0f;
    }
}
