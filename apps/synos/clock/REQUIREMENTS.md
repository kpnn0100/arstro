# synos-clock — requirements (intent tier)

One tempo and one transport for the whole machine, so sound and picture stay together. Normative:
*shall / must / may not*. Ids are stable, never renumbered, never reused. What the code does today is in
[`docs/requirements.md`](docs/requirements.md) (`DR-CLOCK-n`). Status is only in
[`../docs/PROGRESS.md`](../docs/PROGRESS.md).

Serves R-SYNOS-7, R-SYNOS-9, R-SYNOS-10 and the accepted page (`../docs/synos/design.html`): "Reads the shared
musical clock: tempo, bar, beat, playing or stopped. One read, no call into another process. Safe in the
audio thread", and "Follows MIDI clock … or leads".

## R-CLOCK — The musical clock — 2026-12-28

### The page

- **R-CLOCK-1** Tempo, time signature, playing or stopped, and the position shall be in one page of shared
  memory that any program of this user maps read only. The position is written as an anchor on
  `CLOCK_MONOTONIC`, so every program works out the current beat by itself, with no message.
- **R-CLOCK-2** A reader may be a real-time audio thread. Reading **must not** lock, allocate or make a system
  call, and must not wait for the writer **even when the writer is stopped in the middle of a write** (an audio
  thread that pre-empted it on the same core would wait for ever). A reader never sees half of a change.
- **R-CLOCK-3** The layout has a version and a fixed size and is documented. A reader that finds another version
  says so and does not guess.
- **R-CLOCK-4** Tempo is in quarter notes per minute, as in MIDI clock. `beat` counts the unit of the time
  signature (an eighth in 6/8). Bars and beats start at 1.

### Transport

- **R-CLOCK-5** Commands: play, stop, locate to a bar and beat, tap, nudge. Settings: the tempo (20 to 300), the
  time signature, the source of the clock. Every change is an event.
- **R-CLOCK-6** A tempo change keeps the position: at the moment of the change the beat before and the beat after
  are the same number. A new time signature does not move the position either; the current bar keeps its start and
  its number.
- **R-CLOCK-7** Tap: the tempo of the taps, from the second one on. A long pause starts a new count. A front end
  that knows when the finger landed may give that time, so its own delay does not become an error in the tempo.
- **R-CLOCK-8** Swing is **not** part of the clock. It is a property of a pattern (which notes move, on which
  grid), and one shared number would be read differently by each app.

### Following MIDI

- **R-CLOCK-9** With `source=midi` the tempo follows an incoming MIDI clock, whose messages synos-control hands
  over with the time each arrived. The tempo is smoothed, and the jitter that was measured is in the model. The
  position follows start, stop, continue and song position, and stays on the beat of the sender.
- **R-CLOCK-10** When the incoming clock stops arriving the music does not: the last tempo and the transport go
  on, and the model says that the clock is lost.
- **R-CLOCK-11** While MIDI leads, a command that would fight it (a tempo, a tap) is refused by name. Play, stop
  and locate still work, because many devices send a clock and no start.

### Being there, and not being there

- **R-CLOCK-12** A client finds out that the service is absent, stopped or dead without a system call on the
  reading path, with a reason. An app must start and run without it (contracts, `../docs/DEVELOPING.md`).
- **R-CLOCK-13** A crash of the service must not stop a show: readers keep their position for a stated time, and a
  service that comes back within that time takes the transport over where it is.
- **R-CLOCK-14** The timing thread asks for real-time scheduling (FIFO 75 in the accepted thread table). When that
  is refused, the model says so with the reason and everything still works.
- **R-CLOCK-15** Two services may not write one page.
