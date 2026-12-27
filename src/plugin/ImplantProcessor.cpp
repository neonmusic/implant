#include "ImplantProcessor.h"
#include "ImplantEditor.h"

ImplantProcessor::ImplantProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "Parameters", ImplantParams::createLayout (patch))
{
    auto raw = [this] (const juce::String& id) { return parameters.getRawParameterValue (id); };

    for (int v = 0; v < 3; ++v)
    {
        auto id = [v] (const char* name) { return ImplantParams::voiceId (v, name); };
        voiceParams[v] = { raw (id ("on")), raw (id ("triangle")), raw (id ("sawtooth")), raw (id ("pulse")), raw (id ("noise")),
                           raw (id ("pulse_width")), raw (id ("transpose")), raw (id ("fine")), raw (id ("attack")), raw (id ("decay")),
                           raw (id ("sustain")), raw (id ("release")), raw (id ("sync")), raw (id ("ring")), raw (id ("filter")), raw (id ("keys")) };
    }

    model = raw ("model");          clock = raw ("clock");          cutoff = raw ("cutoff");
    resonance = raw ("resonance");  lowpass = raw ("lowpass");      bandpass = raw ("bandpass");
    highpass = raw ("highpass");    volume = raw ("volume");        voice3Off = raw ("voice3off");
    authenticAdsr = raw ("authentic_adsr");                         safe = raw ("safe_output");
    bendRange = raw ("bend_range");
    playModeParam = raw ("play_mode");
    chipsParam = raw ("chips");
    hardRestart = raw ("hard_restart");
    chipFamily = raw ("chip");
    sidTrickKnobs.attach (parameters, 3, [] (int v) { return ImplantParams::voiceId (v, ""); }, true);

    for (int m = 0; m < Patchbay::moduleCount; ++m)
        for (int p = 0; p < patch.module (m).numParams(); ++p)
            patchParams.push_back ({ raw (ImplantParams::patchId (patch.module (m), p)), { m, p } });

    patch.setChip (&chip);
}

const RetroChip& ImplantProcessor::getChips() const
{
    switch (family)
    {
        case Family::ay:    return ayPlayer.bank();
        case Family::paula: return paulaPlayer.bank();
        case Family::pokey: return pokeyPlayer.bank();
        case Family::sid:   break;
    }

    return chip;
}

ImplantProcessor::Family ImplantProcessor::familyFromParam() const
{
    return (Family) juce::jlimit (0, 3, (int) std::lround (chipFamily->load()));
}

bool ImplantProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void ImplantProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maximumBlock = std::max (samplesPerBlock, 32);
    chip.prepare (sampleRate, maximumBlock);
    ayPlayer.prepare (sampleRate, maximumBlock);
    paulaPlayer.prepare (sampleRate, maximumBlock);
    pokeyPlayer.prepare (sampleRate, maximumBlock);
    takeSamples();
    family = familyFromParam();
    patch.setChip (&activeChips());
    nextFrame = 0;
    patch.prepare (sampleRate, maximumBlock);
    safeOutput.prepare (sampleRate);
    safeOutput.reset();
    keyLeft.assign ((size_t) maximumBlock, 0.0f);
    keyRight.assign ((size_t) maximumBlock, 0.0f);

    for (auto& d : keyDelay)
        d.reset();

    for (auto& w : written)
        w.fill (-1);

    sidTricks.reset();
    numHeld = 0;
    gateOpen = retrigger = false;
    takeModeChanges();
    releaseAll();
    rate = sampleRate;
    now = 0;
    restartedUpTo = -1;
    queueStart = queueCount = 0;

    for (auto& r : restartUntil)
        r.fill (0);

    lookahead = *hardRestart > 0.5f && family == Family::sid ? juce::roundToInt (0.040 * rate) : 0;
    setLatencySamples (chip.latencySamples() + lookahead);
}

void ImplantProcessor::writeRegister (int chipIndex, int address, int value)
{
    auto& w = written[(size_t) chipIndex][(size_t) address];

    if (w == value)
        return;

    w = value;
    chip.chip (chipIndex).writeRegister ((uint8_t) address, (uint8_t) value);
}

int ImplantProcessor::slotCount() const
{
    return playMode == PlayMode::layer ? chipCount : (playMode == PlayMode::voice ? chipCount * voicesPerChip() : 0);
}

