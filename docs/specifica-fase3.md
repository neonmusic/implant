# IMPLANT — Fase 3: il chip AY-3-8910 (v0.1, 2026-12-26)

## Obiettivo
Un secondo chip nel cassettino: l'AY-3-8910 (ZX Spectrum 128, Amstrad CPC, MSX) e il suo gemello YM2149 (Atari ST),
scritti da zero dal comportamento documentato, con le stesse regole del SID: fedeltà prima di tutto, le possibilità in
più intorno al chip.

## Il chip (comportamento documentato)
- 3 canali a onda quadra: periodo a 12 bit, frequenza = clock / (16 × periodo).
- 1 generatore di rumore condiviso: periodo a 5 bit, registro a scorrimento a 17 bit (nuovo bit = bit 0 XOR bit 3).
- Mixer (registro 7): per ogni canale, quadra e rumore si spengono separatamente (bit a 1 = spento); l'uscita del
  canale è (quadra o spenta) E (rumore o spento). Con tutti e due spenti il canale dà il suo volume fisso: il trucco
  dei campioni scritti nel registro del volume.
- Volume per canale a 4 bit, oppure (bit 4) l'inviluppo.
- 1 inviluppo hardware condiviso: periodo a 16 bit, 16 forme (CONT, ATT, ALT, HOLD); scrivere la forma lo fa ripartire.
  AY: 16 gradini per giro; YM2149: 32 gradini, stesso giro.
- Volumi logaritmici: AY 16 livelli (circa 3 dB l'uno, valori misurati sul chip vero), YM 32 livelli (1,5 dB).
- L'uscita è solo positiva (una tensione da 0 al volume): la continua resta, come sul piedino vero.
- Clock: ZX Spectrum 128 1,7734 MHz, Amstrad CPC 1 MHz, MSX 1,7898 MHz, Atari ST 2 MHz.

## Intorno al chip
- Il "player": niente ADSR nel chip; come i programmi musicali dello Spectrum, IMPLANT cambia il volume a ogni
  fotogramma (50 Hz) seguendo un inviluppo software. Il basso "buzz": l'inviluppo hardware alla frequenza della nota.
- La patchbay, la polifonia (MONO / LAYER / VOICE), le skin: le stesse del SID.

## Consegne
1. Il motore AY con test e WAV. 2. Il player (MIDI → registri, inviluppo software, polifonia). 3. La finestra: le voci
dell'AY, il chip AY a 40 piedini nel cassettino, la spugna e lo schermo.

## Stato
- 2026-12-26, consegna 1 fatta: `src/chips/ay/AyChip.h/.cpp` (RetroChip, con `renderInternal` per i banchi), test
  `tests/AyTests.cpp` (quadra su 4 macchine, uscita positiva, volumi, mixer e campioni col volume, rumore, le 16 forme
  dell'inviluppo AY e YM, il giro dell'inviluppo, costo 3,8% di un core), WAV `test-wav/ay-*`.
  La struttura `Internal` (suono a velocità interna) ora sta in `RetroChip`, comune a SID e AY.
- 2026-12-26, consegna 2 fatta: il player. `src/chips/ay/AyBank` (1-8 AY sommati, come SidBank), `src/plugin/AyPlayer`
  (note → registri; inviluppo software a 50/60 Hz con i gradini di volume sui fotogrammi; buzz: l'inviluppo hardware
  alla frequenza della nota ± ottave, lo comanda la nota buzz partita per ultima, ogni nota buzz lo fa ripartire, a gate
  chiuso il buzz tace). Parametri: "chip" (SID/AY), per voce `ay1_…` (on, tone, noise, buzz, transpose, fine, volume,
  attack, decay, sustain, release, keys), per il chip `ay_model`, `ay_clock`, `ay_noise`, `ay_shape`, `ay_buzz_octave`,
  `ay_frame_rate`. Il processore assegna le note come per il SID (MONO/LAYER/VOICE) e passa i "piani" al player; l'Hard
  restart (e i 40 ms) solo col SID. Test `tests/AyPlayerTests.cpp`, WAV `test-wav/player-*` (dal plugin intero).
  La finestra non comanda ancora l'AY: arriva con la consegna 3.
- 2026-12-26, consegna 3 fatta: la finestra. Col chip AY nello zoccolo: le voci diventano CHANNEL A/B/C (TONE, NOISE,
  BUZZ, KEYS, VOLUME/TUNE/FINE, inviluppo software disegnato a gradini, fader ADSR); al posto del filtro del SID il
  pannello AY CHIP (NOISE, BUZZ OCT, BUZZ SHAPE con la forma disegnata, 60 HZ); nella barra AY/YM e la macchina
  (menu), Authentic ADSR e Hard restart spenti; lo schermo "4× AY-3-8910 SPECTRUM 128" e A/B/C. Il cassettino ha uno
  ZIF universale a 40 contatti: SID 28 piedini, AY 40 ("GI AY-3-8910", "YAMAHA YM2149F"); la spugna ha SID 8580, SID
  6581, AY-3-8910, YM2149 (Paula e POKEY spenti). Infilare un chip sceglie chip e modello quando si siede.
  Foto: `mockup/implant-ay.png`, `mockup/implant-ay-animation.png`. **Fase 3 completa**, provata da Franco in Sol DAW: "Funziona".
