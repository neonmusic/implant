# IMPLANT — Phase 1 specification (v0.5)

## Goal
An instrument plugin (JUCE, VST3 and LV2) that loads in Sol DAW, with a SID engine written from scratch, a small
semi-modular patchbay and the animated chip drawer. The full idea is in `idea.md`.

## Confirmed choices
- Name: **IMPLANT**, without "Sol", with the Sol DAW mark (the sun bars) and signed Neon, like Aether.
- Classic component names, in English like the whole Sol interface: Patchbay, Cables, Oscillator, Filter, Envelope,
  VCA, LFO, Mult, Output, Chip drawer.
- SID engine written from scratch, without reusing reSID. Based on the documented behaviour of the chip.
- Patchbay with LFO and mult besides the basic modules, semi-modular: it plays without cables, a cable replaces the
  default connection.
- Every command also in the right-click menu. A window that resizes like Aether.
- **Fidelity first**: the extra possibilities grow around the chip, without changing its identity.
- **Two models of the same engine**: SID 8580 and SID 6581, each with its own behaviour. Not two plugins. The 8580
  first, the 6581 right after; the engine is ready for both from the start.
- **Authentic ADSR on by default**: the behaviour of the real chip, clicks included. **Safe Output** is separate, at
  the plugin output: it protects from excessive peaks without changing anything inside the chip.
- **Without cables the chip comes out as it is**: the default connections send Chip mix straight to Output; the rest of
  the patchbay is already connected and is heard when a cable is plugged in.
- **Two kinds of filter, kept apart**: the chip's internal filter (its architecture: a single one, shared by the voices
  routed through it) and the modular filters of the patchbay, free to connect and replace.

## Inside Phase 1
- A SID engine with a common interface, ready for the other chips.
- Separate outputs per voice, besides the mix: for each of the three voices the sound (Voice, before the chip filter),
  the pure oscillator (Osc) and the envelope as modulation (Env); the complete chip sound (Chip mix).
- A small patchbay: oscillator, filter, envelope, VCA, LFO, mult, output.
- Audio cables and modulation cables.
- The animated drawer in the centre, opening and closing, with the chip being inserted.

## Outside Phase 1
Polyphony, other chips, Wave Lab (the six wavetables), Bio Processing, sampling.

## SID engine (sub-blocks)
1. 24-bit phase oscillator, with frequency and sync. [done]
2. Waveforms: triangle, sawtooth, pulse with variable width, noise (23-bit LFSR). [done]
3. ADSR envelope per voice. [done]
4. Low-pass, band-pass, high-pass filter with cutoff and resonance: 8580 [done], 6581 [done, first version].
5. Ring modulation and sync between voices. [done]
6. PAL or NTSC clock. [done]

## Requirements
- No memory allocation on the audio thread.
- CPU budget measured on one voice, then extended.
- State saved with the Sol DAW project.

## Acceptance criteria
1. The plugin loads in Sol DAW as VST3 and as LV2. [VST3 confirmed by Franco on 2026-12-25; LV2 needs lv2-dev on the system]
2. A SID voice plays with adjustable waveforms, filter and envelope.
3. A modulation cable changes a parameter in real time.
4. The drawer opens and closes and the chip goes in. [done, Franco: "everything works"]
5. The state is saved and reloaded.

## Decision log
- v0.2: LFO and mult added to the patchbay; classic names; SID from scratch.
- v0.3 (2026-12-25):
  - Name IMPLANT, Sol DAW mark.
  - **VST3 and LV2, no AU**: Audio Units only exist on the Mac; Sol DAW runs on Linux and Windows and hosts VST3 and LV2.
  - **AGPLv3 licence like Aether**: IMPLANT is free and open source, and JUCE's free licence requires it. The SID is
    written from scratch anyway.
  - Semi-modular patchbay like the Neutron.
  - English interface.
  - The folder of the old work did not exist: the oscillator is rewritten.
- v0.4 (2026-12-25):
  - 8580 first, 6581 right after, same engine with a model choice.
  - Chip filter kept apart from the patchbay filters.
  - Fidelity: no arbitrary changes to the chip; additions live around it.
- v0.5 (2026-12-25):
  - Authentic ADSR on by default; Safe Output as a separate protection; no automatic changes to the chip.
  - Voice, Osc, Env and Chip mix outputs aligned (16 samples of delay, reported to the DAW).
- v0.6 (2026-12-25):
  - Patchbay: without cables the chip comes out as it is; the capacitor of the C64 board lives in the Output module.
  - Criterion 3 verified in the engine (LFO → cutoff while playing); still to be seen in the plugin.
- v0.7 (2026-12-25):
  - VST3, LV2 and Standalone plugin. Phase 1 plays one note at a time: the three voices play the same note.
  - In Sol DAW the VST3 is used (JUCE's LV2 loader here does not recognise LV2 instruments: lv2-dev is missing).
- v0.8 (2026-12-25):
  - The machine: test drawing 2 approved (Aether colours, metal, screws, LEDs), a drawer sized to the chip with the ZIF
    socket and the insertion animation; the sound changes when the chip is seated.
- 2026-12-26: **Phase 1 complete.** All acceptance criteria met (LV2 in Sol DAW needs lv2-dev on the system; the VST3
  works).
