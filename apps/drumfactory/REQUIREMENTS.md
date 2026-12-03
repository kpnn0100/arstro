# Drum Factory — requirements (intent)

**Status: built as a plugin and as a Solaris instrument (2026-12-02); no application of its own yet.** Ids are stable: never renumbered, never reused.

**The brief** (user, 2026-12-02): *"now come to next plugin 'Drum factory' where user can draw their own sample or
edit existing sample — need some basic preset for all kind of kick so that user can modify from that — the goal of
this is for user making their own sample that fit project and play the sample at correct tone — the wave should have
guide for standard note so that user know what note they are drawing — this plugin will follow arstro theme design —
make me some prototype designs on local host first."*

## F-PROTO — prototypes before anything else — 🚧 direction chosen (B, F-PROTO-3); the build not started

- **F-PROTO-1** Before any engine or plugin code: interactive prototype designs, served on this machine only
  (`prototypes/`, `python3 -m http.server` on 127.0.0.1 — never published), in the Arstro look (the suite's dark
  surfaces, hairline borders, Roboto, one accent). The user picks a direction; that choice amends this file.
- **F-PROTO-2** A prototype must let the brief be FELT, not read: a kick is drawn or edited, heard, and played at
  other notes; the note guide is on the wave. What a prototype does in the browser is a sketch of behaviour, not the
  engine: the sound of the plugin will be the DSP library's (Solaris law 1).

- **F-PROTO-3 The direction is B, Draw — with three additions** (user, 2026-12-02, on the prototypes: *"Draw seem to
  work but need to have option to draw from scratch and user can modify the tone curve, so that bad drawing got a way
  to fix to snap to the tone, also fadeout mechanic for user"*). **Answers open question 1:** the wave is drawn; the
  curve is how a drawing is REPAIRED, not how a kick is first made. Shown in prototype B:
  (a) **From scratch**: New blank gives silence to draw into, with a GUIDE NOTE — a line every cycle of that note — to
  draw against.
  (b) **The tone curve**: under the wave, the note of every cycle that was drawn, on a lane with a line a note; a
  cycle dragged (or many swept across) is put on a note line and the wave is RE-TIMED to match — each cycle
  resampled to its note's length; Snap all to notes, Even out (a shaky curve steadied), Tail to one note (the kick's
  body held on its root). A drawing 48 cents off came out within 1 cent of its lines.
  (c) **Fade out**: a stretch dragged across dies away along a chosen curve (smooth, linear, fast, slow); kept apart
  from the samples, so it can be changed or removed.
  The root a key plays from is the note the drawn wave's last cycles are on.

## F-CORE — what the plugin is for — ✅ BUILT (DSP REQ-drumfactory-1…6; Solaris R-INST-15, R-UI-24, R-VST-11)

- **F-CORE-1 Make a drum sample** by drawing it or by editing one that exists (a preset, later a file).
- **F-CORE-2 Know the note being drawn**: the wave carries a guide to the standard notes — which note each cycle is,
  and where the pitch is against the note lines.
- **F-CORE-3 Play it at the correct tone**: the sample has a root note; a key plays it transposed from that root, so
  a kick drawn to end on F sits on F and follows the song's key.
- **F-CORE-4 Start from a kick**: presets for every kind of kick (long 808, punchy house, short trap, techno, hard,
  sub drop, snappy, soft …), each a starting point to modify. **AMENDED (user, 2026-12-03: "add a lot more base preset, more like punchy kick, dubstep kick, hi hat, snare, need at least 100 kind of wave"): 157 recipes in nine kinds — Kick, 808, Snare, Clap, Hat, Cymbal, Tom, Perc, FX (DSP REQ-drumfactory-7); the list shows one kind at a time, stepped and scrolled (Solaris R-UI-27).**
- **F-CORE-5 Arstro's design**, and one instrument in three places as Pulsar is: a VST3 plugin, an application, an
  instrument in Solaris. (**AMENDED (user, 2026-12-02: "make the plugin for me name Drum Factory by arstro … add
  pulsar and drum factory to solaris"):** built as the plugin "Drum Factory by arstro" and as Solaris's instrument;
  the application is not built yet.)
- **F-CORE-6 The view** (user, 2026-12-02): Ctrl+wheel zooms at the pointer, Ctrl+drag drags the position — in the
  face and in the prototype.

## Open questions the prototypes exist to answer

1. ~~Drawn, shaped by curves, or both?~~ — answered by F-PROTO-3: drawn, and repaired by its tone curve.
2. One sound at a time, or a kit of pads? — **built as one sound** (the chosen prototype B is one); a kit is not built.
3. What "edit existing sample" must mean first? — a kick preset or a drawn wave, in the face; an audio file can be given
   in Solaris (`set <dv>.sample=<file>`) and then edited in the face; the face itself has no file picker yet.
