# IMPLANT — Fase 4: Paula, il chip audio dell'Amiga (v0.1, 2026-12-26)

## Obiettivo
Un terzo chip nel cassettino: Paula (MOS 8364), il chip audio dell'Amiga 500 e 1200, scritto da zero dal comportamento
documentato (Amiga Hardware Reference Manual), con le stesse regole del SID e dell'AY: fedeltà prima di tutto, le
possibilità in più intorno al chip.

Paula è diverso dagli altri due: non ha oscillatori. Suona **campioni a 8 bit** che legge da sola dalla memoria
dell'Amiga (la "chip RAM"), ognuno alla sua velocità. Il suono dei MOD, di ProTracker, dei giochi Amiga.

## Il chip (comportamento documentato)
- 4 canali, ognuno legge parole di 16 bit (due campioni a 8 bit con segno) dalla chip RAM, da solo (DMA).
- Per canale (registri del chip, indirizzi veri): `AUDxLC` dove sta il campione, `AUDxLEN` quante parole (0 = 65536),
  `AUDxPER` il periodo (colpi di clock per campione), `AUDxVOL` il volume (0…64, lineare; il bit 6 vuol dire 64),
  `AUDxDAT` il dato (scritto a mano quando il DMA è spento). Canali a 0xA0, 0xB0, 0xC0, 0xD0.
- `DMACON` (0x96) accende e spegne il DMA di ogni canale (bit 15 = metti / togli; bit 9 il DMA generale).
- **Il giro**: quando il DMA parte, il chip si copia dove sta il campione e quanto è lungo e dà l'interruzione; da quel
  momento `AUDxLC` e `AUDxLEN` si possono riscrivere: valgono al giro dopo. Così si suona un campione dall'inizio e poi
  si ripete solo la parte del loop, come in ProTracker.
- Velocità di un campione: clock / periodo. Clock PAL 3.546.895 Hz, NTSC 3.579.545 Hz. Il DMA dà una parola per riga
  dello schermo: sotto un periodo di circa 113 il chip non va più veloce (circa 31 kHz).
- **Niente interpolazione**: ogni campione resta fermo finché arriva il prossimo (a gradini). Le copie del suono sopra
  la frequenza del campione restano: è la "sporcizia" bella dell'Amiga.
- Stereo fisso: canali 0 e 3 a sinistra, 1 e 2 a destra.
- `ADKCON` (0x9E), i modi "attach": un canale comanda il volume e/o il periodo del canale dopo, con i suoi dati
  (canale 0 → 1, 1 → 2, 2 → 3); il canale che comanda non suona.

## Intorno al chip: la scheda dell'Amiga
Come il condensatore del C64, i filtri stanno sulla scheda, non in Paula, ma fanno il suono dell'Amiga:
- **A500**: un passa-basso fisso a una via a 4,4 kHz (resistenza 360 Ω, condensatore 0,1 µF). Il suono morbido.
- **A1200**: lo stesso filtro a 34 kHz: quasi aperto, il suono brillante.
- **Il filtro LED**: un passa-basso a due vie (Butterworth, Sallen-Key) a 3,1 kHz, acceso e spento dal programma insieme
  alla luce dell'alimentazione. ProTracker lo comanda con l'effetto E0.
- Il passa-alto a 5 Hz all'uscita: lo fa il modulo Output della patchbay (come per il C64).
I valori sono quelli dei componenti dello schema (gli stessi che usano gli emulatori accurati).

## Le uscite in IMPLANT
- Voice N: il canale N (campione × volume), prima dei filtri della scheda, a gradini come esce. Osc N: il campione
  senza volume. Env N: il volume (0…1). Chip mix: sinistra e destra dopo i filtri della scheda, e la loro media.
- Tutte allineate, 16 campioni di ritardo come gli altri chip.

## Il player (consegna 2)
Paula non sa cosa sia una nota: come ProTracker, IMPLANT sceglie il periodo per la nota, fa partire il campione e
scrive il loop. Un inviluppo software di volume a 50 Hz (i "tick" dei tracker), come per l'AY.
I campioni:
- **Forme d'onda di fabbrica a 8 bit**, corte e in loop (quadre, dente di sega, triangolo, le forme dei chip-tune
  Amiga): IMPLANT suona subito, senza file.
- **I tuoi campioni**: un WAV caricato diventa 8 bit (con o senza dithering, a scelta), al massimo 128 KB come nel
  formato MOD, con inizio e lunghezza del loop.
