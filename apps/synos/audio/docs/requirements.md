# synos-audio — requirements (as-built tier)

What the code contractually does **today**. An entry is current or it is a bug. Each cites its intent in
[`../REQUIREMENTS.md`](../REQUIREMENTS.md). Anchors are `file:line`, with the symbol so they survive an edit.
Commands, events, model fields and legal values are in the generated [`API.md`](API.md), not here.

## Files

| file | what |
|---|---|
| `src/Graph.h` `.cpp` | the graph as plain data, port names, the loop search |
| `src/Backend.h` | the interface, the read-only gate, `NoneBackend` |
| `src/FakeBackend.*` | a small studio in memory: two cards, `synth`, `fx`, `verb`, `recorder` |
| `src/PipewireBackend.*`, `src/NoPipewire.cpp` | libpipewire-0.3, or what is built without it |
| `src/PulseBackend.*`, `src/NoPulse.cpp` | libpulse, or what is built without it |
| `src/Audio.*` | the service: model, commands, events, every decision |
| `src/Routes.*` | the remembered routes' file |
| `include/audio/Stream.h`, `src/Stream.cpp` | `arstro::audio`, for apps (`synos_audio_client`) |
| `examples/tone.cpp` | `synos-tone` |
| `tests/private-pipewire.sh` | the proof against a private PipeWire, by hand |

## The manager

- **DR-AUDIO-1** (R-AUDIO-1) No code of the service sees a sample. Links are made with `object.linger`, so
  they stay when it ends (`src/PipewireBackend.cpp:621` `doLink`).
- **DR-AUDIO-2** (R-AUDIO-2) A back end keeps one `Graph` and calls `onChanged`; `Audio::compare`
  (`src/Audio.cpp:311`) finds what is new and sends the events, so every back end gives the same ones. A thing is
  the same only when id **and** `birth` are: PipeWire reuses ids. PipeWire's loop runs inside the service's
  through its descriptor (`src/PipewireBackend.cpp:44`): one thread, no lock.
- **DR-AUDIO-3** (R-AUDIO-3) `backend` stays `pipewire` when the daemon is missing: `available=false`, a `reason`, one
  try a second. `none` is a build without the library, or `--backend none`. When the graph (re)appears there is
  one `available.changed` and no event for each thing in it: read the state again. The kept rate and buffer
  are then asked for once more, and the routes connected. The start waits one second at most for the first list.
- **DR-AUDIO-4** (R-AUDIO-4) `auto` writes nothing at the start. Every change goes through the non-virtual calls of
  `Backend`, which `--read-only` closes (`src/Backend.h:63` `allowed`).
- **DR-AUDIO-5** (R-AUDIO-5) A node is listed when its class has "Audio" or it has a port with an audio format.
  `notice` says when PipeWire has no sound card, no keeper of the main output, or no profiler.

- **DR-AUDIO-23** (R-AUDIO-23) `--backend auto` (`src/main.cpp`) takes PipeWire when its socket is there, else PulseAudio when its is. `PulseBackend`: libpulse's
  own thread reads everything into one `Snapshot` at every change (one reading at a time, one more after it) and posts it to the
  service's thread. No ports and no links; `rate_now` and `quantum_now` are the main output's, the second only while it plays (0: not
  known; the shell and Settings leave it out). `set rate|quantum` is refused. Suite `synos_audio_pulse` runs it against a PulseAudio of its own.

- **DR-AUDIO-24** (R-AUDIO-24) `synos-sound-engine install|status|remove`: Debian's signed packages unpacked in `$XDG_DATA_HOME/synos/sound/<version>`, five user
  units and a drop-in that gives `synos-audio` the same libraries, PulseAudio's user units masked. `pipewire-pulse` answers on PulseAudio's
  socket and on the extra one it had. It refuses when the system has PipeWire or the units are somebody else's.

- **DR-AUDIO-25** (R-AUDIO-25) `mono-inputs.lua`, run by WirePlumber of `synos-sound-engine`: for a source whose name is in its table, a passive
  `module-loopback` per socket, `<source>.input<n>`, mono, with `alsa.card` and `synos.channel`. It goes with the source. Only with our own
  PipeWire, not the system's. The table has the EVO 4 alone (two sockets; its channels 3 and 4 are what the computer plays).

## Rate, buffer, delay

- **DR-AUDIO-6** (R-AUDIO-6, R-AUDIO-10) `rate` and `quantum` are the **settable keys** (what is asked, `auto` or a
  number). `rate_now` and `quantum_now` are in force: from the blocks of the graph that holds the main output while it
  runs (`clock_from=running`), else from PipeWire's settings. PipeWire 0.3.48 keeps a running graph at a
  forced rate after `rate=auto` until the graph has been idle; `rate_now` shows that.