// In VOICE si usano solo le voci accese che seguono la tastiera; in LAYER tutti i chip
bool ImplantProcessor::slotUsable (int slot) const
{
    if (playMode != PlayMode::voice)
        return true;

    if (family == Family::ay)
        return ayPlayer.usable (slot % 3);

    if (family == Family::paula)
        return paulaPlayer.usable (slot % PaulaBank::voices);

    if (family == Family::pokey)
        return pokeyPlayer.usable (slot % pokeyVoices);

    const auto& p = voiceParams[slot % 3];
    return *p.on > 0.5f && *p.keys > 0.5f;
}

void ImplantProcessor::releaseAll()
{
    for (auto& slot : slots)
    {
        slot.gate = false;
        slot.retrigger = false;
    }
}

int ImplantProcessor::allocate (Slots& places, uint32_t& counter, int note) const
{
    const auto count = slotCount();
    int chosen = -1;

    // La stessa nota ancora suonata: riparte lì
    for (int i = 0; i < count && chosen < 0; ++i)
        if (places[(size_t) i].gate && places[(size_t) i].note == note && slotUsable (i))
            chosen = i;

    // Il posto libero da più tempo; se non ce n'è, il più vecchio fra gli occupati
    for (const auto wantFree : { true, false })
        for (int i = 0; i < count && chosen < 0; ++i)
        {
            if (! slotUsable (i) || places[(size_t) i].gate == wantFree)
                continue;

            auto best = i;

            for (int j = i + 1; j < count; ++j)
                if (slotUsable (j) && places[(size_t) j].gate != wantFree && places[(size_t) j].age < places[(size_t) best].age)
                    best = j;

            chosen = best;
        }

    if (chosen < 0)
        return -1;

    auto& slot = places[(size_t) chosen];
    slot.retrigger = slot.gate;
    slot.gate = true;
    slot.note = note;
    slot.age = ++counter;
    return chosen;
}

void ImplantProcessor::release (Slots& places, uint32_t& counter, int note) const
{
    for (int i = 0; i < slotCount(); ++i)
    {
        auto& slot = places[(size_t) i];

        if (slot.gate && slot.note == note)
        {
            slot.gate = false;
            slot.age = ++counter;
        }
    }
}

// Una nota è appena arrivata e suonerà fra 40 ms: si vede quale voce la prenderà (rifacendo, su una copia, quello che
// faranno le note già in attesa) e su quella voce si fa l'hard restart da subito
void ImplantProcessor::startHardRestart (int note)
{
    const auto until = now + lookahead;
    auto restart = [this, until] (int c, int v) { restartUntil[(size_t) c][(size_t) v] = std::max (restartUntil[(size_t) c][(size_t) v], until); };

    if (playMode == PlayMode::mono)
    {
        for (int v = 0; v < 3; ++v)
            restart (0, v);

        return;
    }

    auto places = slots;
    auto counter = ageCounter;

    for (int i = 0; i < queueCount; ++i)
    {
        const auto& m = queue[(size_t) ((queueStart + i) % queueSize)].message;

        if (m.isNoteOn())                                 allocate (places, counter, m.getNoteNumber());
        else if (m.isNoteOff())                           release (places, counter, m.getNoteNumber());
        else if (m.isAllNotesOff() || m.isAllSoundOff())  for (auto& p : places) p.gate = false;
    }

    const auto slot = allocate (places, counter, note);

    if (slot < 0)
        return;

    if (playMode == PlayMode::layer)
        for (int v = 0; v < 3; ++v)
            restart (slot, v);
    else
        restart (slot / 3, slot % 3);
}

// Dove sta ogni nota, per ogni chip e voce, secondo il modo (i chip non usati: gate chiuso)
template <size_t voices>
NotePlans<voices> ImplantProcessor::makePlans() const
{
    NotePlans<voices> plans {};

    for (int c = 0; c < (int) plans.size(); ++c)
        for (int v = 0; v < (int) voices; ++v)
        {
            auto& plan = plans[(size_t) c][(size_t) v];
            plan.note = currentNote;

            if (playMode == PlayMode::mono)
            {
                plan.gate = c == 0 && gateOpen;
                plan.retrigger = c == 0 && retrigger;
            }
            else if (c < chipCount)
            {
                // VOICE: i posti stanno a gruppi di voicesPerChip() (POKEY può averne meno di 4)
                if (playMode == PlayMode::voice && v >= voicesPerChip())
                    continue;

                const auto& slot = slots[(size_t) (playMode == PlayMode::layer ? c : c * voicesPerChip() + v)];
                plan.note = slot.note;
                plan.gate = slot.gate;
                plan.retrigger = slot.retrigger;
            }
        }

    return plans;
}