- La memoria: 512 KB di chip RAM (A500) o 2 MB (A1200), come la macchina vera.

## Consegne
1. Il motore Paula con test e WAV (questa).
2. Il player: note → periodi, campioni di fabbrica, caricare WAV, loop, inviluppo, polifonia (MONO / LAYER / VOICE),
   i parametri del plugin.
3. La finestra: i quattro canali, lo schermo del campione, A500 / A1200, LED, il chip Paula a 48 piedini nel cassettino.

## Stato
- 2026-12-26, consegna 1 fatta: `src/chips/paula/PaulaChip.h/.cpp`, test `tests/PaulaTests.cpp` (velocità PAL e NTSC,
  gradini senza interpolazione a -30 dB, volume lineare e bit 6, stereo fisso, giro col loop e interruzioni, limite
  del DMA a 113, AUDxDAT a mano, DMA che si ferma, attach, filtri A500 / A1200 / LED come dallo schema, registri a
  byte, costo 5% di un core), WAV `test-wav/paula-*`: melodia sulla quadra, batteria a Do-1/2/3, un pezzetto alla
  ProTracker a 4 canali in tre versioni (A500, A1200, A500 col LED). Ascoltati da Franco: "va tutto bene".
- 2026-12-26, consegna 2 fatta (ascoltata da Franco: "Sound good"): il player. `src/chips/paula/PaulaBank` (1-8 Paula che leggono la stessa
  chip RAM, stereo, larghezza), `src/plugin/PaulaSamples` (forme di fabbrica a 8 bit: Square, Pulse 25%, Pulse 12%,
  Saw, Triangle, Sine, Organ, Hollow, Vox, Chip bass, Noise; WAV → 8 bit a 16574 Hz, al massimo, con o senza dithering,
  col loop del file), `src/plugin/PaulaPlayer` (note → periodi, campione dall'inizio e poi il loop come ProTracker,
  inviluppo software a 50/60 Hz, le note alte sulle forme di 16 e 8 campioni). Parametri: "chip" ora SID / AY / Paula;
  per canale `pa1_…pa4_` (on, wave, transpose, fine, volume 0-64, attack, decay, sustain 0-64, release, keys); per il
  chip `pa_model` (A500 / A1200), `pa_clock` (PAL / NTSC: anche i fotogrammi 50 / 60), `pa_led`, `pa_width`.
  Polifonia: MONO / LAYER / VOICE come per gli altri chip, in VOICE 4 voci per chip. Stereo nella patchbay: prese
  nuove Mix L, Mix R, Voice 4, Osc 4, Env 4 sul modulo Chip; Output Left ← Mix L, Right ← Mix R (con un cavo in Left,
  Right segue Left come prima). Test `tests/PaulaPlayerTests.cpp`, WAV `test-wav/paula-player-*`.
  Da sapere: un campione caricato sale al massimo di 11 semitoni sopra il Do centrale (il DMA si ferma al periodo
  113), come sull'Amiga. La finestra non comanda ancora Paula: arriva con la consegna 3 (lì "Load sample…").
- 2026-12-26, consegna 3 fatta e provata in Sol DAW (Fase 4 completa): la finestra. Col chip Paula nello zoccolo: quattro schede
  CHANNEL A-D (due per riga, scritte grandi): lo schermo della forma (di fabbrica a gradini, o il campione caricato
  col suo loop; un clic apre il menu delle forme, "Load sample…", "Load sample with dither…", "Clear the sample"; un
  WAV si può trascinare sopra), VOLUME / TUNE / FINE, fader ADSR, KEYS, l'inviluppo a gradini, il misuratore, LEFT /
  RIGHT. Il tasto destro sulla scheda ha tutto (anche acceso, KEYS, Reset, Skin, misura). Al posto del filtro del SID
  il pannello PAULA CHIP: LED FILTER con la luce POWER dell'Amiga (piena col filtro acceso, fioca senza), il filtro
  della scheda, WIDTH, la chip RAM usata (512 KB, A-D). Nella barra A500 / A1200 e PAL / NTSC; Authentic ADSR e Hard
  restart spenti. Lo schermo "4× PAULA A500 PAL 3546895 Hz" e A-D. Il cassettino: ZIF universale a 48 contatti,
  Paula "MOS 8364R7 PAULA" a 48 piedini; nella spugna Paula è acceso (POKEY spento, fase 5).
  Foto: `mockup/implant-paula.png`, `mockup/implant-paula-animation.png`.
