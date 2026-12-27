# IMPLANT — Presets (v0.1, 2026-12-26)

## Franco's choices
- **About 120 factory presets**: 40 per chip (SID, AY, Paula; POKEY's 40 came with Phase 5, 160 in all), in six
  categories: Lead, Bass, Pad, Keys & Plucks, Drums, FX.
- **Menu and arrows**: click the patch box at the top → chip → category → preset; ◀ ▶ next to it to try them one after
  the other. Everything also in the right-click menu, everywhere ("Presets" submenu).
- **Saving your own** ("Mine"), **Generate**, and the presets in the **DAW's program list**.
- The factory presets live inside the plugin (written in the code): they work in every DAW, without files lying
  around. The ones saved by the player live in a user folder, shared by every DAW on that computer; to take them to
  another computer there is Export / Import (a `.implant` file). The DAW project saves the whole sound inside itself
  anyway, Paula samples included.

## What a preset holds
- The chip in the drawer, all its knobs, how notes are played (MONO / LAYER / VOICE, how many chips), the patchbay
  knobs and its cables; for Paula also the channels' samples.
- Only the knobs that differ from Init: the others go back to Init. So a preset is always the whole sound.
- It does not touch (they belong to the player, not to the sound): Safe Output, pitch bend, **Hard restart** (it changes
  the delay the DAW compensates), the skin, the window size. "Reset everything to Init" resets those too.

## Where things are
- `src/plugin/ImplantPresets.h/.cpp`: the preset (real values, not 0…1: 3 st, 400 ms, choice number 2), the files
  (XML `ImplantPreset`, with `Values`, `Cables`, `PaulaSamples` in base64), the folder (`~/.config/IMPLANT/Presets`,
  on Windows `AppData\Roaming\IMPLANT\Presets`), Init per chip.
- `src/plugin/FactoryPresets.cpp`: the factory presets and Generate.
  - One "builder" per chip (`Sid`, `Ay`, `Pa`, `Pk`) starts from Init with all voices off and switches on what is
    needed. SID times follow its 16 steps, AY, Paula and POKEY times are in ms.
  - Around the chip: `envFilter` (the patchbay filter opened by its envelope: VCA Out → Output Left), `lfoFilter`
    (LFO → cutoff of the patchbay filter), `tremolo` (Chip mix → VCA, LFO → CV), `level` (Output).
  - A SID voice that is off still runs: it is the source for sync and ring (`source`).
  - **Paula's factory samples are not files: they are synthesised in code** at 16574 Hz (Paula's rate) and become
    8-bit like a loaded WAV. Strings, an "ah" choir, a warm pad (additive, looped: 25340 samples = exactly 400 periods
    of middle C, so the loop runs without clicks); piano, plucked guitar, marimba, FM bell, orchestra hit, kick,
    snare, closed and open hi-hat, clap, tom. Each one is synthesised only once. A sound already at 16574 Hz skips the
    resampling (`PaulaSamples::convert`).
  - Preparing all the presets takes about 170 ms the first time they are needed (when the plugin opens: the DAW asks
    for the list).
- `ImplantProcessor`: `applyPreset` (from the window thread: knobs with gestures, cables, samples), `capturePreset`,
  `presetEdited` (the asterisk); the project state remembers the loaded preset (child `ImplantPreset`). DAW programs:
  0 = Init (of the current chip), then the factory presets. If the DAW asks for the program that is already loaded,
  nothing is touched (some DAWs do that when reopening a project). A program change arriving outside the window thread
  waits for an `AsyncUpdater`.
- `ImplantEditor`: the patch box (chip · category above, the name below with `*` if edited), ◀ ▶, the Generate die
  (same category as the current preset, or a random one); the menus, Save (name and category; same name: asks whether
  to replace), Export, Import (among mine, with a free name), Delete one of mine (to the trash), Show my presets folder.

## Generate
- For the chip in the drawer and a category (or a random one). Ranges per category (attack, decay, sustain, release),
  shapes, musical intervals between the voices (unison, octave, fifth, twelfth), sometimes the filter; for the SID
  sometimes sync or ring, for the AY the buzz, for Paula A1200 and the LED filter. A two-word name ("Neon Ghost").

## Checks (tests/PresetTests.cpp, tools/HostCheck.cpp)
- 40 per chip, every category at least 6, all names different; every knob exists and is within range; the cables
  connect.
- Each one plays: RMS above 0.01 (drum hits: peak above 0.12) and no peak above 0.95 (Safe Output must not kick in).
  The levels end up in `test-wav/preset-levels.txt`.
- Applied: no asterisk; a knob or a cable touched: asterisk.
- Saved to a file and reloaded into another plugin: knobs, cables and Paula sample identical; the project state
  remembers the preset.
- The DAW sees all the programs and applies one (also from the installed VST3, with HostCheck).
- Generate: 60 random sounds, all within range, all playing.
- To listen to: `test-wav/preset-<chip>-<category>.wav` and `presets-<chip>-all.wav` (all of them, in menu order).

## Limits today (for later)
- The "player tricks" (vibrato, PWM, arpeggios, slide, glide, noise hit, filter sweep) are now there and the presets
  use them: see `player-tricks.md`. Still to do, if Franco wants them: per-frame waveform tables.
- The chips' volume is the real one: the AY is quieter than SID and Paula (about 6 dB); the presets do not boost it.