// Le manopole e la tastiera diventano registri dei chip (solo quelli che cambiano)
// Cambiati il modo o i chip: tutte le note si chiudono e si ricomincia. Si guarda all'inizio di ogni blocco, prima delle
// note del blocco (così la prima nota dopo il cambio suona)
void ImplantProcessor::takeModeChanges()
{
    const auto newMode = (PlayMode) juce::jlimit (0, 2, (int) *playModeParam);
    const auto newCount = juce::jlimit (1, SidBank::maxChips, (int) *chipsParam);
    const auto newPokeyVoices = pokeyPlayer.voiceCount();

    if (newMode != playMode || newCount != chipCount || newPokeyVoices != pokeyVoices)
    {
        playMode = newMode;
        chipCount = newCount;
        pokeyVoices = newPokeyVoices;
        releaseAll();
    }
}

void ImplantProcessor::updateChip()
{
    const auto active = playMode == PlayMode::mono ? 1 : chipCount;

    // L'AY e Paula: le note al loro player (che scrive i registri dei chip)
    if (family != Family::sid)
    {
        if (family == Family::ay)
        {
            ayPlayer.bank().setMixGain (playMode == PlayMode::mono ? 1.0f : 0.5f);
            ayPlayer.update (makePlans<3>(), active, bend);
        }
        else if (family == Family::paula)
        {
            paulaPlayer.bank().setMixGain (playMode == PlayMode::mono ? 1.0f : 0.5f);
            paulaPlayer.update (makePlans<PaulaBank::voices>(), active, bend);
        }
        else
        {
            pokeyPlayer.bank().setMixGain (playMode == PlayMode::mono ? 1.0f : 0.5f);
            pokeyPlayer.update (makePlans<PokeyBank::voices>(), active, bend);
        }

        retrigger = false;

        for (auto& slot : slots)
            slot.retrigger = false;

        return;
    }

    chip.setChipCount (active);
    chip.setMixGain (playMode == PlayMode::mono ? 1.0f : 0.5f); // più chip insieme: un po' di margine

    const auto newModel = *model > 0.5f ? SidModel::mos6581 : SidModel::mos8580;

    if (chip.getModel() != newModel)
        chip.setModel (newModel);

    const auto newClock = *clock > 0.5f ? SidClock::ntsc : SidClock::pal;

    if (std::abs (chip.getClock() - newClock) > 1.0)
        chip.setClock (newClock);

    chip.setAuthenticAdsr (*authenticAdsr > 0.5f);

    int routing = (int) *resonance << 4;

    for (int v = 0; v < 3; ++v)
        if (*voiceParams[v].filter > 0.5f)
            routing |= 1 << v;

    const auto fps = sidFramesPerSecond();
    const auto trickVoices = sidTrickKnobs.voiceSettings (fps);
    const auto trickChip = sidTrickKnobs.chipSettings (fps);
    const auto modeVolume = (int) *volume | (*lowpass > 0.5f ? 0x10 : 0) | (*bandpass > 0.5f ? 0x20 : 0)
                          | (*highpass > 0.5f ? 0x40 : 0) | (*voice3Off > 0.5f ? 0x80 : 0);

    for (int c = 0; c < SidBank::maxChips; ++c)
    {
        for (int v = 0; v < 3; ++v)
        {
            const auto& p = voiceParams[v];
            const auto base = v * 7;

            // La nota e il gate di questa voce, secondo il modo (i chip spenti: gate chiuso)
            int slotNote = currentNote;
            bool slotGate = false, slotRetrigger = false;

            if (playMode == PlayMode::mono)
            {
                slotGate = c == 0 && gateOpen;
                slotRetrigger = c == 0 && retrigger;
            }
            else if (c < chipCount)
            {
                auto& slot = slots[(size_t) (playMode == PlayMode::layer ? c : c * 3 + v)];
                slotNote = slot.note;
                slotGate = slot.gate;
                slotRetrigger = slot.retrigger;
            }

            // La nota: quella della tastiera (o, se la voce non la segue, il Do più basso del MIDI) più trasposizione e fine;
            // i trucchi da player la muovono (arpeggio, slide, vibrato, glide), il pitch bend sta sopra
            const auto keyed = *p.keys > 0.5f;
            sidTricks.update (c, v, *p.on > 0.5f && slotGate, slotRetrigger, (keyed ? (float) slotNote : 0.0f) + *p.transpose + *p.fine / 100.0f,
                              trickVoices[(size_t) v], trickChip);
            const auto note = sidTricks.pitch (c, v) + (keyed ? bend : 0.0f);
            const auto freq = SidClock::registerFor (440.0 * std::pow (2.0, (note - 69.0) / 12.0), chip.getClock());
            writeRegister (c, base + 0, freq & 0xff);
            writeRegister (c, base + 1, freq >> 8);

            const auto width = juce::jlimit (0, 4095, juce::roundToInt (*p.pulseWidth + sidTricks.pwmOffset (c, v)));
            writeRegister (c, base + 2, width & 0xff);
            writeRegister (c, base + 3, (width >> 8) & 0x0f);

            // Hard restart: gate chiuso e ADSR a zero finché non arriva la nota (il contatore fa il suo giro e torna piccolo)
            const auto restarting = now < restartUntil[(size_t) c][(size_t) v];
            writeRegister (c, base + 5, restarting ? 0 : ((int) *p.attack << 4) | (int) *p.decay);
            writeRegister (c, base + 6, restarting ? 0 : ((int) *p.sustain << 4) | (int) *p.release);

            int control = 0;
            if (*p.triangle > 0.5f) control |= SidOscillator::triangle;
            if (*p.sawtooth > 0.5f) control |= SidOscillator::sawtooth;
            if (*p.pulse > 0.5f)    control |= SidOscillator::pulse;
            if (*p.noise > 0.5f)    control |= SidOscillator::noise;
            if (*p.sync > 0.5f)     control |= SidOscillator::sync;
            if (*p.ring > 0.5f)     control |= SidOscillator::ring;

            // Il colpo di rumore all'inizio della nota (la batteria del C64): solo rumore, poi le forme della voce
            if (sidTricks.noise (c, v))
                control = SidOscillator::noise;

            const auto gate = *p.on > 0.5f && slotGate && ! restarting;

            // Una nota nuova su una voce ancora suonata: il gate si chiude e si riapre, l'inviluppo riparte
            if (slotRetrigger && gate)
                writeRegister (c, base + 4, control);

            writeRegister (c, base + 4, control | (gate ? SidOscillator::gate : 0));
        }

        const auto fc = juce::jlimit (0, 2047, juce::roundToInt (*cutoff + sidTricks.cutoffOffset (c)));
        writeRegister (c, 0x15, fc & 0x07);
        writeRegister (c, 0x16, fc >> 3);
        writeRegister (c, 0x17, routing);
        writeRegister (c, 0x18, modeVolume);
    }

    retrigger = false;

    for (auto& slot : slots)
        slot.retrigger = false;
}

