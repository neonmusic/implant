# IMPLANT — Phase 3: the AY-3-8910 chip (v0.1, 2026-12-26)

## Goal
A second chip in the drawer: the AY-3-8910 (ZX Spectrum 128, Amstrad CPC, MSX) and its twin the YM2149 (Atari ST),
written from scratch from the documented behaviour, with the same rules as the SID: fidelity first, the extra
possibilities around the chip.

## The chip (documented behaviour)
- 3 square-wave channels: 12-bit period, frequency = clock / (16 × period).
- 1 shared noise generator: 5-bit period, 17-bit shift register (new bit = bit 0 XOR bit 3).
- Mixer (register 7): for each channel, square and noise are switched off separately (bit set = off); the channel
  output is (square or off) AND (noise or off). With both off the channel gives its fixed volume: the trick behind
  samples written into the volume register.
- 4-bit volume per channel, or (bit 4) the envelope.
- 1 shared hardware envelope: 16-bit period, 16 shapes (CONT, ATT, ALT, HOLD); writing the shape restarts it.
  AY: 16 steps per cycle; YM2149: 32 steps, same cycle.
- Logarithmic volumes: AY 16 levels (about 3 dB each, values measured on the real chip), YM 32 levels (1.5 dB).
- The output is positive only (a voltage from 0 to the volume): the DC stays, as on the real pin.
- Clock: ZX Spectrum 128 1.7734 MHz, Amstrad CPC 1 MHz, MSX 1.7898 MHz, Atari ST 2 MHz.

## Around the chip
- The "player": the chip has no ADSR; like the music programs of the Spectrum, IMPLANT changes the volume on every
  frame (50 Hz) following a software envelope. The "buzz" bass: the hardware envelope at the note's frequency.
- The patchbay, polyphony (MONO / LAYER / VOICE), the skins: the same as for the SID.

## Deliveries
1. The AY engine with tests and WAVs. 2. The player (MIDI → registers, software envelope, polyphony). 3. The window:
the AY voices, the 40-pin AY chip in the drawer, the foam and the screen.

## Status
- 2026-12-26, delivery 1 done: `src/chips/ay/AyChip.h/.cpp` (RetroChip, with `renderInternal` for the banks), tests in
  `tests/AyTests.cpp` (square wave on 4 machines, positive output, volumes, mixer and samples through the volume,
  noise, the 16 envelope shapes of AY and YM, the envelope cycle, cost 3.8% of a core), WAVs in `test-wav/ay-*`.
  The `Internal` structure (sound at the internal rate) now lives in `RetroChip`, shared by SID and AY.
- 2026-12-26, delivery 2 done: the player. `src/chips/ay/AyBank` (1-8 AYs added together, like SidBank),
  `src/plugin/AyPlayer` (notes → registers; software envelope at 50/60 Hz with the volume steps on the frames; buzz:
  the hardware envelope at the note's frequency ± octaves, driven by the most recent buzz note, every buzz note
  restarts it, with the gate closed the buzz is silent). Parameters: "chip" (SID/AY), per voice `ay1_…` (on, tone,
  noise, buzz, transpose, fine, volume, attack, decay, sustain, release, keys), per chip `ay_model`, `ay_clock`,
  `ay_noise`, `ay_shape`, `ay_buzz_octave`, `ay_frame_rate`. The processor assigns notes as for the SID
  (MONO/LAYER/VOICE) and passes the "plans" to the player; Hard restart (and its 40 ms) only with the SID. Tests in
  `tests/AyPlayerTests.cpp`, WAVs in `test-wav/player-*` (from the whole plugin).
- 2026-12-26, delivery 3 done: the window. With the AY chip in the socket: the voices become CHANNEL A/B/C (TONE,
  NOISE, BUZZ, KEYS, VOLUME/TUNE/FINE, the software envelope drawn in steps, ADSR faders); in place of the SID filter,
  the AY CHIP panel (NOISE, BUZZ OCT, BUZZ SHAPE with the shape drawn, 60 HZ); in the bar AY/YM and the machine (menu),
  Authentic ADSR and Hard restart greyed out; the screen shows "4× AY-3-8910 SPECTRUM 128" and A/B/C. The drawer has
  a universal 40-contact ZIF socket: SID 28 pins, AY 40 ("GI AY-3-8910", "YAMAHA YM2149F"); the foam holds SID 8580,
  SID 6581, AY-3-8910, YM2149. Inserting a chip selects chip and model when it is seated.
  **Phase 3 complete**, tried by Franco in Sol DAW: "It works".
