#include "PokeyPlayer.h"
#include "ImplantParams.h"

#include <numeric>

namespace
{
    // Quanti giri del divisore fa la sequenza che si sente, per un divisore di "period" colpi di clock:
    // Pure si capovolge a ogni giro (2); Buzz legge il 4 bit (15 punti, meno se il periodo ha un 3 o un 5 in comune
    // col 15); Gritty: il 5 bit lascia passare 15 giri su 31, così l'uscita torna uguale dopo 62 (se il periodo non è
    // un multiplo di 31: lì il 5 bit è fermo e resta il tono puro). I rumori: il divisore dà solo il colore (2)
    int cycleOf (long period, int distortion)
    {
        switch (distortion)
        {
            case 1:
            {
                const auto points = 15 / (int) std::gcd (period, 15L);
                return points > 1 ? points : 2;
            }

            case 2: return period % 31 == 0 ? 2 : 62;
            default: return 2;
        }
    }

    // Le sequenze possibili di una distorsione (per stimare il divisore a 16 bit)
    std::vector<int> possibleCycles (int distortion)
    {
        switch (distortion)
        {
            case 1: return { 15, 5, 3 };
            case 2: return { 62, 2 };
            default: return { 2 };
        }
    }

    double distance (double a, double b) { return std::abs (std::log (a / b)); }
}

const juce::StringArray& PokeyPlayer::distortionNames()
{
    static const juce::StringArray names { "Pure", "Buzz", "Gritty", "Rough", "Noise", "Crackle" };
    return names;
}

int PokeyPlayer::distortionBits (int distortion)
{
    // Pure $A, Buzz $C (il 4 bit), Gritty $2 (il 5 bit sul tono), Rough $4 (5 + 4), Noise $8 (il 17 bit), Crackle $0 (5 + 17)
    static constexpr int bits[] { 0xa0, 0xc0, 0x20, 0x40, 0x80, 0x00 };
    return bits[juce::jlimit (0, 5, distortion)];
}

double PokeyPlayer::pitchOf8 (int audf, int distortion, double clock, int base)
{
    const auto period = (long) (audf + 1) * base;
    return clock / (double) period / cycleOf (period, distortion);
}

double PokeyPlayer::pitchOf16 (int audf, int distortion, double clock)
{
    const auto period = (long) audf + 7;
    return clock / (double) period / cycleOf (period, distortion);
}

int PokeyPlayer::divider8 (double hz, int distortion, double clock, int base)
{
    // Solo 256 divisori: si provano tutti
    int best = 0;
    auto bestDistance = 1.0e9;

    for (int audf = 0; audf < 256; ++audf)
        if (const auto d = distance (pitchOf8 (audf, distortion, clock, base), hz); d < bestDistance)
        {
            bestDistance = d;
            best = audf;
        }

    return best;
}

int PokeyPlayer::divider16 (double hz, int distortion, double clock)
{
    // Intorno a dove cadrebbe per ognuna delle sequenze possibili
    int best = 0;
    auto bestDistance = 1.0e9;

    for (const auto cycle : possibleCycles (distortion))
    {
        const auto centre = (long) std::lround (clock / (hz * cycle) - 7.0);

        for (auto audf = centre - 4; audf <= centre + 4; ++audf)
        {
            const auto n = (int) juce::jlimit (0L, 65535L, audf);

            if (const auto d = distance (pitchOf16 (n, distortion, clock), hz); d < bestDistance)
            {
                bestDistance = d;
                best = n;
            }
        }
    }

    return best;
}

