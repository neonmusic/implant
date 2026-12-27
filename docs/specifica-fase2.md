# IMPLANT — Fase 2: la polifonia (v0.1, 2026-12-26)

## Scelte di Franco
- Tre modi, scelti in alto: **MONO**, **LAYER** (di serie), **VOICE**.
  - MONO: una nota alla volta sul primo chip, le tre voci a strati (come la Fase 1).
  - LAYER: ogni nota prende un chip intero con le tre voci a strati (4 chip = 4 note).
  - VOICE: ogni nota prende una voce (4 chip = 12 note), con le impostazioni della sua colonna (Voice 1, 2, 3);
    si usano solo le voci accese che seguono la tastiera.
- Da 1 a 8 chip (4 di serie), tutti dello stesso modello e clock, ognuno col suo filtro interno.

## Come funziona
- `SidBank`: i chip sommano il loro suono a velocità interna, il filtro anti-sporco si fa una volta sola. Uscite per la
  patchbay: Voice N e Osc N la somma dei chip, Env N il più alto, Chip mix la somma (× 0,5 in LAYER e VOICE, per
  margine). Costo misurato: 1 chip 4,7%, 4 chip 9,9%, 8 chip 16,7% di un core.
- Le note: al posto libero da più tempo (le code del release finiscono in pace); tutti occupati: si ruba il più
  vecchio; la stessa nota ancora suonata riparte nello stesso posto; cambiare modo o chip chiude tutte le note.
- La patchbay resta una sola: Keys dà il gate (un tasto giù), l'ultima nota e la sua velocity.
- Nella finestra: MONO / LAYER / VOICE e "4 CHIPS" (menu da 1 a 8) nella barra in alto; lo schermo dice "4× SID".

## Da fare dopo
- Il cassettino con più zoccoli (oggi mostra un chip; lo schermo dice quanti sono).
- Un chip fermo (nessuna nota, inviluppi a zero) si potrebbe saltare per risparmiare.
- Accordi forti in LAYER/VOICE fanno lavorare Safe Output: abbassare Output Level se si sente.
