# IMPLANT — Player tricks (v0.1, 2026-12-26)

## Why
The music programs of the C64 and the Spectrum, and the Amiga trackers, never left the chip alone: on every frame (50
times a second in Europe, 60 in America) they rewrote the registers. That is where the "chip" sounds everyone knows
come from: the fake chords of arpeggios, vibrato, the breathing pulse, the falling C64 kick drums, the noise hit of
the snare. IMPLANT now does the same. **The chip does not change**: only the writes change, in steps, one step per
frame, as on the real machines (fidelity first).

Franco said "go ahead" while he was away (2026-12-26): the choices below are mine, to be reviewed with him.

## What is there
For the whole chip (a single knob, valid for every chip):
- **Arpeggio**: CHORD (Off, Octave, Fifth, Power, Major, Minor, Major 7, Minor 7, Dominant 7, Sus 4, Diminished) and
  SPEED (1 to 8 frames per note; 1 = 50 notes a second, the classic "fake" chord).
- **Vibrato**: RATE (0.5-12 Hz) and DELAY (0-1.5 s: it starts later, as in the players).
- **Glide**: 0-2 s, the pitch slides from one note to the next (also between legato notes in MONO).
- **Filter sweep** (SID only): SWEEP (-2047…+2047 cutoff values) and TIME: on every note the chip's cutoff starts
  shifted and comes back to its place. One per chip, because there is one filter per chip (in LAYER each note has its
  own).

For each voice (a row of the PLAYER page):
- **VIBRATO** (0-100 cents), **SLIDE** (-48…+48 semitones: the note starts that far away and slides to its pitch) and
  its **TIME**, **ARP** (the voice follows the arpeggio; on by default, it only matters if a chord is chosen).
- **NOISE** (SID, AY and POKEY, 0-6 frames): the first frames of the note are only noise. The C64 drum: a noise hit and
  then the triangle (or the pulse) falling with the slide.
- **PWM** and **RATE** (SID only): the pulse width widens and narrows (a triangle that restarts with the note).

## Where things are
- `src/plugin/PlayerTricks.h/.cpp`: the engine, plain C++. `update` on every update (gate, pitch without pitch bend),
  `frame` on every frame; then `pitch`, `noise`, `pwmOffset`, `cutoffOffset` are read. Pitch bend sits on top (it does
  not trigger the glide).
- `src/plugin/TrickParams.h`: the knobs read by the audio thread, in frames.
- The knobs: `v1_vibrato`, `v1_slide`, `v1_slide_time`, `v1_noise_hit`, `v1_arp`, `v1_pwm`, `v1_pwm_rate` (SID);
  `ay1_…` and `pk1_…` without PWM; `pa1_…` without PWM or NOISE; `arp_chord`, `arp_speed`, `vibrato_rate`,
  `vibrato_delay`, `glide`, `filter_sweep`, `filter_sweep_time`.
- SID: the SID now also has the player's frames (50 PAL, 60 NTSC, following the clock); the processor uses them in
  `updateChip` (frequency, pulse width, waveform for the noise, cutoff per chip).
- AY: `AyPlayer` (the buzz also follows the tricks' pitch: an arpeggio on the buzz bass works). The noise hit switches
  the tone off and the noise on in the mixer.
- Paula: `PaulaPlayer` (the period follows the tricks' pitch; samples stay within the DMA limit).
- POKEY: `PokeyPlayer` (the noise hit switches to the Noise distortion for the first frames).
- The window: two big buttons in the right section, **PATCHBAY | PLAYER TRICKS** (`ui/PlayerPanel.h/.cpp`). The page
  shows the knobs of the chip in the drawer. Right-click: "Reset the player tricks" and everything else; in the usual
  menu "Show the player tricks / Show the patchbay".

## The presets
They use the tricks where they help: vibrato on leads, glide on some leads and basses, PWM on Pulse Bass, strings and
choirs, filter sweep on Pulse Bass, Funk Pluck and Saw Pluck, slide on the toms. New ones (replacing weaker ones):
SID **C64 Kick**, **C64 Snare**, **Chord Arp**, **Laser**; AY **Kick** and **Noise Snare** remade, **Spectrum Arp**,
**Laser Zap**; Paula **Tracker Arp**. Generate uses the tricks per category.

## Two bugs found along the way (they were already there)
- **Legato notes with sustain at maximum and Authentic ADSR off**: the level wrapped from 255 to 0 and stopped,
  silent. With the real chip (Authentic ADSR on) this really happens (reSID verified it on ENV3) and it is the reason
  for the hard restart, on by default in IMPLANT. Without Authentic, an attack that finds the level at 255 now moves
  on to the decay. Test in `EnvelopeTests`.
- **The first hit after a mode change** (MONO/LAYER/VOICE or number of chips) was lost: the change closed the notes
  after the note of the block had already arrived. Now the change is checked at the start of the block
  (`takeModeChanges`).

## Checks (tests/TricksTests.cpp)
- The engine: major arpeggio 60 64 67 on every frame, speed 2, ARP off; slide +12 in 4 frames; a 2-frame noise hit;
  a 4-frame glide from 60 to 68; vibrato still during the delay and then ±50 cents; triangle PWM; filter sweep only on
  the note's chip.
- Through the plugin, measuring the pitch in the sound: SID arpeggio (C, E, G), SID vibrato after 300 ms, SID glide,
  falling kick, filter sweep opening the filter, AY minor arpeggio, Paula vibrato and arpeggio. WAVs in
  `test-wav/tricks-*.wav` (all together: `tricks-all.wav`).

## Open ideas
- An arpeggio with an order (up, down, up and down), a per-frame "table" of waveforms, vibrato following velocity.