void ImplantProcessor::handleMidi (const juce::MidiMessage& message)
{
    if (message.isNoteOn())
    {
        const auto note = message.getNoteNumber();

        // Già tenuta (doppio note on): si toglie e si rimette in cima
        for (int i = 0; i < numHeld; ++i)
            if (heldNotes[(size_t) i] == note)
            {
                std::move (heldNotes.begin() + i + 1, heldNotes.begin() + numHeld, heldNotes.begin() + i);
                --numHeld;
                break;
            }

        if (numHeld == (int) heldNotes.size())
        {
            std::move (heldNotes.begin() + 1, heldNotes.end(), heldNotes.begin());
            --numHeld;
        }

        heldNotes[(size_t) numHeld++] = note;
        currentNote = note;
        velocity = message.getFloatVelocity();
        retrigger = gateOpen;
        gateOpen = true;
        allocate (slots, ageCounter, note);
    }
    else if (message.isNoteOff())
    {
        const auto note = message.getNoteNumber();

        for (int i = 0; i < numHeld; ++i)
            if (heldNotes[(size_t) i] == note)
            {
                std::move (heldNotes.begin() + i + 1, heldNotes.begin() + numHeld, heldNotes.begin() + i);
                --numHeld;
                break;
            }

        // Si torna all'ultima nota ancora tenuta, senza ripartire; senza tasti il gate si chiude
        if (numHeld > 0)
            currentNote = heldNotes[(size_t) numHeld - 1];
        else
            gateOpen = false;

        release (slots, ageCounter, note);
    }
    else if (message.isPitchWheel())
    {
        bend = (float) (message.getPitchWheelValue() - 8192) / 8192.0f * *bendRange;
    }
    else if (message.isAllNotesOff() || message.isAllSoundOff())
    {
        numHeld = 0;
        gateOpen = false;
        releaseAll();
    }
}

// Il chip per un pezzo del blocco, e la tastiera della patchbay (ritardata quanto il chip)
void ImplantProcessor::renderChip (int start, int count)
{
    if (count <= 0)
        return;

    updateChip();
    activeChips().process (start, count);

    const auto gate = gateOpen ? 1.0f : 0.0f;
    const auto pitch = ((float) currentNote + bend - 60.0f) / 12.0f;
    const auto vel = gateOpen ? velocity : 0.0f;

    for (int s = start; s < start + count; ++s)
    {
        patch.keysGate()[s] = keyDelay[0].process (gate);
        patch.keysPitch()[s] = keyDelay[1].process (pitch);
        patch.keysVelocity()[s] = keyDelay[2].process (vel);
    }
}

void ImplantProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto total = buffer.getNumSamples();

    for (const auto& [value, mp] : patchParams)
        patch.module (mp.first).setParam (mp.second, value->load());

    safeOutput.setEnabled (*safe > 0.5f);

    takeSamples();
    takeModeChanges();

    // Cambiato il chip nel cassettino (SID, AY, Paula o POKEY): le note si chiudono, la patchbay ascolta l'altro
    if (const auto wanted = familyFromParam(); wanted != family)
    {
        family = wanted;
        releaseAll();
        gateOpen = false;
        numHeld = 0;
        patch.setChip (&activeChips());
        nextFrame = now;
    }

    // Hard restart acceso o spento (solo per il SID): cambia l'anticipo e il ritardo detto alla DAW (le note già in coda
    // restano al loro posto)
    if (const auto wanted = *hardRestart > 0.5f && family == Family::sid ? juce::roundToInt (0.040 * rate) : 0; wanted != lookahead)
    {
        lookahead = wanted;
        restartedUpTo = now - 1;
        setLatencySamples (chip.latencySamples() + lookahead);
    }

    auto events = midi.cbegin();

    // A pezzi grandi al massimo come il blocco preparato; dentro, il chip si ferma su ogni evento MIDI
    for (int offset = 0; offset < total; offset += maximumBlock)
    {
        const auto length = std::min (maximumBlock, total - offset);
        const auto chunkStart = now;

        // Le note di questo pezzo vanno in coda: suoneranno fra 'lookahead' campioni (subito, senza Hard restart)
        for (; events != midi.cend(); ++events)
        {
            const auto metadata = *events;
            const auto position = metadata.samplePosition - offset;

            if (position >= length)
                break;

            if (queueCount < queueSize)
            {
                queue[(size_t) ((queueStart + queueCount) % queueSize)] = { chunkStart + std::max (0, position) + lookahead, metadata.getMessage() };
                ++queueCount;
            }
        }

        // Il chip va avanti fino al prossimo momento in cui succede qualcosa: una nota che suona, o (Hard restart) una
        // nota che arriva e fa partire l'hard restart sulla sua voce. La coda è in ordine di tempo
        int cursor = 0;

        for (;;)
        {
            auto next = chunkStart + length;

            if (queueCount > 0)
                next = std::min (next, queue[(size_t) queueStart].time);

            // I fotogrammi del player (50 o 60 al secondo): inviluppi software e trucchi
            nextFrame = std::max (nextFrame, now);
            next = std::min (next, nextFrame);

            if (lookahead > 0)
                for (int i = 0; i < queueCount; ++i)
                {
                    const auto& p = queue[(size_t) ((queueStart + i) % queueSize)];
                    const auto arrival = p.time - lookahead;

                    if (arrival > restartedUpTo && p.message.isNoteOn())
                    {
                        next = std::min (next, arrival);
                        break;
                    }
                }

            if (next >= chunkStart + length)
                break;

            renderChip (cursor, (int) (next - now));
            cursor = (int) (next - chunkStart);
            now = next;

            if (now >= nextFrame)
            {
                if (family == Family::ay)
                {
                    ayPlayer.frame();
                    nextFrame = now + ayPlayer.frameLength();
                }
                else if (family == Family::paula)
                {
                    paulaPlayer.frame();
                    nextFrame = now + paulaPlayer.frameLength();
                }
                else if (family == Family::pokey)
                {
                    pokeyPlayer.frame();
                    nextFrame = now + pokeyPlayer.frameLength();
                }
                else
                {
                    const auto fps = sidFramesPerSecond();
                    sidTricks.frame (sidTrickKnobs.voiceSettings (fps), sidTrickKnobs.chipSettings (fps));
                    nextFrame = now + juce::roundToInt (rate / fps);
                }
            }

            // Prima le note che suonano adesso, poi gli hard restart delle note che arrivano adesso
            while (queueCount > 0 && queue[(size_t) queueStart].time <= now)
            {
                handleMidi (queue[(size_t) queueStart].message);
                queueStart = (queueStart + 1) % queueSize;
                --queueCount;
            }

            if (lookahead > 0)
            {
                for (int i = 0; i < queueCount; ++i)
                {
                    const auto& p = queue[(size_t) ((queueStart + i) % queueSize)];
                    const auto arrival = p.time - lookahead;

                    if (arrival > restartedUpTo && arrival <= now && p.message.isNoteOn())
                    {
                        // La previsione guarda solo le note in attesa prima di questa
                        const auto all = queueCount;
                        queueCount = i;
                        startHardRestart (p.message.getNoteNumber());
                        queueCount = all;
                    }
                }

                restartedUpTo = now;
            }
        }

        renderChip (cursor, length - cursor);
        now = chunkStart + length;
        patch.process (length, keyLeft.data(), keyRight.data());

        // Per la finestra: i livelli delle voci, lo scope, i LED
        for (int v = 0; v < (int) voicePeak.size(); ++v)
        {
            float peak = 0.0f;

            if (v < activeChips().numVoices())
            {
                const auto* voice = activeChips().voiceOutput (v);

                for (int s = 0; s < length; ++s)
                    peak = std::max (peak, std::abs (voice[s]));
            }

            voicePeak[(size_t) v].store (std::max (peak, offset > 0 ? voicePeak[(size_t) v].load (std::memory_order_relaxed) : 0.0f),
                                         std::memory_order_relaxed);
        }

        auto write = scopeWrite.load (std::memory_order_relaxed);
        const auto* mix = activeChips().mixOutput();

        for (int s = 0; s < length; ++s)
        {
            scope[(size_t) write].store (mix[s], std::memory_order_relaxed);
            write = (write + 1) % scopeSize;
        }

        scopeWrite.store (write, std::memory_order_release);
        gateLight.store (gateOpen, std::memory_order_relaxed);
        lfoLight.store (patch.lastOutput (Patchbay::lfo, 0), std::memory_order_relaxed);

        if (buffer.getNumChannels() >= 2)
        {
            buffer.copyFrom (0, offset, keyLeft.data(), length);
            buffer.copyFrom (1, offset, keyRight.data(), length);

            for (int c = 2; c < buffer.getNumChannels(); ++c)
                buffer.clear (c, offset, length);

            float* channels[] { buffer.getWritePointer (0, offset), buffer.getWritePointer (1, offset) };
            safeOutput.process (channels, 2, length);
            safeLight.store (safeOutput.currentGain() < 0.999f, std::memory_order_relaxed);
        }
        else if (buffer.getNumChannels() == 1)
        {
            buffer.copyFrom (0, offset, keyLeft.data(), length);
            float* channels[] { buffer.getWritePointer (0, offset) };
            safeOutput.process (channels, 1, length);
        }
    }
}

