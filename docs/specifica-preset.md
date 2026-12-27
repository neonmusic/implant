# IMPLANT — I preset (v0.1, 2026-12-26)

## Scelte di Franco
- **Circa 120 di fabbrica**: 40 per chip (SID, AY, Paula), in sei categorie: Lead, Bass, Pad, Keys & Plucks, Drums, FX.
- **Menu e frecce**: clic sul riquadro della patch in alto → chip → categoria → preset; ◀ ▶ accanto per provarli
  uno dopo l'altro. Tutto anche nel tasto destro, ovunque (sottomenu "Presets").
- **Salvare i propri** ("Mine"), **Generate**, e i preset nella **lista dei programmi della DAW**.
- I preset di fabbrica stanno dentro il plugin (scritti nel codice): funzionano in ogni DAW, senza file in giro.
  Quelli salvati da chi suona stanno in una cartella dell'utente, comune a tutte le DAW di quel computer; per
  portarli su un altro computer c'è Export / Import (un file `.implant`). Il progetto della DAW salva comunque tutto
  il suono dentro di sé, campioni di Paula compresi.

## Cosa c'è in un preset
- Il chip nel cassettino, tutte le sue manopole, come suonano le note (MONO / LAYER / VOICE, quanti chip), le manopole
  della patchbay e i suoi cavi; per Paula anche i campioni dei canali.
- Solo le manopole diverse da Init: le altre tornano come in Init. Quindi un preset è sempre il suono intero.
- Non tocca (sono di chi suona, non del suono): Safe Output, il pitch bend, **Hard restart** (cambia il ritardo che
  la DAW compensa), la skin, la misura della finestra. "Reset everything to Init" invece rimette anche quelle.

## Dove stanno le cose
- `src/plugin/ImplantPresets.h/.cpp`: il preset (valori veri, non 0…1: 3 st, 400 ms, la scelta numero 2), i file
  (XML `ImplantPreset`, con `Values`, `Cables`, `PaulaSamples` in base64), la cartella
  (`~/.config/IMPLANT/Presets`, su Windows `AppData\Roaming\IMPLANT\Presets`), Init per chip.
- `src/plugin/FactoryPresets.cpp`: i 120 e Generate.
  - Un "costruttore" per chip (`Sid`, `Ay`, `Pa`) parte da Init con tutte le voci spente e accende quello che serve.
    Tempi del SID come i suoi 16 gradini, quelli di AY e Paula in ms.
  - Intorno al chip: `envFilter` (filtro della patchbay aperto dal suo inviluppo: VCA Out → Output Left),
    `lfoFilter` (LFO → cutoff del filtro della patchbay), `tremolo` (Chip mix → VCA, LFO → CV), `level` (Output).
  - Una voce del SID spenta gira lo stesso: è la sorgente di sync e ring (`source`).
  - **I campioni di Paula di fabbrica non sono file: si sintetizzano nel codice** a 16574 Hz (la velocità di
    Paula) e diventano 8 bit come un WAV caricato. Archi, coro "ah", pad caldo (additivi, in loop: 25340 campioni =
    400 periodi esatti del Do centrale, così il loop gira senza scatti); piano, chitarra pizzicata, marimba,
    campana FM, orchestra hit, cassa, rullante, hi-hat chiuso e aperto, battimani, tom. Ognuno si sintetizza una
    volta sola. Un suono già a 16574 Hz non passa dal ricampionamento (`PaulaSamples::convert`).
  - Preparare tutti i 120 costa 172 ms la prima volta che servono (all'apertura del plugin: la DAW chiede la lista).
- `ImplantProcessor`: `applyPreset` (dal thread della finestra: manopole con gesture, cavi, campioni), `capturePreset`,
  `presetEdited` (l'asterisco), lo stato del progetto ricorda il preset caricato (figlio `ImplantPreset`).
  Programmi della DAW: 0 = Init (del chip di adesso), poi i 120. Se la DAW chiede il programma che c'è già non si
  tocca niente (alcune DAW lo fanno riaprendo un progetto). Un cambio di programma che arriva fuori dal thread della
  finestra aspetta un `AsyncUpdater`.
- `ImplantEditor`: il riquadro della patch (sopra chip · categoria, sotto il nome con `*` se toccato), ◀ ▶, il dado
  di Generate (stessa categoria del preset di adesso, o una a caso); i menu, Save (nome e categoria; stesso nome:
  chiede se rimpiazzare), Export, Import (fra i miei con un nome libero), Delete one of mine (nel cestino),
  Show my presets folder.

## Generate
- Per il chip nel cassettino e una categoria (o a caso). Misure per categoria (attack, decay, sustain, release),
  forme, intervalli musicali fra le voci (unisono, ottava, quinta, dodicesima), filtro a volte; per il SID a volte
  sync o ring, per l'AY il buzz, per Paula A1200 e filtro LED. Un nome di due parole ("Neon Ghost").

## Controlli (tests/PresetTests.cpp, tools/HostCheck.cpp)
- 120, 40 per chip, ogni categoria almeno 6, nomi diversi; ogni manopola esiste ed è nei limiti; i cavi si attaccano.
- Ognuno suona: RMS sopra 0,01 (i colpi di batteria: picco sopra 0,12) e nessun picco oltre 0,95 (Safe Output non
  deve lavorare). I livelli finiscono in `test-wav/preset-levels.txt`.
- Applicato: niente asterisco; una manopola o un cavo toccati: asterisco.
- Salvato in un file e ricaricato in un altro plugin: manopole, cavi e campione di Paula identici; lo stato del
  progetto ricorda il preset.
- La DAW vede 121 programmi e ne applica uno (anche dal VST3 installato, con HostCheck).
- Generate: 60 suoni a caso, tutti nei limiti, tutti suonano.
- Da ascoltare: `test-wav/preset-<chip>-<categoria>.wav` e `presets-<chip>-all.wav` (tutti, nell'ordine del menu).

## Limiti di oggi (per dopo)
- I "trucchi da player" (vibrato, PWM, arpeggi, slide, glide, colpo di rumore, filter sweep) ora ci sono e i preset li
  usano: `docs/specifica-trucchi.md`. Restano da fare, se Franco li vuole, le tabelle di forme d'onda per fotogramma.
- Il volume dei tre chip è quello vero: l'AY è più piano di SID e Paula (circa 6 dB); i preset non lo alzano.
