# IMPLANT — I trucchi da player (v0.1, 2026-12-26)

## Perché
I programmi musicali del C64, dello Spectrum e i tracker dell'Amiga non lasciavano il chip fermo: a ogni fotogramma
(50 volte al secondo in Europa, 60 in America) riscrivevano i registri. Da lì vengono i suoni "da chip" che tutti
conoscono: gli accordi finti degli arpeggi, il vibrato, l'impulso che respira, le casse del C64 che scendono, il colpo
di rumore del rullante. IMPLANT ora fa lo stesso. **Il chip non cambia**: cambiano solo le scritture, a gradini, un
passo per fotogramma, come sulle macchine vere (fedeltà prima di tutto).

Franco ha detto "vai avanti" mentre era fuori casa (2026-12-26): le scelte qui sotto le ho prese io, da rivedere con lui.

## Cosa c'è
Per tutto il chip (una manopola sola, vale per SID, AY e Paula):
- **Arpeggio**: CHORD (Off, Octave, Fifth, Power, Major, Minor, Major 7, Minor 7, Dominant 7, Sus 4, Diminished) e
  SPEED (da 1 a 8 fotogrammi per nota; 1 = 50 note al secondo, l'accordo "finto" classico).
- **Vibrato**: RATE (0,5-12 Hz) e DELAY (0-1,5 s: parte dopo, come nei player).
- **Glide**: 0-2 s, l'altezza scivola fra una nota e l'altra (anche fra note legate in MONO).
- **Filter sweep** (solo SID): SWEEP (-2047…+2047 valori del cutoff) e TIME: a ogni nota il cutoff del chip parte
  spostato e torna al suo posto. Uno per chip, perché il filtro è uno per chip (in LAYER ogni nota ha il suo).

Per ogni voce (riga della pagina PLAYER):
- **VIBRATO** (0-100 cent), **SLIDE** (-48…+48 semitoni: la nota parte così spostata e scivola alla sua altezza) e il
  suo **TIME**, **ARP** (la voce segue l'arpeggio; acceso di serie, conta solo se un accordo è scelto).
- **NOISE** (SID e AY, 0-6 fotogrammi): i primi fotogrammi della nota sono solo rumore. La batteria del C64: un colpo di
  rumore e poi il triangolo (o l'impulso) che scende con lo slide.
- **PWM** e **RATE** (solo SID): la larghezza dell'impulso si allarga e si stringe (triangolo che riparte con la nota).

## Dove stanno le cose
- `src/plugin/PlayerTricks.h/.cpp`: il motore, C++ puro. `update` a ogni aggiornamento (gate, altezza senza pitch bend),
  `frame` a ogni fotogramma; poi si leggono `pitch`, `noise`, `pwmOffset`, `cutoffOffset`. Il pitch bend sta sopra
  (non fa partire il glide).
- `src/plugin/TrickParams.h`: le manopole lette dal thread audio, in fotogrammi.
- Le manopole: `v1_vibrato`, `v1_slide`, `v1_slide_time`, `v1_noise_hit`, `v1_arp`, `v1_pwm`, `v1_pwm_rate` (SID);
  `ay1_…` senza PWM; `pa1_…` senza PWM né NOISE; `arp_chord`, `arp_speed`, `vibrato_rate`, `vibrato_delay`, `glide`,
  `filter_sweep`, `filter_sweep_time`.
- SID: ora anche il SID ha i fotogrammi del player (50 PAL, 60 NTSC, secondo il clock); il processore li usa in
  `updateChip` (frequenza, larghezza dell'impulso, forma d'onda per il rumore, cutoff per chip).
- AY: `AyPlayer` (anche il buzz segue l'altezza dei trucchi: un arpeggio sul buzz bass funziona). Il colpo di rumore
  spegne il tono e accende il rumore nel mixer.
- Paula: `PaulaPlayer` (il periodo segue l'altezza dei trucchi; i campioni restano al limite del DMA).
- La finestra: nella sezione di destra due tasti grandi, **PATCHBAY | PLAYER TRICKS** (prima erano linguette piccole e Franco non le trovava: 2026-12-26) (`ui/PlayerPanel.h/.cpp`). La pagina
  mostra le manopole del chip nel cassettino. Tasto destro: "Reset the player tricks" e tutto il resto; nel menu di
  sempre "Show the player tricks / Show the patchbay". Foto: `mockup/implant-player*.png`.

## I preset
Usano i trucchi dove servono: vibrato sui lead, glide su alcuni lead e bassi, PWM sul Pulse Bass, sugli archi e sui
cori, filter sweep su Pulse Bass, Funk Pluck e Saw Pluck, slide sui tom. Nuovi (al posto di altri meno riusciti, i
preset restano 120): SID **C64 Kick**, **C64 Snare**, **Chord Arp**, **Laser**; AY **Kick** e **Noise Snare** rifatti,
**Spectrum Arp**, **Laser Zap**; Paula **Tracker Arp**. Generate usa i trucchi per categoria.

## Due bug trovati strada facendo (c'erano già)
- **Note legate col sustain al massimo e Authentic ADSR spento**: il livello girava da 255 a 0 e si fermava, muto. Col
  chip vero (Authentic ADSR acceso) succede davvero (reSID lo ha verificato su ENV3) ed è il motivo dell'hard restart,
  acceso di serie in IMPLANT. Senza Authentic ora un attack che trova il livello a 255 passa al decay. Test in
  `EnvelopeTests`.
- **Il primo colpo dopo un cambio di modo** (MONO/LAYER/VOICE o numero di chip) si perdeva: il cambio chiudeva le note
  dopo che la nota del blocco era già arrivata. Ora il cambio si guarda all'inizio del blocco (`takeModeChanges`).

## Controlli (tests/TricksTests.cpp)
- Il motore: arpeggio maggiore 60 64 67 a ogni fotogramma, speed 2, ARP spento; slide +12 in 4 fotogrammi; colpo di
  rumore di 2 fotogrammi; glide di 4 fotogrammi da 60 a 68; vibrato fermo durante il ritardo e poi ±50 cent; PWM a
  triangolo; filter sweep solo sul chip della nota.
- Attraverso il plugin, misurando l'altezza nel suono: arpeggio del SID (Do, Mi, Sol), vibrato del SID dopo 300 ms,
  glide del SID, cassa che scende, filter sweep che apre il filtro, arpeggio minore dell'AY, vibrato e arpeggio di
  Paula. WAV: `test-wav/tricks-*.wav` (tutti insieme: `tricks-all.wav`).

## Da decidere con Franco
- Dove stanno le manopole (pagina PLAYER al posto della patchbay) e se ne vuole altre: per esempio un arpeggio con
  l'ordine (su, giù, su e giù), una "tabella" di forme d'onda per fotogramma, il vibrato che segue la velocity.
