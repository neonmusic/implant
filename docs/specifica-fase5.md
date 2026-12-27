# IMPLANT — Il chip POKEY dell'Atari (v0.1, 2026-12-26)

## Obiettivo
Il quarto chip nel cassettino: POKEY (C012294), il chip audio dei computer Atari 400/800/XL/XE, del 5200, del 7800
(in alcune cartucce) e di tanti giochi da sala (Gauntlet, Marble Madness). Scritto da zero dal comportamento documentato,
con le stesse regole degli altri: fedeltà prima di tutto, le possibilità in più intorno al chip.

POKEY è il chip "sporco" della famiglia: quattro canali, ma niente forme d'onda belle. Ha **divisori** di frequenza e
**generatori di rumore** (contatori polinomiali) che "mascherano" l'uscita: da lì il ronzio metallico, i bassi a
"motore", le percussioni a rumore colorato tipiche dell'Atari. Gli accordi stonati (la scala di POKEY a 8 bit è
storta) fanno parte del suo carattere.

(Nella roadmap di `HANDOFF.md` POKEY veniva dopo Paula, dentro la Fase 4; qui la chiamo Fase 5 per semplicità.
Wave Lab e Bio Processing scalano di uno.)

## Il chip (comportamento documentato)
- Clock: NTSC 1.789.773 Hz (3,579545 MHz / 2), PAL 1.773.447 Hz.
- **4 canali**, ognuno con un divisore a 8 bit (`AUDF1-4`, registri 0, 2, 4, 6) e un controllo (`AUDC1-4`, registri
  1, 3, 5, 7): bit 0-3 volume (16 livelli), bit 4 "solo volume" (l'uscita è il volume fisso: i campioni scritti a
  mano), bit 5-7 la "distorsione".
- **Il clock dei canali**: 64 kHz (clock / 28) oppure 15 kHz (clock / 114, `AUDCTL` bit 0); i canali 1 e 3 anche
  direttamente a 1,79 MHz (`AUDCTL` bit 6 e 5).
  - A 64 o 15 kHz il divisore conta `AUDF + 1` colpi; a 1,79 MHz `AUDF + 4` (il ritardo del chip).
  - **16 bit**: i canali 1+2 (`AUDCTL` bit 4) o 3+4 (bit 3) si uniscono: il primo fa le cifre basse, il secondo le
    alte e suona. `AUDF + 1` colpi, a 1,79 MHz `AUDF + 7`. Così i bassi e le note intonate.
  - Un nuovo `AUDF` conta dal prossimo giro del divisore, non subito.
- **I contatori polinomiali** (avanzano a ogni colpo del clock, sempre, senza fermarsi): 4 bit (giro di 15), 5 bit
  (31), 17 bit (131071), che `AUDCTL` bit 7 accorcia a 9 bit (511). Il 4 bit dà 000011101100101, la sequenza
  registrata su un chip vero.
- **Il giro del divisore di un canale**: se la distorsione non salta il 5 bit (bit 7 = 0), il giro conta solo quando il
  5 bit dà 1. Poi l'uscita: bit 5 = 1 si capovolge (tono puro), altrimenti prende il bit del 4 bit (bit 6 = 1) o del
  17/9 bit (bit 6 = 0). Le otto distorsioni (bit 7-5): 0 5+17, 1 5 puro, 2 5+4, 3 5 puro, 4 17, 5 puro, 6 4, 7 puro.
  Poiché il rumore viene "letto" al ritmo del canale, cambiando l'altezza il rumore cambia colore e diventa ronzio.
- **Il filtro passa-alto** (`AUDCTL` bit 2: canale 1 da 3; bit 1: canale 2 da 4): un flip-flop che ricorda l'uscita del
  canale 1 ogni volta che il canale 3 fa un giro; il canale 1 suona solo dove la sua uscita è diversa da quella
  ricordata (XOR). Due frequenze vicine: il suono "phaser" dei pad Atari.