// I campioni di Paula: la finestra li mette qui sotto il lucchetto, il thread audio li copia nella chip RAM quando il
// lucchetto è libero (se no al blocco dopo: non aspetta mai)
bool ImplantProcessor::loadPaulaSample (int slot, const juce::File& file, bool dither)
{
    PaulaSamples::Sample sample;

    if (! PaulaSamples::load (file, dither, sample))
        return false;

    setPaulaSample (slot, std::move (sample));
    return true;
}

void ImplantProcessor::setPaulaSample (int slot, PaulaSamples::Sample sample)
{
    if (slot < 0 || slot >= PaulaSamples::userSlots)
        return;

    const juce::SpinLock::ScopedLockType lock (sampleLock);
    std::swap (paulaSamples[(size_t) slot], sample);
    sampleDirty[(size_t) slot] = true;
    ++sampleVersions[(size_t) slot];
}

PaulaSamples::Sample ImplantProcessor::paulaSample (int slot) const
{
    const juce::SpinLock::ScopedLockType lock (sampleLock);
    return paulaSamples[(size_t) slot];
}

juce::String ImplantProcessor::paulaSampleName (int slot) const
{
    const juce::SpinLock::ScopedLockType lock (sampleLock);
    return paulaSamples[(size_t) slot].name;
}

void ImplantProcessor::takeSamples()
{
    const juce::SpinLock::ScopedTryLockType lock (sampleLock);

    if (! lock.isLocked())
        return;

    for (int slot = 0; slot < PaulaSamples::userSlots; ++slot)
        if (sampleDirty[(size_t) slot])
        {
            const auto& sample = paulaSamples[(size_t) slot];
            paulaPlayer.setSample (slot, sample.data.data(), (uint32_t) sample.data.size(), sample.loopStart, sample.loopBytes);
            sampleDirty[(size_t) slot] = false;
        }
}

juce::AudioProcessorEditor* ImplantProcessor::createEditor()
{
    return new ImplantEditor (*this);
}

void ImplantProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    state.setProperty ("version", 1, nullptr);
    juce::ValueTree cables ("Cables");

    for (const auto& c : patch.cables())
    {
        juce::ValueTree cable ("Cable");
        cable.setProperty ("fromModule", c.from.module, nullptr);
        cable.setProperty ("fromPort", c.from.port, nullptr);
        cable.setProperty ("toModule", c.to.module, nullptr);
        cable.setProperty ("toPort", c.to.port, nullptr);
        cables.appendChild (cable, nullptr);
    }

    state.removeChild (state.getChildWithName ("Cables"), nullptr);
    state.appendChild (cables, nullptr);

    // I campioni di Paula, a 8 bit come stanno nella chip RAM
    std::vector<std::pair<int, PaulaSamples::Sample>> samples;

    for (int slot = 0; slot < PaulaSamples::userSlots; ++slot)
        samples.push_back ({ slot, paulaSample (slot) });

    state.removeChild (state.getChildWithName ("PaulaSamples"), nullptr);
    state.appendChild (ImplantPresets::samplesToTree (samples), nullptr);

    // Il preset caricato (senza i campioni: quelli sono già qui sopra), per il nome e per vedere cosa è cambiato
    auto preset = loaded;
    preset.samples.clear();
    auto presetTree = ImplantPresets::toTree (preset);
    presetTree.setProperty ("source", (int) loaded.source, nullptr);
    presetTree.setProperty ("sampleNames", loadedSamples, nullptr);
    state.removeChild (state.getChildWithName ("ImplantPreset"), nullptr);
    state.appendChild (presetTree, nullptr);

    if (editorSize.x > 0)
    {
        state.setProperty ("width", editorSize.x, nullptr);
        state.setProperty ("height", editorSize.y, nullptr);
    }

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void ImplantProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    editorSize = { (int) state.getProperty ("width", 0), (int) state.getProperty ("height", 0) };
    const auto cables = state.getChildWithName ("Cables");
    patch.clearCables();

    for (const auto& c : cables)
        patch.connect ({ (int) c.getProperty ("fromModule"), (int) c.getProperty ("fromPort") },
                       { (int) c.getProperty ("toModule"), (int) c.getProperty ("toPort") });

    state.removeChild (cables, nullptr);

    // I campioni di Paula: quelli salvati, gli altri canali vuoti
    const auto samplesTree = state.getChildWithName ("PaulaSamples");
    auto samples = ImplantPresets::samplesFromTree (samplesTree);

    for (int slot = 0; slot < PaulaSamples::userSlots; ++slot)
    {
        PaulaSamples::Sample sample;

        for (auto& [s, saved] : samples)
            if (s == slot)
                sample = std::move (saved);

        setPaulaSample (slot, std::move (sample));
    }

    state.removeChild (samplesTree, nullptr);

    // Il preset caricato (le sessioni di prima dei preset: Init)
    const auto presetTree = state.getChildWithName ("ImplantPreset");

    if (auto preset = ImplantPresets::fromTree (presetTree))
    {
        loaded = std::move (*preset);
        loaded.source = (ImplantPresets::Source) juce::jlimit (0, 3, (int) presetTree.getProperty ("source", 1));
        loadedSamples = presetTree.getProperty ("sampleNames").toString();
    }
    else
    {
        loaded = ImplantPresets::init (ImplantPresets::chipName ((int) std::lround ((float) state.getChildWithProperty ("id", "chip").getProperty ("value", 0.0f))));
        loadedSamples = {};
    }

    state.removeChild (presetTree, nullptr);
    parameters.replaceState (state);
    ++presetVersions;
}

// ---------------- I preset ----------------

juce::String ImplantProcessor::samplesSignature (const ImplantPresets::Preset& preset)
{
    juce::StringArray names;

    for (const auto& [slot, sample] : preset.samples)
        names.add (juce::String (slot) + ":" + sample.name + ":" + juce::String ((int) sample.data.size()));

    return names.joinIntoString ("|");
}

juce::String ImplantProcessor::currentSamplesSignature() const
{
    juce::StringArray names;

    for (int slot = 0; slot < PaulaSamples::userSlots; ++slot)
    {
        const auto sample = paulaSample (slot);

        if (! sample.data.empty())
            names.add (juce::String (slot) + ":" + sample.name + ":" + juce::String ((int) sample.data.size()));
    }

    return names.joinIntoString ("|");
}

