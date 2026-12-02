# Pulsar — Progress Ledger

The only authority on status. Legend: `[ ]` not started · `[~]` in progress · `[x]` done + verified · `[!]` done but
UNVERIFIED.

*Last updated: 2026-12-02 — the remake: engine, window, shell, on the DSP library's `pulsar`.*

## NEXT

- `[~]` **The look** — five options drawn in [`face-options.html`](face-options.html) (open it in a browser; no
  network needed): A Arstro, B wavetable modern, C vintage hardware (today's), D studio light, E festival neon.
  WAITING on the user's choice, then restyle the skin (Solaris R-UI-19 / R-UI-20).

- `[ ]` **The presets by ear.** Put the ten in the Sound Lab (the sound-design skill) and keep, fix or drop each on
  the approver's verdict. Nothing here has been heard by them.
- `[!]` **The live window** (P-UI, DP-CLI-1): run `build/apps/pulsar/pulsar` on a display — the sound through the
  sound server, the latency of a key, a MIDI keyboard, resizing. Compiled and tested headless only.
- `[!]` **The plugin in a host** (Solaris R-VST-9): `vst3_editorhost build/vst3/ArstroPulsar.vst3`, then a
  third-party DAW.
- `[ ]` What the voice lacks for "most cases" (REQUIREMENTS, last section) — each a DSP-library task first: a second
  LFO and a modulation matrix are the two a sound designer will ask for first.

## Done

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
