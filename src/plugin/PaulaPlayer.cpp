#include "PaulaPlayer.h"
#include "ImplantParams.h"

PaulaPlayer::PaulaPlayer (juce::AudioProcessorValueTreeState& state)
{
    auto raw = [&state] (const juce::String& id) { return state.getRawParameterValue (id); };

    for (int v = 0; v < voices; ++v)
    {
        auto id = [v] (const char* name) { return ImplantParams::paulaVoiceId (v, name); };
        params[v] = { raw (id ("on")), raw (id ("wave")), raw (id ("transpose")), raw (id ("fine")), raw (id ("volume")),
                      raw (id ("attack")), raw (id ("decay")), raw (id ("sustain")), raw (id ("release")), raw (id ("keys")) };
    }

    model = raw ("pa_model");  clock = raw ("pa_clock");  led = raw ("pa_led");  width = raw ("pa_width");
    trickKnobs.attach (state, voices, [] (int v) { return ImplantParams::paulaVoiceId (v, ""); }, false);

    // La parte di fabbrica della chip RAM: silenzio, forme, rumore
    for (const auto& [address, data] : PaulaSamples::factoryMemory())
        chips.loadMemory (address, data.data(), data.size());
}

void PaulaPlayer::prepare (double sampleRate, int maximumBlock)
{
    rate = sampleRate;
    chips.prepare (sampleRate, maximumBlock);
    reset();
}

void PaulaPlayer::reset()
{
    for (auto& chip : envelopes)
        for (auto& e : chip)
            e = {};

    for (auto& chip : written)
        for (auto& w : chip)
            w = {};

    tricks.reset();
}

double PaulaPlayer::perSecond() const
{
    return *clock > 0.5f ? 60.0 : 50.0;
}

int PaulaPlayer::frameLength() const
{
    return juce::roundToInt (rate / perSecond());
}

int PaulaPlayer::framesFor (float ms) const
{
    return juce::roundToInt (ms * 0.001 * perSecond());
}

bool PaulaPlayer::usable (int voice) const
{
    const auto& p = params[voice % voices];
    return *p.on > 0.5f && *p.keys > 0.5f;
}

void PaulaPlayer::setSample (int slot, const int8_t* data, uint32_t bytes, uint32_t loopStart, uint32_t loopBytes)
{
    bytes = std::min (bytes, PaulaSamples::maxUserBytes) & ~1u;
    chips.loadMemory (PaulaSamples::userStart + (uint32_t) slot * PaulaSamples::userStride, data, bytes);
    samples[(size_t) slot] = { bytes, loopStart & ~1u, loopStart + loopBytes <= bytes ? loopBytes & ~1u : 0u };
}

void PaulaPlayer::frame()
{
    // L'inviluppo software: un passo per fotogramma (in volume, come i tracker)
    for (auto& chip : envelopes)
        for (int v = 0; v < voices; ++v)
        {
            const auto& p = params[v];
            chip[(size_t) v].step (framesFor (*p.attack), framesFor (*p.decay), *p.sustain / 64.0f, framesFor (*p.release));
        }

    tricks.frame (trickKnobs.voiceSettings (perSecond()), trickKnobs.chipSettings (perSecond()));
}

// La nota che i trucchi dicono (dopo update()), col pitch bend sopra se il canale segue la tastiera
double PaulaPlayer::hzFor (int chip, int voice, float bend) const
{
    const auto played = tricks.pitch (chip, voice) + (*params[voice].keys > 0.5f ? bend : 0.0f);
    return 440.0 * std::pow (2.0, (played - 69.0) / 12.0);
}

// Il periodo per suonare hz: una forma ha "length" campioni per giro; un campione caricato suona alla sua altezza col
// Do centrale
int PaulaPlayer::periodFor (int chip, int voice, double hz) const
{
    const auto& w = written[(size_t) chip][(size_t) voice];
    const auto samplesPerSecond = w.user ? PaulaSamples::userRate * hz / 261.6255653 : hz * w.length;
    return PaulaClock::periodFor (samplesPerSecond, chips.getClock());
}

void PaulaPlayer::stop (int chip, int voice)
{
    auto& w = written[(size_t) chip][(size_t) voice];

    if (w.dma)
    {
        chips.chip (chip).writeWord (PaulaRegister::dmacon, (uint16_t) (1 << voice));
        w.dma = false;
    }
}

