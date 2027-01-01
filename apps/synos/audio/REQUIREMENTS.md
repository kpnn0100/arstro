# synos-audio — requirements (intent tier)

The audio policy of a synos machine, and the small library an app makes sound with. Normative: *shall /
must / may not*. Ids are stable, never renumbered, never reused. What the code does today is in
[`docs/requirements.md`](docs/requirements.md) (`DR-AUDIO-n`). Status is only in
[`../docs/PROGRESS.md`](../docs/PROGRESS.md).

Serves R-SYNOS-6 (PipeWire with a synos-audio manager), R-SYNOS-9 (any Linux, no root, a missing thing is
a reason in the model) and R-SYNOS-10 (one shape). Built on `svc/`. The accepted page is
[`../docs/synos/design.html`](../docs/synos/design.html): *Settings › Audio*, *Patchbay*, *The audio graph*.

## R-AUDIO — One manager for the machine's sound — 2026-12-28

### The place of the manager

- **R-AUDIO-1** PipeWire carries the samples. synos-audio shall be its **manager only**: it chooses,
  connects and steps away. No sample passes through it, and sound goes on when it stops or crashes.
- **R-AUDIO-2** The policy shall not know PipeWire. It works on a plain graph behind one interface with
  three implementations: `pipewire`, `fake` (in memory, deterministic, for tests and for building the
  user interface on a machine whose sound may not be touched) and `none` (built without PipeWire).
- **R-AUDIO-3** A missing PipeWire is **not a failure**: the service runs, answers, says
  `available=false` with a `reason`, and connects by itself when PipeWire comes (back).
- **R-AUDIO-4** With no setting changed and no route saved, starting synos-audio shall change **nothing**
  in the graph. `--read-only` shall refuse every change by construction, so the program can be pointed
  at a machine whose sound must not be touched.

### What it shows

- **R-AUDIO-5** The model holds the sound cards with their profiles, the audio nodes (sinks, sources,
  streams, filters; id, name, class, channels, volume, mute), their ports, the links, and the main
  output and input. Video and MIDI are other units' and are left out.
- **R-AUDIO-6** The model shows the sample rate and buffer **in force**, apart from those asked for, and
  says whether they were read from a running graph or only from PipeWire's settings.
- **R-AUDIO-7** Every change is an event: a device added or removed, a link made or gone, the main output
  or input changed, volume, profile, clock, a drop-out.
- **R-AUDIO-8** **Drop-outs** are counted from what PipeWire itself reports, with the time and the node.
  The model shall say whether they are being measured, and the document what is not covered.
  An `xruns=0` that means "nobody looked" is a lie.

### What it does

- **R-AUDIO-9** Choose the main output and the main input, by name.
- **R-AUDIO-10** `set rate=… quantum=…`: rate 44100, 48000, 88200, 96000 or 192000; quantum a power of two from
  32 to 2048. Both for the whole graph, through PipeWire's settings (`clock.force-rate`,
  `clock.force-quantum`). `auto` gives the choice back to PipeWire. Kept over a restart of either program.
- **R-AUDIO-11** `link` and `unlink` by node or by port. A node to a node connects channel to channel; one
  channel goes to all. An input linked to an output is how a person monitors it.
- **R-AUDIO-12** A link that would close a **loop** shall be refused, naming the loop. A node that has
  inputs and outputs, or a pair that says it is linked inside, passes sound on. It counts links that are
  asked for but not confirmed yet.
- **R-AUDIO-13** Volume and mute for each node. 0 to 1 on the scale people expect of a slider (the cubic one
  PulseAudio and PipeWire's own tools show). No gain above 1.
- **R-AUDIO-14** Choose a card's profile by name.
- **R-AUDIO-15** `routes save` remembers the links by **name**, because ids change at every plug. They are
  connected again when a device or a program returns, and at start. Saving while a device is away
  must not forget that device's routes. The file is never half written. A remembered route that cannot
  be made (a loop) is skipped with the reason.
- **R-AUDIO-16** PipeWire answers later, or never. `ok` means "asked"; the model and the event show the
  result. A request PipeWire refuses, or does not confirm in 2 s, shall become an event — silence may
  not look like success.

### What can honestly be measured

- **R-AUDIO-17** `measure` reports each figure with its kind: **measured** (seen happening), **reported** (the
  device's driver says so), **estimate** (arithmetic from rate and buffer), **unknown**. Drop-outs and
  processing time are measured over N seconds. The way from input to output through the air and the
  converters cannot be known from inside; it shall be reported as unknown, with how to measure it.
  Measuring changes nothing in the graph, so it is a query: allowed when changes are not.

### The library for apps

- **R-AUDIO-18** `arstro::audio`: `open({name, inputs, outputs}, callback)` and the callback is called for every
  block with one float buffer for each channel. It hides PipeWire, asks for a buffer size when told
  to, runs on PipeWire's real-time thread and says whether that thread really is real time. The
  callback's rules (no allocation, no lock, no file, no wait) are written where the app's author reads
  them. The library itself keeps them too.
- **R-AUDIO-19** An app's node is connected to nothing by itself: who hears what is the manager's business.
- **R-AUDIO-20** `synos-tone`, built on that library: a test tone; a way to measure the real delay from an
  output to an input through a cable; and an overload, to see that drop-outs are counted.

### A machine with PulseAudio

- **R-AUDIO-23** (added 2027-01-01; the founder: *"fix audio, look like synos cant play audio yet"*. AMENDS R-AUDIO-2's three implementations.) Where PulseAudio is
  the sound server and PipeWire is not there, synos-audio shall manage PulseAudio: cards, main output and input, volume, mute, profiles,
  and what plays. What PulseAudio does not have shall be said, not shown as 0: free connections, a rate and a buffer that can be
  asked for, drop-outs. PipeWire is taken when both are there.

- **R-AUDIO-24** (added 2027-01-01; the founder: *"i just plug evo4 but, can not change sample rate, buffer size or have any input output"*.) On a Debian without
  PipeWire a person shall get it without root and without a change to the system, and give it back with one command. Programs made for
  PulseAudio go on working. If it does not show an output, PulseAudio carries the sound again by itself.

- **R-AUDIO-25** (added 2027-01-02; the founder: *"evo4, should have 2 independent input, like a mono in, make it"*.) Each input socket of a sound
  interface synos knows is a mono input of its own, beside the whole, while it is plugged in: "EVO 4 Input 1", "EVO 4 Input 2".

### Proof

- **R-AUDIO-21** Tests run on the fake back end. A test may read the machine's own PipeWire and may never
  change it; the reading test is skipped, with the reason, when there is none.
- **R-AUDIO-22** The PipeWire back end is proven against a **private PipeWire daemon** with no sound card, on
  its own socket, by a script that can be run again by hand. It is not part of ctest.
