#pragma once

#include "ImplantParams.h"
#include "PlayerTricks.h"

#include <juce_audio_processors/juce_audio_processors.h>

// Le manopole dei trucchi da player di un chip, lette dal thread audio e trasformate in fotogrammi.
// prefix: il nome delle manopole di una voce ("v1_", "ay2_", "pa3_"); quelle che un chip non ha restano nulle.
struct TrickParams
{
    struct VoiceKnobs
    {
        std::atomic<float>* vibrato = nullptr; std::atomic<float>* slide = nullptr; std::atomic<float>* slideTime = nullptr;
        std::atomic<float>* noiseHit = nullptr; std::atomic<float>* arp = nullptr; std::atomic<float>* pwm = nullptr;
        std::atomic<float>* pwmRate = nullptr;
    };

    std::array<VoiceKnobs, PlayerTricks::maxVoices> voices {};
    std::atomic<float>* chord = nullptr; std::atomic<float>* speed = nullptr; std::atomic<float>* vibratoRate = nullptr;
    std::atomic<float>* vibratoDelay = nullptr; std::atomic<float>* glide = nullptr; std::atomic<float>* sweep = nullptr;
    std::atomic<float>* sweepTime = nullptr;
    int count = 0;

    template <typename IdFor>
    void attach (juce::AudioProcessorValueTreeState& state, int voiceCount, IdFor&& idFor, bool hasSweep)
    {
        auto raw = [&state] (const juce::String& id) { return state.getRawParameterValue (id); }; // nullptr se non c'è
        count = voiceCount;

        for (int v = 0; v < voiceCount; ++v)
        {
            const juce::String prefix = idFor (v);
            voices[(size_t) v] = { raw (prefix + "vibrato"), raw (prefix + "slide"), raw (prefix + "slide_time"), raw (prefix + "noise_hit"),
                                   raw (prefix + "arp"), raw (prefix + "pwm"), raw (prefix + "pwm_rate") };
        }

        chord = raw ("arp_chord");          speed = raw ("arp_speed");      vibratoRate = raw ("vibrato_rate");
        vibratoDelay = raw ("vibrato_delay"); glide = raw ("glide");

        if (hasSweep)
        {
            sweep = raw ("filter_sweep");
            sweepTime = raw ("filter_sweep_time");
        }
    }

    static int framesFor (const std::atomic<float>* ms, double fps)
    {
        return ms == nullptr ? 0 : juce::roundToInt (ms->load() * 0.001 * fps);
    }

    static float valueOf (const std::atomic<float>* knob) { return knob == nullptr ? 0.0f : knob->load(); }

    std::array<PlayerTricks::Voice, PlayerTricks::maxVoices> voiceSettings (double fps) const
    {
        std::array<PlayerTricks::Voice, PlayerTricks::maxVoices> out {};

        for (int v = 0; v < count; ++v)
        {
            const auto& k = voices[(size_t) v];
            auto& o = out[(size_t) v];
            o.vibrato = valueOf (k.vibrato);
            o.slide = valueOf (k.slide);
            o.slideFrames = std::abs (o.slide) > 0.0f ? std::max (1, framesFor (k.slideTime, fps)) : 0;
            o.noiseFrames = juce::roundToInt (valueOf (k.noiseHit));
            o.arp = valueOf (k.arp) > 0.5f;
            o.pwm = valueOf (k.pwm);
            o.pwmRate = valueOf (k.pwmRate);
        }

        return out;
    }

    PlayerTricks::Chip chipSettings (double fps) const
    {
        PlayerTricks::Chip c;
        c.chord = juce::roundToInt (valueOf (chord));
        c.arpSpeed = std::max (1, juce::roundToInt (valueOf (speed)));
        c.vibratoRate = valueOf (vibratoRate);
        c.vibratoDelay = framesFor (vibratoDelay, fps);
        c.glideFrames = framesFor (glide, fps);
        c.filterSweep = valueOf (sweep);
        c.sweepFrames = std::abs (c.filterSweep) > 0.0f ? std::max (1, framesFor (sweepTime, fps)) : 0;
        c.framesPerSecond = fps;
        return c;
    }
};