- **DR-AUDIO-7** (R-AUDIO-17) `latency_ms` is the main output's own report (blocks + frames + ns, PipeWire's `Latency`
  param, `src/Graph.h` `Latency::ms`), else exactly one block and `latency_from=estimate`. PipeWire's figure has the
  block in it already, so it is not added again. The design page's mock shows two blocks: an example, not this.
- **DR-AUDIO-8** (R-AUDIO-16) `ok` means asked. `Audio::request` (`src/Audio.cpp:541`) keeps the request until the graph shows
  it; a refusal by PipeWire or 2 s without confirmation is `request.failed`. A newer request for the same thing
  replaces the older. A refused `set` keeps its key: the wish stands and is asked again when PipeWire returns.

## Connections

- **DR-AUDIO-9** (R-AUDIO-11) A whole node means its own ports, or its monitor ports when it has no other output. Ports
  pair by channel name when every one matches, else in order; extra ones are left. One port goes to all.
  Two nodes with one name are refused with their ids.
- **DR-AUDIO-10** (R-AUDIO-12) `loopBy` (`src/Graph.cpp:23`) takes any node with inputs and outputs as passing sound on, also a
  sink to its monitor, and nodes with one `node.link-group` as connected. Links others make are not policed.
- **DR-AUDIO-11** (R-AUDIO-13) `volume` is the cube root of the loudest channel; setting it keeps the balance. A card's node is set
  through the card's active route, so the hardware mixer moves; any other through its own `Props`
  (`src/PipewireBackend.cpp:689` `setProps`). A node that has no volume is refused.
- **DR-AUDIO-12** (R-AUDIO-9) The main output is written as `default.configured.audio.sink` and shown from
  `default.audio.sink`, which a session manager answers with. Without one the command is refused.
- **DR-AUDIO-13** (R-AUDIO-15) The file is `$XDG_STATE_HOME/synos/audio/routes` (`<root>/state/…` with `--root`), written beside,
  synced and renamed. `routes save` replaces what is between things that are here and keeps the rest. A route is connected
  only when one of its ports has just appeared, at start, or on `routes restore`; so an `unlink` stands until then.
  `route.restored` is sent when the link is seen, not when it is asked for.

## Drop-outs and measuring

- **DR-AUDIO-14** (R-AUDIO-8) From PipeWire's profiler, one record for each block (`src/PipewireBackend.cpp:546` `profile`). A drop-out is a
  block in which the device ran dry (its driver's `xrun_count` rose) or a node had begun and not finished (its status); in
  0.3.48 the second is **not** in the count (`src/Audio.cpp:473` `block`). `node` is who was late, or the driver.
  The first record of a driver is only where counting starts. **Not covered:** what broke while nobody looked, a loss
  in a program's own buffers, a loss in the hardware that ALSA does not report, and sound that another server carries.
  0.3.48 hands the records over about once a second: the event comes up to 1.5 s late, `last_xrun` has the true time.
- **DR-AUDIO-15** (R-AUDIO-17) `measure` is a query. It answers at once with what is arithmetic or reported, then counts the blocks whose own time
  is inside the window, so the late hand-over does not blur it. Without blocks the figures are `unknown`, never 0.

## For apps

- **DR-AUDIO-16** (R-AUDIO-18) `Stream` is a `pw_filter` on PipeWire's real-time thread with `node.always-process`. The callback gets
  silence for an unconnected input and a place to write for an unconnected output; both exist before the first block
  (`src/Stream.cpp:50` `process`). The library never calls `pw_deinit`: in 0.3.48 it is not counted and
  breaks the app's other streams. A callback that never rests is killed by the kernel after about 2 s.
- **DR-AUDIO-17** (R-AUDIO-19) Nothing connects a stream. **Open:** no policy links a new app to the main output yet.
- **DR-AUDIO-18** (R-AUDIO-20) `synos-tone --ping` times clicks on the graph's own frame count between two nodes; `--overload` wastes time in
  every tenth block.

## Tests

| ctest | proves |
|---|---|
| `synos_audio_core` | listing, links, loops, refusals by name, rate and buffer, delay, drop-outs, late answers, absence, read-only, measure |
| `synos_audio_routes` | hot-plug, routes, reused ids, a broken or unwritable file, settings over a restart |
| `synos_audio_stream` | what `Stream::open` refuses; no server is a reason, not a crash |
| `synos_audio_program` | the real program on the fake graph through its socket, a restart |
| `synos_audio_live` | reads the machine's PipeWire behind the read-only gate, compares with `pw-cli`; skipped with the reason when there is none |
| `synos_audio_api_doc` | `API.md` and `api.json` are what the program prints |

By hand (R-AUDIO-22): `sh apps/synos/audio/tests/private-pipewire.sh <build>/apps/synos/audio`.