PokeyPlayer::PokeyPlayer (juce::AudioProcessorValueTreeState& state)
{
    auto raw = [&state] (const juce::String& id) { return state.getRawParameterValue (id); };

    for (int v = 0; v < voices; ++v)
    {
        auto id = [v] (const char* name) { return ImplantParams::pokeyVoiceId (v, name); };
        params[v] = { raw (id ("on")), raw (id ("distortion")), raw (id ("transpose")), raw (id ("fine")), raw (id ("volume")),
                      raw (id ("attack")), raw (id ("decay")), raw (id ("sustain")), raw (id ("release")), raw (id ("keys")) };
    }

    layoutParam = raw ("pk_layout");  machine = raw ("pk_clock");  base15 = raw ("pk_base");
    poly9 = raw ("pk_poly9");          filterShift = raw ("pk_filter_shift");
    trickKnobs.attach (state, voices, [] (int v) { return ImplantParams::pokeyVoiceId (v, ""); }, false);
}

void PokeyPlayer::prepare (double sampleRate, int maximumBlock)
{
    rate = sampleRate;
    chips.prepare (sampleRate, maximumBlock);
    reset();
}

void PokeyPlayer::reset()
{
    for (auto& chip : envelopes)
        for (auto& e : chip)
            e = {};

    for (auto& w : written)
        w.fill (-1);

    for (auto& chip : tunings)
        chip.fill ({});

    tricks.reset();
}

double PokeyPlayer::perSecond() const
{
    return *machine > 0.5f ? 60.0 : 50.0;
}

double PokeyPlayer::clockHz() const
{
    return *machine > 0.5f ? PokeyClock::ntsc : PokeyClock::pal;
}

int PokeyPlayer::frameLength() const
{
    return juce::roundToInt (rate / perSecond());
}

int PokeyPlayer::framesFor (float ms) const
{
    return juce::roundToInt (ms * 0.001 * perSecond());
}

PokeyPlayer::Layout PokeyPlayer::layout() const
{
    return (Layout) juce::jlimit (0, 3, (int) std::lround (layoutParam->load()));
}

int PokeyPlayer::voiceCount() const
{
    switch (layout())
    {
        case Layout::eightBit:   return 4;
        case Layout::mixed:      return 3;
        case Layout::sixteenBit:
        case Layout::filter:     break;
    }

    return 2;
}

bool PokeyPlayer::usable (int voice) const
{
    if (voice % voices >= voiceCount())
        return false;

    const auto& p = params[voice % voices];
    return *p.on > 0.5f && *p.keys > 0.5f;
}

void PokeyPlayer::write (int chip, int address, int value)
{
    auto& w = written[(size_t) chip][(size_t) address];

    if (w == value)
        return;

    w = value;
    chips.chip (chip).writeRegister ((uint8_t) address, (uint8_t) value);
}

int PokeyPlayer::dividerFor (int chip, int voice, double hz, int distortion, bool sixteen)
{
    auto& t = tunings[(size_t) chip][(size_t) voice];
    const auto clock = clockHz();
    const auto base = *base15 > 0.5f ? PokeyClock::divide15 : PokeyClock::divide64;

    if (std::abs (t.hz - hz) > 1.0e-6 || t.distortion != distortion || std::abs (t.clock - clock) > 0.5 || t.base != base || t.bits != (sixteen ? 16 : 8))
    {
        t = { hz, clock, distortion, base, sixteen ? 16 : 8, sixteen ? divider16 (hz, distortion, clock) : divider8 (hz, distortion, clock, base) };
    }

    return t.divider;
}

void PokeyPlayer::frame()
{
    // L'inviluppo software: un passo per fotogramma (il volume a 16 gradini, come in RMT)
    for (auto& chip : envelopes)
        for (int v = 0; v < voices; ++v)
        {
            const auto& p = params[v];
            chip[(size_t) v].step (framesFor (*p.attack), framesFor (*p.decay), *p.sustain / 15.0f, framesFor (*p.release));
        }

    tricks.frame (trickKnobs.voiceSettings (perSecond()), trickKnobs.chipSettings (perSecond()));
}

