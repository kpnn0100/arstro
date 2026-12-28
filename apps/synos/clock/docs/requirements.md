# synos-clock — requirements (as-built tier)

What the code contractually does **today**. An entry is current or it is a bug. Each cites its intent in
[`../REQUIREMENTS.md`](../REQUIREMENTS.md). Commands, events and model: [`API.md`](API.md) (generated).

## The page and its reader

- **DR-CLOCK-1** (R-CLOCK-1, R-CLOCK-3) `<runtime dir>/clock.page`, 4096 bytes, mode 0600, layout version 1. The byte layout
  is the comment at the top of `include/clock/Page.h`; `static_assert`s hold the offsets. `Clock::open`
  (`src/Clock.cpp:23`) maps it read only and refuses a short file, another magic number or another version by name.
- **DR-CLOCK-2** (R-CLOCK-2) A seqlock with two copies. `writePage` (`include/clock/Page.h:160`) makes `seq` odd, writes copy
  0, makes it even, writes copy 1; `readPage` (`include/clock/Page.h:145`) reads the copy at rest and tries again only when
  `seq` moved, 64 times at most, and then `Clock` answers from its last good reading. A writer stopped after any store
  leaves a page that is read at the first try. All words are atomics with acquire and release. The time is
  `clock_gettime(CLOCK_MONOTONIC)`, which is no system call while the kernel's clock source is `tsc` or `arch_sys_counter`.
- **DR-CLOCK-3** (R-CLOCK-4) `Timeline` counts quarter notes from 0; `beatAt`, `nsAtBeat` and `positionOf`
  (`include/clock/Page.h:73`) turn them into time, bar, beat and phase. `beatsPerNs` is the slope to use, `bpm` the number
  to show; they differ a little while following MIDI. `generation` counts changes of transport, tempo, signature and source, not
  the corrections that follow MIDI.
- **DR-CLOCK-4** (R-CLOCK-12) `Clock::now()`, `at(ns)`, `beatAt`, `nsAtBeat`, `timeline` never fail: with no page `running=false`,
  120 bpm, stopped. `running` is false after a clean end, or with no heartbeat for 1 s; `reason` says which. One reading thread
  for each `Clock`; `open()` may run on one other thread at the same time. `waitChange` (`src/Clock.cpp:57`) sleeps on
  `seq` as a futex and is not for an audio thread.

## Transport

- **DR-CLOCK-5** (R-CLOCK-5, R-CLOCK-6) `Transport` (`src/Transport.h:15`) moves the anchor to now before it changes the slope, so the
  beat is the same number, bit for bit, on both sides of a change. A new signature keeps the start and number of the bar it is in;
  `locate` afterwards counts every bar with the signature of now, because no list of changes is kept. `stop` keeps the position.
  `nudge` needs a playing transport and refuses to go before the beginning.
- **DR-CLOCK-6** (R-CLOCK-7) `TapTempo::tap` (`src/Followers.cpp:108`): a line through the last 8 taps; a pause over 3.2 s starts again;
  a tap over 35 % off the others starts from the last two. The result is set in steps of 0.1. `tap at=<ns>` gives the time of the finger.

## Following MIDI

- **DR-CLOCK-7** (R-CLOCK-9) `MidiFollower::tick` (`src/Followers.cpp:41`) fits a line through the last 96 ticks. Five ticks in a
  row off it on the same side (over 2.5 times the measured jitter, 0.25 ms at least) mean another tempo, and only those count. A gap of 2 to
  4 periods is a lost tick; three such gaps in a row are a slower tempo. The jitter is the RMS and the peak distance from the line.
- **DR-CLOCK-8** (R-CLOCK-9) `ClockService::midiTick` (`src/ClockService.cpp:313`) ties a tick to a position when the transport starts,
  moves or comes back, and `Transport::steer` (`src/Transport.h:83`) then runs up to 10 % faster or slower to be there half a beat later.
  Over an eighth of a quarter note away it jumps, with an event. The setting `bpm` follows in steps of 0.1, and leaves out what the measured jitter
  explains. A tick more than 1 s from now, or not later than the last, is refused.
- **DR-CLOCK-9** (R-CLOCK-10) `checkMidi` (`src/ClockService.cpp:357`): no tick for 500 ms gives `midi.lost`; the tempo and the transport go on. The
  first tick after it is tied to the position of that moment, on the grid of 1/24.
- **DR-CLOCK-10** (R-CLOCK-11) `onSet` (`src/ClockService.cpp:227`) and `tap` refuse a tempo while `source=midi`. The `midi …` commands are refused
  while `source=internal`.

## Process

- **DR-CLOCK-11** (R-CLOCK-13) A service that starts takes over the file that is there, so mapped readers need nothing new. When the last one
  did not end cleanly under 10 s ago (`PageWriter::leftBehind`, `src/PageWriter.cpp:80`) it adopts transport, tempo and signature, with
  `transport.changed why=restart`. Readers count on for the same 10 s and then stand still (`include/clock/Clock.h:114`). A clean end stops the transport.
- **DR-CLOCK-12** (R-CLOCK-14) Positions are written by the service's thread only; being late does not move them, since the page holds an
  anchor. The timing thread `synos-clock-t` (`src/ClockService.cpp:191`) writes the heartbeat every 100 ms and measures its own lateness. It asks for
  `SCHED_FIFO` 75 (`include/clock/RealTime.h:23`); refused, `rt_granted=false` and `rt_reason` has the limit of the user.
- **DR-CLOCK-13** (R-CLOCK-15) The page is held with `flock`. A second writer, or a page that cannot be made, gives `available=false` and a `reason`; the
  commands still work. `--once` makes no page.
