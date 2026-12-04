# Drum Factory — requirements

Moved 2026-12-04 from the DSP library's `docs/requirements.md` with the instrument (each arstro instrument is one folder:
Solaris R-UI-30). The ids are unchanged. Its math: [`../dsp/README.md`](../dsp/README.md). Solaris's side of it: the
R- lines named here, in `apps/solaris/REQUIREMENTS.md`.

### Drum Factory — a drum drawn by hand, played in tune (source: user request, 2026-12-02: *"Drum factory — where user can draw their own sample or edit existing sample — need some basic preset for all kind of kick — the goal of this is for user making their own sample that fit project and play the sample at correct tone"*; the umbrella's apps/drumfactory/REQUIREMENTS.md)

- `REQ-drumfactory-1` — **One sample, eight voices.** `DrumFactory` (instrument/DrumFactory.h): a mono sample at its own
  rate (at most 4 s), copied in by `setSample` (never on the audio thread); a key starts a voice that plays it to its
  end (a drum has no note-off); the same key again restarts its voice; a ninth steals the oldest. `render` allocates
  nothing; the same notes give the same samples however time is cut.
- `REQ-drumfactory-2` — **In tune from its root.** Parameter `root` (MIDI 12 … 96) is the note the sample is; a key
  plays it resampled by `2^((key − root + tune/100)/12)` and by the sample's rate against the output's (D5), four-point
  cubic between samples. A fade-out (`fade.start`, `fade.length` ms, `fade.shape` smooth / linear / fast / slow) is a
  gain applied in the SAMPLE's time (D6) — kept apart from the samples, at the same place in the sound at any key.
- `REQ-drumfactory-3` — **Every kind of kick to start from.** `kicks()`: twelve recipes (808 Long, Punchy House, Trap
  Short, Techno Rumble, Hardstyle, Dubstep Thump, Big Room, Psy Kick, Sub Drop, DnB Snap, Acoustic Felt, Lo-fi Soft)
  — a pitch curve, a level curve, click, drive, tone — rendered by `renderKick` (D1)–(D4), peak ≤ 0.9. **Each kick's
  body settles on its root and holds it** (the last two pitch points one note), so its root is its tone: measured
  within 0.01 cent of every root (the first draft glided to its end and missed by up to 60 cents — found by this test).
- `REQ-drumfactory-4` — **The registry's "drumfactory"**: `root`, `tune`, `fade.start`, `fade.length`, `fade.shape`,
  `volume`, `velocity`; `takesSample` (a host gives it a recording); a fresh one holds the first kick tuned to A1.
  `Device::sampleData` (new, on the Device face) gives a host the sound it holds — for a plugin's state, for a window.
- `REQ-drumfactory-5` — **A VST3 instrument**, `ArstroDrumFactory.vst3`, "Drum Factory by arstro" (factory kind 4,
  Instrument + Drum, new frozen ids), by the wrapper every plugin uses; equal to the device sample for sample with a
  drawn sound carried in its state.
- `REQ-drumfactory-6` — **A sound as text**: `util/SampleText.h` — mono 16-bit little-endian in base64, header-only,
  the one codec of a plugin's state and Solaris's `device draw`; lossy once, then exact.
- `REQ-vst-11` — **A plugin of a type that holds a sound carries it** (Drum Factory): its state adds `sample.rate=` and
  `sample.data=` (REQ-drumfactory-6); its editor's drawn sound goes to the processor as message `arstro.sample` (binary
  float32 `data`, float `rate`); the controller keeps a copy and a revision an editor redraws by. The processor hands a
  sound to the device under a lock the audio thread only try-locks — a block it cannot take is silence, never a wait.
  Plugins are named by their maker: "Pulsar by arstro", "Drum Factory by arstro", vendor "arstro" (ids unchanged).
- `REQ-drumfactory-7` — **Over a hundred drums, of every kind** (source: user request, 2026-12-03: *"add a lot more base
  preset, more like punchy kick, dubstep kick, hi hat, snare, need at least 100 kind of wave"*): a recipe gains a `kind`
  (`DrumFactory::kinds()`: Kick, 808, Snare, Clap, Hat, Cymbal, Tom, Perc, FX), a noise layer with its own envelope and
  band, a metal ring and a body level (README (D7)–(D9)); `kicks()` holds 157 — 50 kicks, 11 808s, 24 snares, 10 claps,
  20 hats, 8 cymbals, 8 toms, 15 percussion, 11 effects — the first twelve where they were. Tests
  (`drumFactoryTests.cpp`): every recipe finite, peak in (0.3, 0.9], names unique; a tuned one's body within 2 cents of
  its root; the counts; a kick crosses zero ~150 times a second, a snare thousands, a hat over ten thousand.
