# synos-control — requirements (as-built tier)

What the code contractually does **today**. An entry is current or it is a bug. Each cites its intent in
[`../REQUIREMENTS.md`](../REQUIREMENTS.md). Commands, events and model: [`API.md`](API.md) (generated).

## Ports and routes

- **DR-CONTROL-1** (R-CONTROL-1) `AlsaBackend::ports` (`src/AlsaBackend.cpp:128`) lists every sequencer port that may be subscribed, without client 0,
  our own two clients and ports marked not for export. The name is `<client>:<port>`, or the port's own name when it begins with the client's. A change
  comes from the sequencer's announce port. `readPorts` (`src/ControlService.cpp:280`) makes equal names unique (`name #2`); a port keeps its name as long as it is there.
  Which of two equal devices is `#2` depends on the order they came in.
- **DR-CONTROL-2** (R-CONTROL-2) `find` (`src/ControlService.cpp:271`): an exact name first, then an id. The refusal begins with the argument's name.
- **DR-CONTROL-3** (R-CONTROL-3) A route is a kernel subscription between the two ports. The end of the service leaves the routes connected.
- **DR-CONTROL-4** (R-CONTROL-4) `loop` (`src/ControlService.cpp:375`) searches a way back over the remembered routes (connected or not), the connections of others, and
  MIDI clock in and out as a node `synos-clock`. What a port takes is assumed to come out of the same port again; two ports of one program are not
  assumed to be joined inside it. A refusal reads `that would make a loop: A -> B -> A`.
- **DR-CONTROL-5** (R-CONTROL-5) `$XDG_STATE_HOME/synos/control/routes` (else `~/.local/state/…`; `--root`: `<root>/state/…`), one line for each route and clock port, written
  beside, synced and renamed (`src/ControlService.cpp:654`). A line that is not understood is reported and left out. `refresh`
  (`src/ControlService.cpp:305`) runs after every change and makes what is missing; an inactive route has a `reason`. A device that was replugged so
  quickly that nothing looks different is found by its exit event.
- **DR-CONTROL-6** (R-CONTROL-6) Connections of others are rows with `mine=false`; `route remove` refuses them. When another program disconnects one of ours it stays
  down until one of its devices comes back or it is added again. A remembered route that is connected already at the start counts as ours.

## Clock

- **DR-CONTROL-7** (R-CONTROL-7) `ClockOut::loop` (`src/ClockOut.cpp:84`): one thread that sleeps on the page's futex until the next tick or a change.
  Ticks also run while the transport stands, at the tempo. A start at the beginning is `start` with the first tick; elsewhere song position at once, and
  `continue` with the next sixteenth. A move of over one quarter note is `stop` and a new start; a smaller one is caught up tick by tick, 1 ms apart at least, so no tick is lost.
  A port that comes while it plays makes it send song position and `continue` again to all ports. Past sixteenth 16383 no song position is sent.
- **DR-CONTROL-8** (R-CONTROL-7) `clock_late_us`, `clock_late_max_us`: how late the last 256 ticks that were waited for left, against the page.
- **DR-CONTROL-9** (R-CONTROL-8) Arrival times are written by the kernel, on a sequencer queue that runs only while something is listened to, and are put on `CLOCK_MONOTONIC`
  once a second (`src/AlsaBackend.cpp:291`). `toClock` (`src/ControlService.cpp:566`) sends each clock, start, stop, continue and song position to
  synos-clock, only while the page says its source is `midi`. `clock_in_reason` says why no tempo comes.
- **DR-CONTROL-10** (R-CONTROL-9) The thread `synos-midi-clk` asks for `SCHED_FIFO` 70; refused, `rt_granted=false` with `rt_reason`.
- **DR-CONTROL-11** (R-CONTROL-13) With no synos-clock running, the thread looks for one every 500 ms while `clock_out` has a port, and sends nothing.

## Looking and testing

- **DR-CONTROL-12** (R-CONTROL-10) `monitor` events after `monitor on`, 20 in each 200 ms at most, then `monitor.skipped count=`. Clock ticks are left out.
  Watching is not remembered over a restart.
- **DR-CONTROL-13** (R-CONTROL-11) `send note` ends the note from a timer after `length` ms, and at the end of the service. `send` reaches the
  port itself; ALSA gives no way to send as another program's port, so it does not test the route that begins there.
- **DR-CONTROL-14** (R-CONTROL-12) `--backend alsa|fake` (`main.cpp:14`). Without it: ALSA, and when the sequencer cannot be opened the fake with `available=false` and a
  `reason`. `--backend alsa` with no sequencer is `backend=none`. The choice is made once, at the start. The `fake …` commands are refused on any other backend.
- **DR-CONTROL-15** (R-CONTROL-14) lists `playing` and `controls`, kept by `remember` and `forgetPort` (`src/ControlService.cpp`) only while `monitor on`;
  they are empty again after `monitor off`. The limit on `monitor` events does not touch them: they hold the newest value.
