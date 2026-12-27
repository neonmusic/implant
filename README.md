# IMPLANT

A strange machine for nerdy musicians, made by **Neon** for [Sol DAW](https://github.com/neonmusic/sol-daw).
Open the drawer, plug in a retro console chip, and send its sound through a semi-modular patchbay.

![IMPLANT](images/implant.png)

## The chips

- **SID** 6581 / 8580 (Commodore 64): three voices, the real filter, ring and sync.
- **AY-3-8910 / YM2149** (ZX Spectrum 128, Amstrad CPC, MSX, Atari ST): tone, noise and the buzzer envelope.
- **Paula** (Amiga 500 / 1200): four 8-bit sample channels, the LED filter, hard stereo. Drop your own WAVs in.
- **POKEY** (Atari 400 / 800 / XL / XE): four channels, 8-bit or 16-bit, the polynomial distortions and the high-pass filter.

Up to 8 chips at once for polyphony, music-player tricks (arpeggio, vibrato, slide, noise hit, PWM, filter sweep),
a semi-modular patchbay, 160 factory presets and a Generate button.

## Install

**Linux** (Ubuntu 24.04, Linux Mint 22 or newer): download `implant_<version>_amd64.deb` and open it, or run
`sudo apt install ./implant_<version>_amd64.deb`. The VST3 and LV2 plugins go to `/usr/lib/vst3` and `/usr/lib/lv2`.

**Windows** (beta, not digitally signed): run `implant-<version>-windows-beta-setup.exe`. Windows SmartScreen may
warn you: choose *More info* → *Run anyway*. The VST3 plugin goes to `C:\Program Files\Common Files\VST3`.

Then let your DAW rescan its plugins and put IMPLANT on a MIDI track.

## Build it yourself

You need CMake 3.22+, a recent C++ compiler (GCC 13, Clang 17 or Visual Studio 2022) and [JUCE 9.0.6](https://github.com/juce-framework/JUCE) in `third_party/JUCE`.

```bash
git clone --depth 1 --branch 9.0.6 https://github.com/juce-framework/JUCE.git third_party/JUCE
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

## How it is made

The design notes, one per phase, are in [`docs/en`](docs/en): the idea, the SID, polyphony, the AY, Paula, POKEY,
the presets and the player tricks.

## Licence

Free and open source under the GNU AGPL v3 (see `LICENSE`). The chip engines are written from scratch from the
documented behaviour of the original hardware.
