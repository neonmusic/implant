# IMPLANT — Phase 5: the Atari POKEY chip (v0.1, 2026-12-26)

## Goal
The fourth chip in the drawer: POKEY (C012294), the sound chip of the Atari 400/800/XL/XE computers, of the 5200, of
the 7800 (in some cartridges) and of many arcade games (Gauntlet, Marble Madness). Written from scratch from the
documented behaviour, with the same rules as the others: fidelity first, the extra possibilities around the chip.

POKEY is the "dirty" one of the family: four channels, but no pretty waveforms. It has frequency **dividers** and
**noise generators** (polynomial counters) that "mask" the output: hence the metallic buzz, the "engine" basses and the
coloured-noise percussion typical of the Atari. Out-of-tune chords (POKEY's 8-bit scale is crooked) are part of its
character.

## The chip (documented behaviour)
- Clock: NTSC 1,789,773 Hz (3.579545 MHz / 2), PAL 1,773,447 Hz.
- **4 channels**, each with an 8-bit divider (`AUDF1-4`, registers 0, 2, 4, 6) and a control (`AUDC1-4`, registers
  1, 3, 5, 7): bits 0-3 volume (16 levels), bit 4 "volume only" (the output is the fixed volume: samples written by
  hand), bits 5-7 the "distortion".
- **The channel clock**: 64 kHz (clock / 28) or 15 kHz (clock / 114, `AUDCTL` bit 0); channels 1 and 3 also straight
  at 1.79 MHz (`AUDCTL` bits 6 and 5).
  - At 64 or 15 kHz the divider counts `AUDF + 1` ticks; at 1.79 MHz `AUDF + 4` (the chip's delay).
  - **16 bit**: channels 1+2 (`AUDCTL` bit 4) or 3+4 (bit 3) join: the first holds the low digits, the second the high
    ones and plays. `AUDF + 1` ticks, at 1.79 MHz `AUDF + 7`. This is how basses and in-tune notes are made.
  - A new `AUDF` counts from the next round of the divider, not immediately.
- **The polynomial counters** (they advance on every clock tick, always, never stopping): 4 bit (cycle of 15), 5 bit
  (31), 17 bit (131071), which `AUDCTL` bit 7 shortens to 9 bit (511). The 4-bit one gives 000011101100101, the
  sequence recorded from a real chip.
- **A channel's divider round**: unless the distortion skips the 5-bit counter (bit 7 = 0), the round only counts when
  the 5-bit counter gives 1. Then the output: bit 5 = 1 flips it (pure tone), otherwise it takes the bit of the 4-bit
  counter (bit 6 = 1) or of the 17/9-bit one (bit 6 = 0). The eight distortions (bits 7-5): 0 5+17, 1 5 pure,
  2 5+4, 3 5 pure, 4 17, 5 pure, 6 4, 7 pure. Since the noise is "read" at the channel's rate, changing the pitch
  changes the colour of the noise and turns it into a buzz.
- **The high-pass filter** (`AUDCTL` bit 2: channel 1 by 3; bit 1: channel 2 by 4): a flip-flop that remembers
  channel 1's output every time channel 3 completes a round; channel 1 only sounds where its output differs from the
  remembered one (XOR). Two close frequencies: the "phaser" sound of Atari pads.
- `STIMER` (register 9): restarts the four dividers together (the phases line up). `SKCTL` (register 15): with bits
  0-1 at zero the chip is stopped (at power-on); IMPLANT switches it on like the Atari operating system does.
  `RANDOM` (reading register 10): 8 bits of the 17/9-bit counter.
- **The output**: each channel is a current (0 or its volume); the four currents add up on the pin, which is not
  linear: loud channels together get "squashed". No document gives the measured curve; IMPLANT uses a soft
  saturation, `y = s / (s + 60)` normalised (s = sum of the volumes, 0…60): one channel at 15 gives 0.4, all four at
  15 give 1 (2.5 times one, instead of 4). **Chosen by ear**, like the "limits" of the 6581: to be revised if a
  measurement turns up.
- The output is positive only (a current): the DC stays, as on the pin; the Output module removes it.

Not included: the serial port and "two-tone" (used for recording to cassette, they never reach the sound), the
keyboard and the paddles (POKEY reads them, but they make no sound).

## The outputs in IMPLANT
- Voice N: channel N as it comes out (volume / 15 when it sounds, 0 when silent). Osc N: the same, at ±1, without
  volume. Env N: the volume (0…1). Chip mix: the sum after the saturation (0…1).
- All aligned, 16 samples of delay like the other chips.

## Around the chip (delivery 2: the player)
- POKEY has no envelopes: like the Atari music programs (RMT, Raster Music Tracker), IMPLANT changes the volume on every
  frame (50 Hz PAL, 60 NTSC) with a software envelope; the player tricks work here too.
- How many voices per chip: **the player chooses from the panel** (Franco, 2026-12-26), the LAYOUT: 4 × 8-bit,
  2 × 16-bit, 16-bit + 2 × 8-bit (default: voice 1 in tune), 2 × 8-bit + filter.
- The patchbay, polyphony (MONO / LAYER / VOICE), the skins: the same.

## Deliveries
1. The POKEY engine with tests and WAVs.
2. The player: notes → dividers, distortions, 8/16 bit, filter, software envelope, polyphony, the plugin parameters.
3. The window: the four channels, the POKEY CHIP panel, the 40-pin "C012294" chip in the drawer.

## Status
- 2026-12-26, delivery 1 done: `src/chips/pokey/PokeyChip.h/.cpp` (RetroChip, `renderInternal` with 4 voices
  `QuadInternal` like Paula), tests in `tests/PokeyTests.cpp`: the four polynomial counters (longest cycle; the 4-bit
  one gives the sequence recorded on the real chip), frequencies at 64 kHz, 15 kHz, 1.79 MHz and 16 bit (NTSC and PAL,
  within 1%), positive-only output, volume only, the pin, distortions (the 5-bit counter lets 15 rounds out of 31
  through; noise at 17 and 9 bits), high-pass filter, STIMER, SKCTL, RANDOM. WAVs in `test-wav/pokey-0*.wav`, all
  together in `pokey-all.wav`.
  - Technical choices: the chip runs one clock tick at a time (1.79 MHz), but skips in one go the ticks where no
    channel completes a round (`quietTicks` / `skip`): a test compares it sample by sample with the tick-by-tick chip
    (identical). The polynomial counters are bit tables computed once. Cost: 5.2% of a core per chip (much of it is
    the anti-aliasing filter, which in the banks runs only once).
  - The 4- and 5-bit counters skip the "all ones" state (7 ones out of 15, 15 out of 31): that is why distortion $2
    lets 15 rounds out of 31 through.
  - At 64 and 15 kHz the rounds are multiples of 28 or 114, which share the factor 7 with the 9-bit cycle
    (511 = 7 × 73): there the 9-bit noise sounds "pitched". That is how the chip behaves, not a bug.
  - STIMER resets the outputs to 0 and the filter to "off"; the real chip's delay of about 4 ticks is not modelled.
- 2026-12-26, delivery 2 done: the player.
  - `src/chips/pokey/PokeyBank` (1-8 POKEYs added together; `setRouting`: the Voice N outputs are the player's voices,
    not the channels: with 16 bits the voice comes out of the second channel of the pair, with the filter the clock
    channels are not voices).
  - `src/plugin/PokeyPlayer` (notes → registers, software envelope at 50/60 Hz, player tricks including the noise hit,
    the four LAYOUTs).
  - Parameters: "chip" now has four choices (SID, AY, Paula, POKEY: the state saves the real value, older projects do
    not change); per voice `pk1_…` (on, distortion, transpose, fine, volume 0-15, attack, decay, sustain 0-15, release,
    keys and the tricks); per chip `pk_layout`, `pk_clock` (PAL/NTSC), `pk_base` (64/15 kHz for the 8-bit voices),
    `pk_poly9`, `pk_filter_shift` (-16…+16, default +1).
  - The distortions, with plain names: Pure ($A), Buzz ($C, the 4-bit counter), Gritty ($2, the 5-bit counter on the
    tone), Rough ($4), Noise ($8, the 17-bit counter), Crackle ($0, 5 + 17).
  - **In-tune notes**: the player picks the divider whose sequence sounds closest to the note. Pure: the tone. Buzz:
    the 4-bit cycle (15 divider rounds, fewer if the period shares a 3 or a 5 with 15: the player knows), almost 4
    octaves lower: that is how the Buzz bass stays in tune (the "distortion C" tables of Atari musicians). Gritty: 62
    rounds. The noises: the note's divider gives the colour. At 8 bits all 256 dividers are tried; at 16 bits the
    nearby ones. Measurements: 16-bit Pure at most 1.7 cents, Buzz 4 cents; 8-bit Pure (the crooked scale) 17 cents
    on notes 48-84, Buzz 27 cents on notes 28-52.
  - The filter: voices 1 and 2 (channels 1 and 2) with the high-pass; channels 3 and 4 on the same note shifted by
    FILTER SHIFT dividers, at zero volume. A shift of 0 = silence (that is the chip).
  - The processor: the voices per chip follow the layout (changing it closes the notes, like changing the mode); the
    VOICE slots are grouped by voices per chip. Tests in `tests/PokeyPlayerTests.cpp`, WAVs in
    `test-wav/pokey-player-*` (all of them: `pokey-player-all.wav`).
- 2026-12-26, delivery 3 done: the window and the presets.
  - The drawer: POKEY is a real chip in the foam ("C012294B-01 POKEY", 40 pins, "ATARI 8246 USA"), in the drawer menu
    and draggable; once seated it sets "chip" to POKEY.
  - Four VOICE 1-4 cards like Paula (`PokeyVoice` in `ui/Sections`): the screen draws the sequence coming out of the
    channel with the chosen distortion (from the chip's counters: Pure, the 4-bit, the 5-bit...), a click opens the
    menu of distortions (with what they do); top right, which channels the voice uses in the layout ("CH 1+2 16-BIT",
    "CH 1 FILTER BY 3"); a voice the layout does not use is visibly dimmed ("NOT USED BY THIS LAYOUT"), its controls
    remain.
  - The POKEY CHIP panel (`PokeyPanel`): the four LAYOUT buttons, the channel map (V1, LOW, CLK), 9-BIT NOISE, the
    filter SHIFT (active only with the filter layout). Right-click: everything, with what each layout does.
  - In the top bar the two model buttons become 64 KHZ / 15 KHZ (POKEY has a single model), PAL / NTSC the Atari
    clock; Authentic ADSR and Hard restart greyed out. The screen: "4× POKEY C012294 PAL 1773447 Hz" and the voices of
    the layout. The PLAYER page has POKEY's four voices (vibrato, slide, time, noise, ARP).
  - **40 POKEY presets** (six categories) in `FactoryPresets.cpp` (the `Pk` builder), and Generate for POKEY. There
    are now 160 factory presets, 161 DAW programs. To listen to: `test-wav/presets-pokey-all.wav`.
  - **POKEY complete** (engine, player, window, presets).
