# Pulsar — Progress Ledger

The only authority on status. Legend: `[ ]` not started · `[~]` in progress · `[x]` done + verified · `[!]` done but
UNVERIFIED.

*Last updated: 2026-12-02 — the remake: engine, window, shell, on the DSP library's `pulsar`.*

## NEXT

- `[!]` **The compact layout on its screen** (P-UI-10, built 2026-12-03): run `pulsar --layout compact` on the real
  touch panel with a MIDI keyboard. Open, the user's to say: the panel's size, an on-screen keyboard for names, an LFO
  curve on the small screen, Compact in the plugin / Solaris.
- `[ ]` **The presets by ear.** Put the ten in the Sound Lab (the sound-design skill) and keep, fix or drop each on
  the approver's verdict. Nothing here has been heard by them.
- `[!]` **The live window** (P-UI, DP-CLI-1): run `build/apps/solaris/instrument/pulsar/app/pulsar` on a display — the sound through the
  sound server, the latency of a key, a MIDI keyboard, resizing. Compiled and tested headless only.
- `[!]` **The plugin in a host** (Solaris R-VST-9): `vst3_editorhost build/vst3/ArstroPulsar.vst3`, then a
  third-party DAW.
- `[ ]` What the voice lacks for "most cases" (REQUIREMENTS, last section) — each a DSP-library task first: a second
  LFO and a modulation matrix are the two a sound designer will ask for first.

## Done

- `[x]` 2026-12-03 **the compact layout** (P-UI-10) — the user's pick: B "Perform" with no piano. A gear's sheet
  (Layout — Full · Compact, the tempo), remembered per machine; 800 × 480: PLAY (pad + eight knobs), EDIT (eight tabs,
  forty groups, every parameter), a full-screen preset browser with Save / Save As New. Four tests, four mutants.

- `[x]` 2026-12-02 **sixth pass** — a preset browser with category folders (P-UI-6); sixty-two presets in ten genre
  folders, thirty-two new: wobble and growl basses built on the LFOs, the envelopes and the matrix (DS Wobble Bass,
  Wobble Triplet, Slow Wub, Yoi Growl, Talking Growl, Reese Growl, Machine Gun, Screech, Metal Bass, Sub Drop), and
  House, Drum & Bass, Trance, Lo-fi, Hardstyle, Synthwave, more Trap. All load, sound, stay under full scale; NONE
  heard by the approver.

- `[x]` 2026-12-02 **fifth pass** — the Festival neon board element by element (Solaris R-UI-23): the preset and the
  level in the face's header, no title strip, two wheels and the keybed under it; an LFO curve drawn by hand
  (`custom`); an Env or LFO TAB dragged onto a knob. Keys: − / = tempo, Z / X octave, , / . presets.

- `[x]` 2026-12-02 **fourth pass** — the mock-up's Main page as a fixed design (the window is not resizable), Env 1…3
  and LFO 1…3 in tabbed modules, modulation by dragging a badge onto a knob, minimal tabs (Solaris R-UI-22; DSP
  REQ-pulsar-9). `pulsar shot --page 0…3`: Main, Voice, Matrix, FX.

- `[x]` 2026-12-02 **the look** — of the five in [`face-options.html`](face-options.html) the user chose E, festival
  neon: the face (Solaris R-UI-21) and the deck (`PulsarApp::deck`) wear it. Thirty presets (ten more: FB Neon Chords,
  FB Kawaii Pluck, FB Soft Keys, FB Riser, FB Drop Bass, MD Scream Lead, MD Deep Sub, MD Glass Arp, MD Swell Pad, MD
  Stab Chords).

- `[x]` 2026-12-02 **second pass** — the engine's device grew (a wavetable layer, thirteen effects, LFO 2 / 3, four
  macros, an eight-slot matrix: 161 parameters); the face is five pages that fit the window; twenty presets;
  `pulsar shot --page 0…4`. `pulsar_engine` 5 of 5 (every preset under full scale), `pulsar_app` 5 of 5.

- `[x]` 2026-12-02 **P-CORE, P-ENG, P-UI, P-CLI** — `pulsar_engine` 5 of 5, `pulsar_app` 5 of 5; frames looked at.

## Decisions log (newest first)

- **2026-12-02** — the old mock-up (three oscillator panels, a modulation bus, no sound) was removed rather than
  migrated: none of it drew the registry, and keeping two faces for one instrument is how they drift. Its history is
  in git (`af95c65` and before).
- **2026-12-02** — MIDI notes go straight to the engine from their own thread, so a keyboard is not a frame late; the
  keybed on screen therefore does not light for them. A lit key for MIDI needs the engine to publish held notes.
- **2026-12-02** — no `Command` / `Event` grammar for the standalone: its instrument already has one, Solaris's.