void PokeyPlayer::update (const Plans& plans, int activeChips, float bend)
{
    if (std::abs (chips.getClock() - clockHz()) > 1.0)
        chips.setClock (clockHz());

    chips.setChipCount (activeChips);
    const auto shape = layout();
    const auto count = voiceCount();
    const auto trickVoices = trickKnobs.voiceSettings (perSecond());
    const auto trickChip = trickKnobs.chipSettings (perSecond());

    // Dove esce ogni voce e come conta il chip
    int audctl = (*poly9 > 0.5f ? Pokey::poly9 : 0) | (*base15 > 0.5f ? Pokey::clock15 : 0);

    switch (shape)
    {
        case Layout::eightBit:   chips.setRouting ({ 0, 1, 2, 3 }); break;
        case Layout::sixteenBit: chips.setRouting ({ 1, 3, -1, -1 }); audctl |= Pokey::join12 | Pokey::fast1 | Pokey::join34 | Pokey::fast3; break;
        case Layout::mixed:      chips.setRouting ({ 1, 2, 3, -1 }); audctl |= Pokey::join12 | Pokey::fast1; break;
        case Layout::filter:     chips.setRouting ({ 0, 1, -1, -1 }); audctl |= Pokey::filter1by3 | Pokey::filter2by4; break;
    }

    for (int c = 0; c < maxChips; ++c)
    {
        std::array<int, 4> audf {}, audc {};

        for (int v = 0; v < voices; ++v)
        {
            const auto& p = params[v];
            const auto& plan = plans[(size_t) c][(size_t) v];
            auto& e = envelopes[(size_t) c][(size_t) v];
            const auto on = *p.on > 0.5f && c < activeChips && v < count;
            const auto gate = on && plan.gate;

            // Il gate: una nota nuova (o ripartita) riparte dall'attack; chiuso, il release
            if (gate && (! e.gate || plan.retrigger))
                e.start (framesFor (*p.attack));
            else if (! gate && e.gate)
                e.release();

            e.gate = gate;

            const auto keyed = *p.keys > 0.5f;
            tricks.update (c, v, gate, plan.retrigger, (keyed ? (float) plan.note : 0.0f) + *p.transpose + *p.fine / 100.0f,
                           trickVoices[(size_t) v], trickChip);

            if (v >= count)
                continue;

            // La nota (coi trucchi e il pitch bend), la distorsione (il colpo di rumore: Noise per i primi fotogrammi)
            const auto note = tricks.pitch (c, v) + (keyed ? bend : 0.0f);
            const auto hz = 440.0 * std::pow (2.0, (note - 69.0) / 12.0);
            const auto distortion = on && tricks.noise (c, v) ? 4 : juce::jlimit (0, 5, (int) *p.distortion);
            const auto volume = on ? juce::jlimit (0, 15, juce::roundToInt (e.level * *p.volume)) : 0;
            const auto control = distortionBits (distortion) | volume;
            const auto sixteen = shape == Layout::sixteenBit || (shape == Layout::mixed && v == 0);
            const auto divider = dividerFor (c, v, hz, distortion, sixteen);

            if (sixteen)
            {
                // Due canali: il primo le cifre basse (muto), il secondo le alte e suona
                const auto low = shape == Layout::sixteenBit ? v * 2 : 0;
                audf[(size_t) low] = divider & 0xff;
                audf[(size_t) low + 1] = divider >> 8;
                audc[(size_t) low + 1] = control;
            }
            else
            {
                const auto channel = shape == Layout::mixed ? v + 1 : v;
                audf[(size_t) channel] = divider;
                audc[(size_t) channel] = control;

                // Col filtro il canale 3 (o 4) dà il ritmo, sulla nota spostata, senza suonare
                if (shape == Layout::filter)
                    audf[(size_t) channel + 2] = juce::jlimit (0, 255, divider + (int) std::lround (filterShift->load()));
            }
        }

        write (c, Pokey::audctl, audctl);

        for (int ch = 0; ch < 4; ++ch)
        {
            write (c, Pokey::audf (ch), audf[(size_t) ch]);
            write (c, Pokey::audc (ch), audc[(size_t) ch]);
        }
    }
}
