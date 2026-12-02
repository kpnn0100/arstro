# Drum Factory — requirements (intent)

**Status: rung 0 — a brief and prototype designs. Nothing is built.** Ids are stable: never renumbered, never reused.

**The brief** (user, 2026-12-02): *"now come to next plugin 'Drum factory' where user can draw their own sample or
edit existing sample — need some basic preset for all kind of kick so that user can modify from that — the goal of
this is for user making their own sample that fit project and play the sample at correct tone — the wave should have
guide for standard note so that user know what note they are drawing — this plugin will follow arstro theme design —
make me some prototype designs on local host first."*

## F-PROTO — prototypes before anything else — 🚧 SHOWN, awaiting the user's choice

- **F-PROTO-1** Before any engine or plugin code: interactive prototype designs, served on this machine only
  (`prototypes/`, `python3 -m http.server` on 127.0.0.1 — never published), in the Arstro look (the suite's dark
  surfaces, hairline borders, Roboto, one accent). The user picks a direction; that choice amends this file.
- **F-PROTO-2** A prototype must let the brief be FELT, not read: a kick is drawn or edited, heard, and played at
  other notes; the note guide is on the wave. What a prototype does in the browser is a sketch of behaviour, not the
  engine: the sound of the plugin will be the DSP library's (Solaris law 1).

## F-CORE — what the plugin is for (from the brief; to be detailed after the choice)

- **F-CORE-1 Make a drum sample** by drawing it or by editing one that exists (a preset, later a file).
- **F-CORE-2 Know the note being drawn**: the wave carries a guide to the standard notes — which note each cycle is,
  and where the pitch is against the note lines.
- **F-CORE-3 Play it at the correct tone**: the sample has a root note; a key plays it transposed from that root, so
  a kick drawn to end on F sits on F and follows the song's key.
- **F-CORE-4 Start from a kick**: presets for every kind of kick (long 808, punchy house, short trap, techno, hard,
  sub drop, snappy, soft …), each a starting point to modify.
- **F-CORE-5 Arstro's design**, and one instrument in three places as Pulsar is: a VST3 plugin, an application, an
  instrument in Solaris.

## Open questions the prototypes exist to answer

1. Is a kick DRAWN as a wave (samples under the pencil), SHAPED by curves (a pitch curve over note lines, a level
   curve), or both — and which is the first screen?
2. One sound at a time, or a kit of pads?
3. What "edit existing sample" must mean first: a preset's curves, a drawn wave, or an audio file brought in?
