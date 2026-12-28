# Monitor — requirements (intent tier)

The system app that shows how the machine is doing, for somebody who needs sound and picture to be on time.
Normative: *shall / must / may not*. Ids are stable, never renumbered, never reused. What the code does today is
in [`docs/requirements.md`](docs/requirements.md) (`DR-MON-n`). The ledger is
[`../../docs/PROGRESS.md`](../../docs/PROGRESS.md) (item S2.2).

The look is the Monitor of [`../../docs/synos/design.html`](../../docs/synos/design.html), accepted with R-SYNOS-6.
Serves R-SYNOS-3 (a figure is a claim only once measured), R-SYNOS-7, R-SYNOS-9.

## R-MON — 2026-12-28

- **R-MON-1** One page of cards: the sound's block time, drop-outs, the processor and its cores, memory and disk, the
  clock, real time, the threads, and whether the machine is ready.
- **R-MON-2** Every number is one a service reported. One that is not known is shown as "—", **never as 0** and never as the
  last known one. A quantity no service measures has no place on the page.
- **R-MON-3** A graph is drawn from received samples only, at the time they came. Time without samples is a gap, not a line.
  The history has a fixed length.
- **R-MON-4** The processor: the total with its history, each core with its kind and whether it is kept for audio, the temperature,
  and a mark with the reason while the processor is slowed down.
- **R-MON-5** The sound: rate, buffer, delay, how much of a block's time is used with its history, and the drop-outs counted, on a time
  line, each with the node that was late.
- **R-MON-6** The clock: tempo, transport, who leads, and the timing it measured.
- **R-MON-7** Real time: granted or not, and when not, the service's reason. The thread table shows each thread's role,
  scheduling and cores as they are, and marks one that is not as its role asks.
- **R-MON-8** The readiness list is the guard's `check`: each item's result, reason and fix. It can be asked again.
- **R-MON-9** A button measures the wake-up jitter and shows lowest, average, 99 % and highest. The result always says whether it
  was measured **with** real-time priority; without, it says why.
- **R-MON-10** Monitor reads. It may change nothing on the machine: every line it sends is one the service declares as a query.
- **R-MON-11** Monitor may not disturb what it measures: it asks at a low rate, asks nothing while it is not in front except to keep
  its history, and draws only when something changed.
- **R-MON-12** A service that is not running leaves its cards calm ("not running") and the others alone. They fill by themselves when it
  comes.
- **R-MON-13** The model is tested without a window, from the services' real lines.
- **R-MON-14** Every change on the page is a motion (`arstro.rule.animation`); a changed word or number cross-fades.