void ImplantProcessor::applyPreset (const ImplantPresets::Preset& preset)
{
    jassert (juce::MessageManager::existsAndIsCurrentThread());

    // Prima il chip (così il resto arriva al chip giusto), poi tutte le altre manopole
    for (auto* p : getParameters())
        if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            const auto id = param->getParameterID();

            if (ImplantPresets::isPlayerSetting (id))
                continue;

            const auto found = preset.values.find (id);
            const auto target = found != preset.values.end() ? param->convertTo0to1 (found->second) : param->getDefaultValue();

            if (std::abs (param->getValue() - target) > 1.0e-6f)
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (target);
                param->endChangeGesture();
            }
        }

    patch.clearCables();

    for (const auto& c : preset.cables)
        patch.connect ({ c.fromModule, c.fromPort }, { c.toModule, c.toPort });

    // I campioni di Paula: quelli del preset, gli altri canali vuoti
    for (int slot = 0; slot < PaulaSamples::userSlots; ++slot)
    {
        PaulaSamples::Sample sample;

        for (const auto& [s, saved] : preset.samples)
            if (s == slot)
                sample = saved;

        if (! sample.data.empty() || ! paulaSample (slot).data.empty())
            setPaulaSample (slot, std::move (sample));
    }

    loaded = preset;
    loaded.samples.clear(); // per vedere se è cambiato bastano i nomi
    loadedSamples = samplesSignature (preset);
    ++presetVersions;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

ImplantPresets::Preset ImplantProcessor::capturePreset (const juce::String& name, const juce::String& category) const
{
    ImplantPresets::Preset preset;
    preset.name = name;
    preset.category = category;
    preset.source = ImplantPresets::Source::mine;
    preset.chip = ImplantPresets::chipName ((int) std::lround (chipFamily->load()));

    for (auto* p : getParameters())
        if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (! ImplantPresets::isPlayerSetting (param->getParameterID()) && std::abs (param->getValue() - param->getDefaultValue()) > 1.0e-6f)
                preset.values[param->getParameterID()] = param->convertFrom0to1 (param->getValue());

    for (const auto& c : patch.cables())
        if (! c.normal)
            preset.cables.push_back ({ c.from.module, c.from.port, c.to.module, c.to.port });

    if (preset.chip == "Paula")
        for (int slot = 0; slot < PaulaSamples::userSlots; ++slot)
            if (auto sample = paulaSample (slot); ! sample.data.empty())
                preset.samples.push_back ({ slot, std::move (sample) });

    return preset;
}

bool ImplantProcessor::presetEdited() const
{
    for (auto* p : getParameters())
        if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            const auto id = param->getParameterID();

            if (ImplantPresets::isPlayerSetting (id))
                continue;

            const auto found = loaded.values.find (id);
            const auto expected = found != loaded.values.end() ? param->convertTo0to1 (found->second) : param->getDefaultValue();

            if (std::abs (param->getValue() - expected) > 1.0e-4f)
                return true;
        }

    std::vector<ImplantPresets::Cable> inPatch;

    for (const auto& c : patch.cables())
        if (! c.normal)
            inPatch.push_back ({ c.from.module, c.from.port, c.to.module, c.to.port });

    if (inPatch.size() != loaded.cables.size())
        return true;

    for (const auto& c : inPatch)
        if (std::find (loaded.cables.begin(), loaded.cables.end(), c) == loaded.cables.end())
            return true;

    return currentSamplesSignature() != loadedSamples;
}

int ImplantProcessor::getNumPrograms()
{
    return 1 + (int) ImplantPresets::factory().size();
}

int ImplantProcessor::getCurrentProgram()
{
    if (loaded.source != ImplantPresets::Source::factory)
        return 0;

    const auto& list = ImplantPresets::factory();

    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].name == loaded.name && list[i].chip == loaded.chip)
            return (int) i + 1;

    return 0;
}

const juce::String ImplantProcessor::getProgramName (int index)
{
    const auto& list = ImplantPresets::factory();

    if (index <= 0 || index > (int) list.size())
        return "Init";

    const auto& preset = list[(size_t) index - 1];
    return preset.chip + " " + preset.category + ": " + preset.name;
}

void ImplantProcessor::setCurrentProgram (int index)
{
    // La DAW richiede quello che c'è già (succede quando riapre un progetto): non si tocca niente
    if (index < 0 || index >= getNumPrograms() || index == getCurrentProgram())
        return;

    pendingProgram = index;

    if (juce::MessageManager::existsAndIsCurrentThread())
        handleAsyncUpdate();
    else
        triggerAsyncUpdate();
}

void ImplantProcessor::handleAsyncUpdate()
{
    const auto index = pendingProgram.exchange (-1);

    if (index < 0)
        return;

    applyPreset (index == 0 ? ImplantPresets::init (loaded.chip) : ImplantPresets::factory()[(size_t) index - 1]);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ImplantProcessor();
}
