# IMPLANT — Phase 2: polyphony (v0.1, 2026-12-26)

## Franco's choices
- Three modes, chosen at the top: **MONO**, **LAYER** (default), **VOICE**.
  - MONO: one note at a time on the first chip, the three voices layered (like Phase 1).
  - LAYER: each note takes a whole chip with its three voices layered (4 chips = 4 notes).
  - VOICE: each note takes one voice (4 chips = 12 notes), with the settings of its column (Voice 1, 2, 3); only the
    voices that are on and follow the keyboard are used.
- From 1 to 8 chips (4 by default), all of the same model and clock, each with its own internal filter.

## How it works
- `SidBank`: the chips add up their sound at the internal rate, and the anti-aliasing filter runs only once. Outputs
  for the patchbay: Voice N and Osc N are the sum of the chips, Env N the highest one, Chip mix the sum (× 0.5 in LAYER
  and VOICE, for headroom). Measured cost: 1 chip 4.7%, 4 chips 9.9%, 8 chips 16.7% of a core.
- Notes: they go to the slot that has been free the longest (release tails end in peace); with every slot busy the
  oldest one is stolen; the same note played again restarts in the same slot; changing the mode or the chip count
  closes all notes.
- There is still one patchbay: Keys gives the gate (a key held down), the last note and its velocity.
- In the window: MONO / LAYER / VOICE and "4 CHIPS" (a menu from 1 to 8) in the top bar; the screen says "4× SID".

## For later
- A drawer with more sockets (today it shows one chip; the screen says how many there are).
- A silent chip (no notes, envelopes at zero) could be skipped to save CPU.
- Loud chords in LAYER/VOICE make Safe Output work: lower Output Level if you hear it.