// Come ProTracker: DMA spento, il campione dall'inizio, DMA acceso; poi il loop (vale al giro dopo)
void PaulaPlayer::trigger (int chip, int voice, double hz)
{
    auto& w = written[(size_t) chip][(size_t) voice];
    auto& paula = chips.chip (chip);
    const auto wave = juce::jlimit (0, PaulaSamples::numWaves(), (int) *params[voice].wave);
    uint32_t address = 0, bytes = 0, loop = PaulaSamples::silence, loopBytes = 2;
    w.user = wave == PaulaSamples::numWaves();

    if (w.user)
    {
        const auto& slot = samples[(size_t) voice];

        if (slot.bytes == 0)
        {
            stop (chip, voice);
            return;
        }

        address = PaulaSamples::userStart + (uint32_t) voice * PaulaSamples::userStride;
        bytes = slot.bytes;

        if (slot.loopBytes > 0)
        {
            loop = address + slot.loopStart;
            loopBytes = slot.loopBytes;
        }
    }
    else if (PaulaSamples::isNoise (wave))
    {
        w.length = 32; // il rumore suona come una forma di 32 campioni: la nota dice quanto è fitto
        address = loop = PaulaSamples::noiseAddress;
        bytes = loopBytes = PaulaSamples::noiseBytes;
    }
    else
    {
        // La forma più lunga che il DMA riesce a suonare a questa nota
        w.length = 32;

        while (w.length > 8 && chips.getClock() / (hz * w.length) < 113.0)
            w.length /= 2;

        address = loop = PaulaSamples::waveAddress (wave, w.length);
        bytes = loopBytes = (uint32_t) w.length;
    }

    const auto base = PaulaRegister::channel (voice);
    paula.writeWord (PaulaRegister::dmacon, (uint16_t) (1 << voice));
    paula.writeWord ((uint16_t) (base + PaulaRegister::lch), (uint16_t) (address >> 16));
    paula.writeWord ((uint16_t) (base + PaulaRegister::lcl), (uint16_t) (address & 0xffff));
    paula.writeWord ((uint16_t) (base + PaulaRegister::len), (uint16_t) (bytes / 2));
    w.period = periodFor (chip, voice, hz);
    paula.writeWord ((uint16_t) (base + PaulaRegister::per), (uint16_t) w.period);
    paula.writeWord (PaulaRegister::dmacon, (uint16_t) (PaulaRegister::set | PaulaRegister::dmaEnable | (1 << voice)));
    paula.writeWord ((uint16_t) (base + PaulaRegister::lch), (uint16_t) (loop >> 16));
    paula.writeWord ((uint16_t) (base + PaulaRegister::lcl), (uint16_t) (loop & 0xffff));
    paula.writeWord ((uint16_t) (base + PaulaRegister::len), (uint16_t) (loopBytes / 2));
    w.dma = true;
}

void PaulaPlayer::update (const Plans& plans, int activeChips, float bend)
{
    // La macchina: A500 o A1200, PAL o NTSC, il filtro LED, la larghezza dello stereo
    const auto newModel = *model > 0.5f ? PaulaModel::a1200 : PaulaModel::a500;

    if (chips.getModel() != newModel)
        chips.setModel (newModel);

    const auto newClock = *clock > 0.5f ? PaulaClock::ntsc : PaulaClock::pal;

    if (std::abs (chips.getClock() - newClock) > 1.0)
        chips.setClock (newClock);

    chips.setLedFilter (*led > 0.5f);
    chips.setWidth (*width);
    chips.setChipCount (activeChips);
    const auto trickVoices = trickKnobs.voiceSettings (perSecond());
    const auto trickChip = trickKnobs.chipSettings (perSecond());

    for (int c = 0; c < maxChips; ++c)
        for (int v = 0; v < voices; ++v)
        {
            const auto& p = params[v];
            const auto& plan = plans[(size_t) c][(size_t) v];
            auto& e = envelopes[(size_t) c][(size_t) v];
            auto& w = written[(size_t) c][(size_t) v];
            const auto on = *p.on > 0.5f && c < activeChips;
            const auto gate = on && plan.gate;

            // La nota: quella della tastiera (o, se il canale non la segue, il Do più basso del MIDI) più trasposizione e
            // fine; i trucchi la muovono
            tricks.update (c, v, gate, plan.retrigger, (*p.keys > 0.5f ? (float) plan.note : 0.0f) + *p.transpose + *p.fine / 100.0f,
                           trickVoices[(size_t) v], trickChip);
            const auto hz = hzFor (c, v, bend);
            const auto base = PaulaRegister::channel (v);

            if (gate && (! e.gate || plan.retrigger))
            {
                e.start (framesFor (*p.attack));
                trigger (c, v, hz);
            }
            else if (! gate && e.gate)
            {
                e.release();
            }

            e.gate = gate;

            if (! on)
                stop (c, v);

            // Il periodo segue la nota (pitch bend compreso), il volume l'inviluppo
            if (w.dma)
                if (const auto period = periodFor (c, v, hz); period != w.period)
                {
                    w.period = period;
                    chips.chip (c).writeWord ((uint16_t) (base + PaulaRegister::per), (uint16_t) period);
                }

            const auto volume = on ? juce::roundToInt (e.level * *p.volume) : 0;

            if (volume != w.volume)
            {
                w.volume = volume;
                chips.chip (c).writeWord ((uint16_t) (base + PaulaRegister::vol), (uint16_t) volume);
            }
        }
}
