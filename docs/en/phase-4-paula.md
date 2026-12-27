# IMPLANT — Phase 4: Paula, the Amiga sound chip (v0.1, 2026-12-26)

## Goal
A third chip in the drawer: Paula (MOS 8364), the sound chip of the Amiga 500 and 1200, written from scratch from the
documented behaviour (Amiga Hardware Reference Manual), with the same rules as the SID and the AY: fidelity first, the
extra possibilities around the chip.

Paula is different from the other two: it has no oscillators. It plays **8-bit samples** that it reads by itself from
the Amiga's memory (the "chip RAM"), each at its own speed. The sound of MODs, of ProTracker, of Amiga games.

## The chip (documented behaviour)
- 4 channels, each reads 16-bit words (two signed 8-bit samples) from chip RAM by itself (DMA).
- Per channel (chip registers, real addresses): `AUDxLC` where the sample is, `AUDxLEN` how many words (0 = 65536),
  `AUDxPER` the period (clock ticks per sample), `AUDxVOL` the volume (0…64, linear; bit 6 means 64), `AUDxDAT` the
  data (written by hand when DMA is off). Channels at 0xA0, 0xB0, 0xC0, 0xD0.
- `DMACON` (0x96) switches the DMA of each channel on and off (bit 15 = set / clear; bit 9 the master DMA).
- **The loop**: when DMA starts, the chip copies where the sample is and how long it is and raises the interrupt; from
  then on `AUDxLC` and `AUDxLEN` can be rewritten: they apply to the next round. This is how a sample plays from the
  start and then repeats only the loop part, as in ProTracker.
- Sample rate: clock / period. PAL clock 3,546,895 Hz, NTSC 3,579,545 Hz. DMA delivers one word per screen line: below
  a period of about 113 the chip goes no faster (about 31 kHz).
- **No interpolation**: each sample holds until the next one arrives (in steps). The images of the sound above the
  sample rate stay: that is the beautiful "dirt" of the Amiga.
- Fixed stereo: channels 0 and 3 on the left, 1 and 2 on the right.
- `ADKCON` (0x9E), the "attach" modes: a channel drives the volume and/or the period of the next channel with its data
  (channel 0 → 1, 1 → 2, 2 → 3); the driving channel is silent.

## Around the chip: the Amiga board
Like the C64's capacitor, the filters live on the board, not in Paula, but they make the Amiga sound:
- **A500**: a fixed one-pole low-pass at 4.4 kHz (360 Ω resistor, 0.1 µF capacitor). The soft sound.
- **A1200**: the same filter at 34 kHz: almost open, the bright sound.
- **The LED filter**: a two-pole low-pass (Butterworth, Sallen-Key) at 3.1 kHz, switched on and off by software
  together with the power light. ProTracker drives it with effect E0.
- The 5 Hz high-pass at the output: done by the patchbay's Output module (as for the C64).
The values are those of the components on the schematic (the same ones accurate emulators use).

## The outputs in IMPLANT
- Voice N: channel N (sample × volume), before the board filters, in steps as it comes out. Osc N: the sample without
  volume. Env N: the volume (0…1). Chip mix: left and right after the board filters, and their average.
- All aligned, 16 samples of delay like the other chips.

## The player (delivery 2)
Paula has no idea what a note is: like ProTracker, IMPLANT picks the period for the note, starts the sample and writes
the loop. A software volume envelope at 50 Hz (the trackers' "ticks"), as for the AY.
The samples:
- **Factory 8-bit waveforms**, short and looped (squares, sawtooth, triangle, the shapes of Amiga chiptunes): IMPLANT
  plays straight away, without files.
- **Your own samples**: a loaded WAV becomes 8-bit (with or without dithering, your choice), at most 128 KB as in the
  MOD format, with loop start and length.
- Memory: 512 KB of chip RAM (A500) or 2 MB (A1200), like the real machine.

## Deliveries
1. The Paula engine with tests and WAVs.
2. The player: notes → periods, factory samples, loading WAVs, loops, envelope, polyphony (MONO / LAYER / VOICE), the
   plugin parameters.
3. The window: the four channels, the sample screen, A500 / A1200, LED, the 48-pin Paula chip in the drawer.

## Status
- 2026-12-26, delivery 1 done: `src/chips/paula/PaulaChip.h/.cpp`, tests in `tests/PaulaTests.cpp` (PAL and NTSC
  speed, steps without interpolation at -30 dB, linear volume and bit 6, fixed stereo, loop and interrupts, the DMA
  limit at 113, AUDxDAT by hand, DMA stopping, attach, A500 / A1200 / LED filters as on the schematic, byte-wide
  registers, cost 5% of a core), WAVs in `test-wav/paula-*`: a melody on the square, drums at C-1/2/3, a little
  ProTracker-style piece on 4 channels in three versions (A500, A1200, A500 with the LED). Listened to by Franco:
  "all good".
- 2026-12-26, delivery 2 done (listened to by Franco: "Sound good"): the player. `src/chips/paula/PaulaBank` (1-8
  Paulas reading the same chip RAM, stereo, width), `src/plugin/PaulaSamples` (factory 8-bit shapes: Square, Pulse 25%,
  Pulse 12%, Saw, Triangle, Sine, Organ, Hollow, Vox, Chip bass, Noise; WAV → 8-bit at 16574 Hz, normalised, with or
  without dithering, with the file's loop), `src/plugin/PaulaPlayer` (notes → periods, sample from the start and then
  the loop like ProTracker, software envelope at 50/60 Hz, high notes on the 16- and 8-sample shapes). Parameters:
  "chip" is now SID / AY / Paula; per channel `pa1_…pa4_` (on, wave, transpose, fine, volume 0-64, attack, decay,
  sustain 0-64, release, keys); per chip `pa_model` (A500 / A1200), `pa_clock` (PAL / NTSC: also the 50 / 60 frames),
  `pa_led`, `pa_width`. Polyphony: MONO / LAYER / VOICE as for the other chips, 4 voices per chip in VOICE. Stereo in
  the patchbay: new jacks Mix L, Mix R, Voice 4, Osc 4, Env 4 on the Chip module; Output Left ← Mix L, Right ← Mix R
  (with a cable in Left, Right follows Left as before). Tests in `tests/PaulaPlayerTests.cpp`, WAVs in
  `test-wav/paula-player-*`.
  Good to know: a loaded sample goes at most 11 semitones above middle C (DMA stops at period 113), as on the Amiga.
- 2026-12-26, delivery 3 done and tried in Sol DAW (Phase 4 complete): the window. With the Paula chip in the socket:
  four CHANNEL A-D cards (two per row, big lettering): the waveform screen (factory shapes in steps, or the loaded
  sample with its loop; a click opens the menu of shapes, "Load sample…", "Load sample with dither…", "Clear the
  sample"; a WAV can be dragged onto it), VOLUME / TUNE / FINE, ADSR faders, KEYS, the stepped envelope, the meter,
  LEFT / RIGHT. Right-clicking a card gives everything (also on, KEYS, Reset, Skin, size). In place of the SID filter,
  the PAULA CHIP panel: LED FILTER with the Amiga's POWER light (bright with the filter on, dim without), the board
  filter, WIDTH, the chip RAM in use (512 KB, A-D). In the bar A500 / A1200 and PAL / NTSC; Authentic ADSR and Hard
  restart greyed out. The screen shows "4× PAULA A500 PAL 3546895 Hz" and A-D. The drawer: a universal 48-contact ZIF
  socket, Paula "MOS 8364R7 PAULA" with 48 pins.
