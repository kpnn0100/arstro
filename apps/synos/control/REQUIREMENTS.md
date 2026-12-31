# synos-control — requirements (intent tier)

MIDI devices, who is connected to whom, and MIDI clock in and out. Normative: *shall / must / may not*. Ids are
stable, never renumbered, never reused. What the code does today is in
[`docs/requirements.md`](docs/requirements.md) (`DR-CONTROL-n`). Status is only in
[`../docs/PROGRESS.md`](../docs/PROGRESS.md).

Serves R-SYNOS-7, R-SYNOS-9, R-SYNOS-10 and the accepted page (`../docs/synos/design.html`): "MIDI and OSC in and
out, and controller mapping", and "A connection that would make a loop cannot be made."
OSC and controller mapping are **not** in this item (S1.1); they get their own entries before any code.

## R-CONTROL — MIDI on this machine — 2026-12-28

### Ports

- **R-CONTROL-1** Every MIDI port that can be connected is listed with an id, a name and a direction as this
  machine sees it: `in` gives MIDI, `out` takes it, `both`. Plugging and unplugging changes the list at once,
  with an event. This service's own ports and the sequencer's internal ones are not in the list.
- **R-CONTROL-2** A command takes a port by its name or by its id. What does not match is refused by name.

### Routes

- **R-CONTROL-3** A route connects a port that gives MIDI to one that takes it. The system carries the messages;
  this service is **not on the path**, so a route costs no delay and lives on when the service stops.
- **R-CONTROL-4** A route that would close a loop is refused and the refusal **names the loop**, port by port.
  Connections made by other programs count too, and so does the MIDI clock.
- **R-CONTROL-5** Routes are remembered by port **name**, across restarts and unplugging, and made again when both
  ports are there. The file is never half written.
- **R-CONTROL-6** A connection that another program made is shown and is **never changed**.

### Clock

- **R-CONTROL-7** MIDI clock out, to chosen ports: 24 ticks for each quarter note, start, stop, continue and song
  position, following synos-clock through its shared page. It says how late its ticks were.
- **R-CONTROL-8** MIDI clock in, from one chosen port. Each message is stamped as near to the wire as the system
  allows, and handed to synos-clock when its source is `midi`. The smoothing is synos-clock's.
- **R-CONTROL-9** The clock-out thread asks for real-time scheduling (FIFO 70 in the accepted thread table);
  refused, the model says so with the reason and it still works.

### Looking and testing

- **R-CONTROL-10** Incoming messages can be watched as events. There is a limit on how many are sent in a second,
  and what was left out is counted and said. Watching is off until asked for.
- **R-CONTROL-11** A note or a controller value can be sent to a port, so that a route or a device can be tested
  from a shell. A note always ends, also when the service does.
- **R-CONTROL-12** Everything is testable with no MIDI system: a fake backend is chosen with an option, or by itself
  when the machine has no sequencer, and then the model says why (R-SYNOS-9). A command that only the fake
  understands is refused on the real one.
- **R-CONTROL-13** synos-clock being absent is not a failure: no clock is sent, the model says why, and it starts by
  itself when synos-clock does.
- **R-CONTROL-14** (added 2026-12-29, for R-SET-26) While it is watched, the model says for each port which notes sound and the last value of
  every controller that has moved, so that a page that opens later shows them too. A port that goes takes its own away.
