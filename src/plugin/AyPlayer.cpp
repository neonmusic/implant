#include "AyPlayer.h"
#include "ImplantParams.h"

AyPlayer::AyPlayer (juce::AudioProcessorValueTreeState& state)
{
    auto raw = [&state] (const juce::String& id) { return state.getRawParameterValue (id); };

    for (int v = 0; v < 3; ++v)
    {
        auto id = [v] (const char* name) { return ImplantParams::ayVoiceId (v, name); };
        voices[v] = { raw (id ("on")), raw (id ("tone")), raw (id ("noise")), raw (id ("buzz")), raw (id ("transpose")), raw (id ("fine")),
                      raw (id ("volume")), raw (id ("attack")), raw (id ("decay")), raw (id ("sustain")), raw (id ("release")), raw (id ("keys")) };
    }

    model = raw ("ay_model");          clock = raw ("ay_clock");          noisePeriod = raw ("ay_noise");
    shape = raw ("ay_shape");          buzzOctave = raw ("ay_buzz_octave"); frameRate = raw ("ay_frame_rate");
    trickKnobs.attach (state, 3, [] (int v) { return ImplantParams::ayVoiceId (v, ""); }, false);
}

void AyPlayer::prepare (double sampleRate, int maximumBlock)
{
    rate = sampleRate;
    chips.prepare (sampleRate, maximumBlock);
    reset();
}

void AyPlayer::reset()
{
    for (auto& chip : envelopes)
        for (auto& e : chip)
            e = {};

    for (auto& w : written)
        w.fill (-1);

    buzzAge.fill (0);
    buzzRestarted.fill (0);
    buzzCounter = 0;
    tricks.reset();
}

int AyPlayer::frameLength() const
{
    return juce::roundToInt (rate / (*frameRate > 0.5f ? 60.0 : 50.0));
}

int AyPlayer::framesFor (float ms) const
{
    const auto perSecond = *frameRate > 0.5f ? 60.0f : 50.0f;
    return juce::roundToInt (ms * 0.001f * perSecond);
}

bool AyPlayer::usable (int voice) const
{
    const auto& p = voices[voice % 3];
    return *p.on > 0.5f && *p.keys > 0.5f;
}

void AyPlayer::write (int chip, int address, int value, bool force)
{
    auto& w = written[(size_t) chip][(size_t) address];

    if (w == value && ! force)
        return;

    w = value;
    chips.chip (chip).writeRegister ((uint8_t) address, (uint8_t) value);
}

void AyPlayer::frame()
{
    // L'inviluppo software: un passo per fotogramma (in volume, come i player dello Spectrum)
    for (auto& chip : envelopes)
        for (int v = 0; v < 3; ++v)
        {
            const auto& p = voices[v];
            chip[(size_t) v].step (framesFor (*p.attack), framesFor (*p.decay), *p.sustain / 15.0f, framesFor (*p.release));
        }

    tricks.frame (trickKnobs.voiceSettings (perSecond()), trickKnobs.chipSettings (perSecond()));
}

void AyPlayer::update (const Plans& plans, int activeChips, float bend)
{
    const auto newModel = *model > 0.5f ? AyModel::ym2149 : AyModel::ay8910;

    if (chips.getModel() != newModel)
        chips.setModel (newModel);

    static constexpr double clocks[] { AyClock::spectrum, AyClock::cpc, AyClock::msx, AyClock::atariSt };
    const auto newClock = clocks[juce::jlimit (0, 3, (int) *clock)];

    if (std::abs (chips.getClock() - newClock) > 1.0)
        chips.setClock (newClock);

    chips.setChipCount (activeChips);
    const auto shapeValue = juce::jlimit (0, 15, (int) *shape);
    const auto trickVoices = trickKnobs.voiceSettings (perSecond());
    const auto trickChip = trickKnobs.chipSettings (perSecond());

    for (int c = 0; c < maxChips; ++c)
    {
        int mixer = 0x3f;   // tutto spento; si accende quello che serve
        int lead = -1;      // il canale buzz partito per ultimo, col tasto giù: comanda l'inviluppo hardware

        for (int v = 0; v < 3; ++v)
        {
            const auto& p = voices[v];
            const auto& plan = plans[(size_t) c][(size_t) v];
            auto& e = envelopes[(size_t) c][(size_t) v];
            const auto on = *p.on > 0.5f && c < activeChips;
            const auto gate = on && plan.gate;

            // Il gate: una nota nuova (o ripartita) riparte dall'attack, da zero; chiuso, il release
            if (gate && (! e.gate || plan.retrigger))
            {
                e.start (framesFor (*p.attack));

                if (*p.buzz > 0.5f)
                    buzzAge[(size_t) (c * 3 + v)] = ++buzzCounter;
            }
            else if (! gate && e.gate)
            {
                e.release();
            }

            e.gate = gate;

            // La nota: quella della tastiera (o, se il canale non la segue, il Do più basso del MIDI) più trasposizione e fine;
            // i trucchi la muovono, il pitch bend sta sopra
            const auto keyed = *p.keys > 0.5f;
            tricks.update (c, v, gate, plan.retrigger, (keyed ? (float) plan.note : 0.0f) + *p.transpose + *p.fine / 100.0f,
                           trickVoices[(size_t) v], trickChip);
            const auto note = tricks.pitch (c, v) + (keyed ? bend : 0.0f);
            const auto hz = 440.0 * std::pow (2.0, (note - 69.0) / 12.0);
            const auto period = AyClock::toneFor (hz, chips.getClock());
            write (c, v * 2, period & 0xff);
            write (c, v * 2 + 1, period >> 8);

            // Il mixer: quadra e rumore (0 = acceso)
            // Il colpo di rumore all'inizio della nota: solo rumore per qualche fotogramma
            const auto hit = on && tricks.noise (c, v);
            if (on && *p.tone > 0.5f && ! hit)  mixer &= ~(1 << v);
            if (on && (*p.noise > 0.5f || hit)) mixer &= ~(1 << (v + 3));

            // Il volume: il buzz usa l'inviluppo hardware finché il tasto è giù; gli altri il volume del player
            int amplitude = 0;

            if (on && *p.buzz > 0.5f)
            {
                amplitude = gate ? 0x10 : 0;

                if (gate && (lead < 0 || buzzAge[(size_t) (c * 3 + v)] > buzzAge[(size_t) (c * 3 + lead)]))
                    lead = v;
            }
            else if (on)
            {
                amplitude = juce::roundToInt (e.level * *p.volume);
            }

            write (c, 8 + v, amplitude);
        }

        // Il buzz: l'inviluppo hardware gira alla frequenza della nota del canale buzz partito per ultimo; per ogni nota
        // buzz nuova riparte (scrivere la forma lo rimette all'inizio)
        if (lead >= 0)
        {
            const auto& p = voices[lead];
            const auto note = tricks.pitch (c, lead) + (*p.keys > 0.5f ? bend : 0.0f);
            const auto hz = 440.0 * std::pow (2.0, (note - 69.0) / 12.0) * std::pow (2.0, (double) *buzzOctave);
            const auto period = AyClock::envelopeFor (hz, chips.getClock());
            write (c, 11, period & 0xff);
            write (c, 12, period >> 8);

            const auto age = buzzAge[(size_t) (c * 3 + lead)];
            write (c, 13, shapeValue, age != buzzRestarted[(size_t) c]);
            buzzRestarted[(size_t) c] = age;
        }

        write (c, 6, juce::jlimit (0, 31, (int) *noisePeriod));
        write (c, 7, mixer);
    }
}
