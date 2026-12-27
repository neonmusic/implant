#pragma once

#include <array>
#include <cmath>

// I "trucchi da player": quello che i programmi musicali del C64, dello Spectrum e i tracker dell'Amiga facevano a ogni
// fotogramma (50 al secondo in Europa, 60 in America) scrivendo i registri del chip. Il chip non cambia: cambiano solo
// le scritture, come sulle macchine vere. Per questo vanno a gradini, un passo per fotogramma.
// - Arpeggio: la nota salta fra le note di un accordo, un gradino ogni "speed" fotogrammi (l'accordo "finto" dei chip).
// - Vibrato: l'altezza oscilla di qualche cent, dopo un ritardo.
// - Slide: la nota parte più in alto (o più in basso) e scivola alla sua altezza (casse, tom, laser).
// - Glide: fra una nota e la successiva l'altezza scivola invece di saltare.
// - Noise hit: i primi fotogrammi della nota sono rumore (la batteria del C64: un colpo di rumore, poi il tono).
// - PWM (SID): la larghezza dell'impulso si allarga e si stringe.
// - Filter sweep (SID): il cutoff del chip parte spostato e torna al suo posto (per chip: il filtro è uno per chip).
// Il player di ogni chip dice a ogni aggiornamento dove sta la nota di ogni voce (update) e a ogni fotogramma fa fare
// un passo ai trucchi (frame); poi legge l'altezza, se suona il rumore, lo spostamento dell'impulso e del cutoff.
class PlayerTricks
{
public:
    static constexpr int maxChips = 8, maxVoices = 4;

    // Le manopole di una voce
    struct Voice
    {
        float vibrato = 0.0f;    // cent
        float slide = 0.0f;      // semitoni all'inizio della nota (scivola a zero)
        int slideFrames = 0;     // in quanti fotogrammi (0: niente slide)
        int noiseFrames = 0;     // quanti fotogrammi di rumore all'inizio
        bool arp = false;        // segue l'arpeggio
        float pwm = 0.0f;        // quanto si sposta la larghezza dell'impulso (in valori del registro, 0…2048)
        float pwmRate = 0.0f;    // quante volte al secondo va avanti e indietro
    };

    // Le manopole di tutto il chip
    struct Chip
    {
        int chord = 0;            // 0 = niente arpeggio (vedi chordNames)
        int arpSpeed = 1;         // fotogrammi per nota dell'arpeggio
        float vibratoRate = 5.0f; // Hz
        int vibratoDelay = 0;     // fotogrammi
        int glideFrames = 0;      // 0 = niente glide
        float filterSweep = 0.0f; // valori del cutoff all'inizio della nota (scivola a zero)
        int sweepFrames = 0;
        double framesPerSecond = 50.0;
    };

    // Gli accordi dell'arpeggio, in semitoni sopra la nota
    static constexpr int chordCount = 11;
    static const char* const* chordNames();

    void reset();

    // A ogni aggiornamento: il gate e l'altezza (semitoni MIDI, senza pitch bend) di una voce. Una nota che parte (gate
    // che si apre o che riparte) fa ripartire i suoi trucchi; un'altezza nuova senza ripartire scivola col glide
    void update (int chip, int voice, bool gate, bool retrigger, float pitch, const Voice&, const Chip&);

    // Un fotogramma: tutti i trucchi fanno un passo
    void frame (const std::array<Voice, maxVoices>&, const Chip&);

    // Da leggere dopo update(): l'altezza da suonare (semitoni MIDI, senza pitch bend)
    float pitch (int chip, int voice) const { const auto& s = state[(size_t) chip][(size_t) voice]; return s.glide + s.offset; }
    bool noise (int chip, int voice) const  { return state[(size_t) chip][(size_t) voice].noise; }
    float pwmOffset (int chip, int voice) const { return state[(size_t) chip][(size_t) voice].pwm; }
    float cutoffOffset (int chip) const { return sweep[(size_t) chip]; }

private:
    struct VoiceState
    {
        bool gate = false, known = false;  // known: ha già suonato una nota (il glide parte da lì)
        int age = 0;                       // fotogrammi dall'inizio della nota
        float target = 60.0f;              // l'altezza della nota
        float glide = 60.0f, glideFrom = 60.0f;
        int glideAge = 0;
        float offset = 0.0f;               // arpeggio + slide + vibrato, in semitoni
        bool noise = false;
        float pwm = 0.0f;
        double pwmPhase = 0.0;
    };

    std::array<std::array<VoiceState, maxVoices>, maxChips> state {};
    std::array<int, maxChips> sweepAge {};
    std::array<float, maxChips> sweep {};

    static void compute (VoiceState&, const Voice&, const Chip&);
};