- `STIMER` (registro 9): fa ripartire insieme i quattro divisori (le fasi si allineano). `SKCTL` (registro 15): con i
  bit 0-1 a zero il chip è fermo (all'accensione); IMPLANT lo accende come il sistema operativo dell'Atari.
  `RANDOM` (lettura del registro 10): 8 bit del 17/9 bit.
- **L'uscita**: ogni canale è una corrente (0 o il suo volume); le quattro correnti si sommano sul piedino, che non è
  lineare: i canali forti insieme si "schiacciano". Nessun documento dà la curva misurata; IMPLANT usa una saturazione
  morbida, `y = s / (s + 60)` normalizzata (s = somma dei volumi, 0…60): un canale a 15 fa 0,4, i quattro a 15 fanno 1
  (2,5 volte uno, invece di 4). **Scelta a orecchio**, come i "limiti" del 6581: da rivedere se si trova una misura.
- L'uscita è solo positiva (una corrente): la continua resta, come sul piedino; la toglie il modulo Output.

Non c'è: la porta seriale e il "two-tone" (servono a registrare su cassetta, sul suono non arrivano), le tastiere e
i potenziometri (POKEY li legge, ma non suonano).

## Le uscite in IMPLANT
- Voice N: il canale N come esce (volume / 15 quando suona, 0 quando tace). Osc N: lo stesso, a ±1, senza volume.
  Env N: il volume (0…1). Chip mix: la somma dopo la saturazione (0…1).
- Tutte allineate, 16 campioni di ritardo come gli altri chip.

## Intorno al chip (consegna 2: il player)
- POKEY non ha inviluppi: come i programmi musicali dell'Atari (RMT, Raster Music Tracker), IMPLANT cambia il volume
  a ogni fotogramma (50 Hz PAL, 60 NTSC) con un inviluppo software; i trucchi da player valgono anche qui.
- Quante voci per chip: **lo sceglie chi suona dal pannello** (Franco, 2026-12-26), il LAYOUT: 4 × 8 bit, 2 × 16 bit,
  16 bit + 2 × 8 bit (di serie: la voce 1 intonata), 2 × 8 bit + filtro.
- La patchbay, la polifonia (MONO / LAYER / VOICE), le skin: le stesse.

## Consegne
1. Il motore POKEY con test e WAV (questa).
2. Il player: note → divisori, distorsioni, 8/16 bit, filtro, inviluppo software, polifonia, i parametri del plugin.
3. La finestra: i quattro canali, il pannello POKEY CHIP, il chip a 40 piedini "C012294" nel cassettino.

## Stato
- 2026-12-26, consegna 1 fatta e committata (6520405, Franco: "Sì, committa"): `src/chips/pokey/PokeyChip.h/.cpp` (RetroChip, `renderInternal` con 4 voci
  `QuadInternal` come Paula), test `tests/PokeyTests.cpp`: i quattro contatori polinomiali (giro più lungo; il 4 bit dà
  la sequenza registrata sul chip vero), frequenze a 64 kHz, 15 kHz, 1,79 MHz e 16 bit (NTSC e PAL, entro l'1%), uscita
  solo positiva, solo volume, piedino, distorsioni (il 5 bit lascia passare 15 giri su 31; rumore a 17 e 9 bit), filtro
  passa-alto, STIMER, SKCTL, RANDOM. WAV `test-wav/pokey-0*.wav`, tutti insieme `pokey-all.wav`.
  - Scelte tecniche: il chip va un colpo di clock alla volta (1,79 MHz), ma salta in un colpo solo i colpi dove nessun
    canale fa il giro (`quietTicks` / `skip`): un test confronta campione per campione col chip colpo per colpo
    (identico). I contatori polinomiali sono tabelle di bit calcolate una volta. Costo: 5,2% di un core per chip
    (buona parte è il filtro anti-sporco, che nei banchi si fa una volta sola).
  - Il 4 e il 5 bit saltano lo stato "tutti 1" (7 uni su 15, 15 su 31): per questo la distorsione $2 passa 15 giri su 31.
  - A 64 e 15 kHz i giri sono multipli di 28 o 114, che hanno il 7 in comune col giro del 9 bit (511 = 7 × 73): il
    rumore a 9 bit lì suona "intonato". È il comportamento del chip, non un errore.
  - STIMER rimette le uscite a 0 e il filtro "spento"; il ritardo di circa 4 colpi del chip vero non c'è.
- 2026-12-26, consegna 2 fatta: il player.
  - `src/chips/pokey/PokeyBank` (1-8 POKEY sommati; `setRouting`: le uscite Voice N sono le voci del player, non i
    canali: con i 16 bit la voce esce dal secondo canale della coppia, col filtro i canali del ritmo non sono voci).
  - `src/plugin/PokeyPlayer` (note → registri, inviluppo software a 50/60 Hz, trucchi da player compreso il colpo di
    rumore, i quattro LAYOUT).
  - Parametri: "chip" ha ora quattro scelte (SID, AY, Paula, POKEY: lo stato salva il valore vero, i progetti vecchi
    non cambiano); per voce `pk1_…` (on, distortion, transpose, fine, volume 0-15, attack, decay, sustain 0-15,
    release, keys e i trucchi); per il chip `pk_layout`, `pk_clock` (PAL/NTSC), `pk_base` (64/15 kHz per le voci a
    8 bit), `pk_poly9`, `pk_filter_shift` (-16…+16, di serie +1).
  - Le distorsioni, coi nomi semplici: Pure ($A), Buzz ($C, il 4 bit), Gritty ($2, il 5 bit sul tono), Rough ($4),
    Noise ($8, il 17 bit), Crackle ($0, 5 + 17).
  - **Le note intonate**: il player sceglie il divisore la cui sequenza suona più vicina alla nota. Pure: il tono.
    Buzz: il giro del 4 bit (15 giri del divisore, meno se il periodo ha un 3 o un 5 in comune col 15: il player lo
    sa), quasi 4 ottave sotto: così il basso Buzz è intonato (le tabelle "distorsione C" dei musicisti Atari). Gritty:
    62 giri. I rumori: il divisore della nota dà il colore. A 8 bit si provano tutti i 256 divisori; a 16 bit quelli
    vicini. Misure: 16 bit Pure al massimo 1,7 cent, Buzz 4 cent; 8 bit Pure (la scala storta) 17 cent sulle note
    48-84, Buzz 27 cent sulle note 28-52.
  - Il filtro: le voci 1 e 2 (canali 1 e 2) col passa-alto; i canali 3 e 4 sulla stessa nota spostata di FILTER SHIFT
    divisori, volume zero. Spostamento 0 = silenzio (è il chip).
  - Il processore: le voci per chip seguono il layout (cambiarlo chiude le note, come cambiare modo); i posti di VOICE
    a gruppi di voci per chip. Test `tests/PokeyPlayerTests.cpp`, WAV `test-wav/pokey-player-*` (tutti:
    `pokey-player-all.wav`).
  - (Fino alla consegna 3 la finestra non mostrava POKEY.)
- 2026-12-26, consegna 3 fatta: la finestra e i preset.
  - Il cassettino: POKEY è un chip vero nella spugna ("C012294B-01 POKEY", 40 piedini, "ATARI 8246 USA"), nel menu
    del cassettino e trascinabile; seduto mette "chip" su POKEY.
  - Quattro schede VOICE 1-4 come Paula (`PokeyVoice` in `ui/Sections`): lo schermo disegna la sequenza che esce dal
    canale con la distorsione scelta (dai contatori del chip: Pure, il 4 bit, il 5 bit...), un clic apre il menu delle
    distorsioni (con cosa fanno); in alto a destra quali canali usa la voce nel layout ("CH 1+2 16-BIT", "CH 1 FILTER
    BY 3"); una voce che il layout non usa si spegne a vista ("NOT USED BY THIS LAYOUT"), i comandi restano.
  - Il pannello POKEY CHIP (`PokeyPanel`): i quattro tasti del LAYOUT, la mappa dei canali (V1, LOW, CLK), 9-BIT NOISE,
    SHIFT del filtro (acceso solo col layout del filtro). Tasto destro: tutto, con cosa fa ogni layout.
  - Nella barra in alto i due tasti del modello diventano 64 KHZ / 15 KHZ (POKEY ha un modello solo), PAL / NTSC il
    clock dell'Atari; Authentic ADSR e Hard restart spenti. Lo schermo: "4× POKEY C012294 PAL 1773447 Hz" e le voci
    del layout. La pagina PLAYER ha le quattro voci di POKEY (vibrato, slide, time, noise, ARP).
  - **40 preset di POKEY** (sei categorie) in `FactoryPresets.cpp` (costruttore `Pk`), e Generate per POKEY. I preset
    di fabbrica sono ora 160, i programmi della DAW 161. Da ascoltare: `test-wav/presets-pokey-all.wav`.
  - Foto: `mockup/implant-pokey.png`, `implant-pokey-filter.png`, `implant-player-pokey.png`.
  - **POKEY completo** (motore, player, finestra, preset). Franco ha detto di committare (2026-12-26).
