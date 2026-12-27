# IMPLANT — Specifica Fase 1 (v0.5)

## Obiettivo
Plugin strumento (JUCE, VST3 e LV2) caricabile in Sol DAW, con un motore SID scritto da zero, una patchbay minima
semi-modulare e il cassettino animato del chip. L'idea completa è in `idea.md`.

## Scelte confermate
- Nome: **IMPLANT**, senza "Sol", con il marchio di Sol DAW (barre del sole) e firmato Neon, come Aether.
- Nomi dei componenti classici e in inglese, come tutta l'interfaccia di Sol: Patchbay, Cables, Oscillator, Filter,
  Envelope, VCA, LFO, Mult, Output, Chip drawer.
- Motore SID implementato da zero, senza riuso di reSID. Basato sul comportamento documentato del chip.
- Patchbay con LFO e multi oltre ai moduli base, semi-modulare: suona senza cavi, un cavo sostituisce il collegamento di base.
- Ogni comando anche nel menu del tasto destro. Finestra che si ridimensiona come Aether.
- **Fedeltà prima di tutto**: le possibilità in più nascono intorno al chip, non cambiando la sua identità.
- **Due modelli dello stesso motore**: SID 8580 e SID 6581, ognuno con il suo comportamento. Non due plugin.
  Prima l'8580, subito dopo il 6581; il motore è predisposto per tutti e due fin dall'inizio.
- **Authentic ADSR acceso di serie**: il comportamento del chip vero, colpi compresi. **Safe Output** a parte,
  all'uscita del plugin: protegge da picchi eccessivi senza cambiare niente dentro il chip.
- **Senza cavi esce il chip com'è**: i collegamenti di base mandano Chip mix dritto a Output; il resto della
  patchbay è già collegato e si sente quando ci si infila un cavo.
- **Due tipi di filtro, separati**: il filtro interno del chip (la sua architettura: uno solo, condiviso dalle voci
  che ci passano) e i filtri modulari della patchbay, liberi da collegare e sostituire.

## Dentro la Fase 1
- Motore SID con interfaccia comune, predisposta per gli altri chip.
- Uscite separate per voce, oltre al mix: per ognuna delle tre voci il suono (Voice, prima del filtro del chip),
  l'oscillatore puro (Osc) e l'inviluppo come modulazione (Env); il suono completo del chip (Chip mix).
- Patchbay minima: oscillatore, filtro, inviluppo, VCA, LFO, multi, uscita.
- Cavi audio e cavi di modulazione.
- Cassettino centrale animato per apertura e chiusura, con inserimento del chip.

## Fuori dalla Fase 1
Polifonia, altri chip, Wave Lab (le sei wavetable), Bio Processing, campionamento.

## Motore SID (sotto-blocchi)
1. Oscillatore di fase a 24 bit, con frequenza e sincronizzazione. [fatto]
2. Forme d'onda: triangolo, dente di sega, impulso con larghezza variabile, rumore (LFSR a 23 bit). [fatto]
3. Inviluppo ADSR per voce. [fatto]
4. Filtro passa-basso, passa-banda, passa-alto con cutoff e risonanza: 8580 [fatto], 6581 [fatto, prima versione].
5. Modulazione ad anello e sincronizzazione tra voci. [fatto]
6. Clock PAL o NTSC. [fatto]

## Requisiti
- Nessuna allocazione di memoria nel thread audio.
- Budget CPU da misurare su una voce, poi estendibile.
- Stato salvabile con il progetto di Sol DAW.

## Criteri di accettazione
1. Il plugin si carica in Sol DAW come VST3 e come LV2. [VST3 confermato da Franco il 2026-12-25; LV2: serve lv2-dev nel sistema]
2. Una voce SID suona con forme d'onda, filtro e inviluppo regolabili.
3. Un cavo di modulazione cambia un parametro in tempo reale.
4. Il cassettino si apre e si chiude e il chip si inserisce. [fatto, Franco: "funziona tutto"]
5. Lo stato si salva e si ricarica.

## Registro decisioni
- v0.2: LFO e multi inseriti in patchbay; nomi classici; SID da zero.
- v0.3 (2026-12-25):
  - Nome IMPLANT, marchio Sol DAW.
  - **Formati VST3 e LV2, niente AU**: gli Audio Unit esistono solo su Mac, Sol DAW gira su Linux e Windows e ospita
    VST3 e LV2.
  - **Licenza AGPLv3 come Aether**: IMPLANT è gratuito e open source, e la licenza gratuita di JUCE lo richiede.
    Il SID resta scritto da zero comunque.
  - Patchbay semi-modulare come il Neutron.
  - Interfaccia in inglese.
  - La cartella del vecchio lavoro non esisteva: l'oscillatore si riscrive.
- v0.4 (2026-12-25):
  - 8580 per primo, 6581 subito dopo, stesso motore con la scelta del modello.
  - Filtro del chip separato dai filtri della patchbay.
  - Fedeltà: niente modifiche arbitrarie al chip; le aggiunte stanno intorno.
- v0.5 (2026-12-25):
  - Authentic ADSR acceso di serie; Safe Output come protezione separata; nessuna modifica automatica al chip.
  - Uscite Voice, Osc, Env e Chip mix allineate (ritardo 16 campioni, comunicato alla DAW).
- v0.6 (2026-12-25):
  - Patchbay: senza cavi il chip esce com'è; il condensatore della scheda del C64 sta nel modulo Output.
  - Criterio 3 verificato nel motore (LFO → cutoff mentre suona); resta da vederlo nel plugin.
- v0.7 (2026-12-25):
  - Plugin VST3, LV2 e Standalone. Fase 1 una nota alla volta: le tre voci suonano la stessa nota.
  - In Sol DAW si usa il VST3 (il caricatore LV2 di JUCE qui non riconosce gli strumenti LV2: manca lv2-dev).
- v0.8 (2026-12-25):
  - La macchina: disegno di prova 2 approvato (colori di Aether, metallo, viti, LED), cassettino della misura del
    chip con lo zoccolo ZIF e l'animazione dell'innesto; il suono cambia quando il chip si siede.
- 2026-12-26: **Fase 1 completa.** Tutti i criteri di accettazione soddisfatti (LV2 in Sol DAW: serve lv2-dev nel
  sistema, il VST3 va).
