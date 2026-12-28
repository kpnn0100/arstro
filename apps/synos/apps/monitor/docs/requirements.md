# synos.monitor — requirements (as-built tier)

What the code does **today**. An entry is current or it is a bug. Each cites its intent in
[`../REQUIREMENTS.md`](../REQUIREMENTS.md). Anchors are `file:line`, with the symbol so they survive an edit.

## Files

| file | what |
|---|---|
| `src/MonitorModel.*` | the services' lines in, numbers that may be absent, histories. No window, no socket |
| `src/Cards.h` | the nine cards and their pieces: figures, graph, level |
| `src/main.cpp` | the scrolling page; two columns from 720 dp |
| `../patchbay/shared/` | `ServiceFeed.h`, `Parts.h`, `rig.py` |

## The model

- **DR-MON-1** (R-MON-2) A number is a `std::optional`; `figure` writes an absent one as "—". An empty field, a core reported as `-`, a rate or
  delay of 0, the block time while the graph does not run or nobody counts, the clock's `wake_late_us=0` and its MIDI timing while
  not locked are all absent (`src/MonitorModel.cpp:235` `readGuard`, `:271` `readSound`, `:300` `readTime`).
- **DR-MON-2** (R-MON-3) `History` keeps 240 samples with their times. A service that goes, or a guard silent for 15 s, adds a break. `Graph`
  (`src/Cards.h:56`) also breaks the line over 12 s without a sample. It shows 4 minutes.
- **DR-MON-3** (R-MON-4) `stats` brings the processor, the cores, temperature, memory, disk and load; when `throttled` changes, `state --full` is
  asked for the reason. Several governors at once read "mixed" with their names under it.
- **DR-MON-4** (R-MON-5) `xrun` adds a drop-out with its node, count and time of day; 64 are kept, 10 minutes are drawn. The service's own total is the number shown.
- **DR-MON-5** (R-MON-6, R-MON-7) The clock card shows its `state`; the thread table is the guard's, urgent roles first, asked every 10 s.
- **DR-MON-6** (R-MON-8) `check` is asked at the connection, when Live mode changes, and by the button.
- **DR-MON-7** (R-MON-9) The button sends `measure jitter seconds=5`; the figures are those of `jitter.done`, never of the `ok`. The line under them says
  "with real-time priority" or "WITHOUT" and the reason, on as many lines as it needs (three at most). Refused, or with no result 5 s after its end, it says so.
- **DR-MON-8** (R-MON-10) The lines it can send are `state --full`, `threads`, `check` and `measure jitter`: all queries. The model's test sends everything and compares.
- **DR-MON-9** (R-MON-11) Audio and clock are asked right after the guard's report, at most every 1.5 s, so one stretch of frames shows all of it; without
  a guard every 2 s. The same answer twice costs no frame. Behind another app only the sound's and the processor's histories go on.
  In front it used 13 % of one core on the desktop, drawn by software without a screen (2026-12-28, 1280×800, one run of 10 s): one burst of 0.7 s, the SDK's tail, every 2 s.

## The page

- **DR-MON-10** (R-MON-1, R-MON-14) Two cards in a row have one height. Heights, levels and the graph's time glide; words cross-fade.
- **DR-MON-11** (R-MON-12) `Card::ready` fades a card to "synos-… is not running" or the service's reason; the others stay.

Not on the page, because no service measures it: the design's "Screen frame time".

## Tests

| test | what it shows |
|---|---|
| `synos_monitor_model` | recorded lines of the real services → numbers, histories, what is asked and how often |
| `synos_monitor_view` | the graph's gap, the level, narrow cards, the calm card |
| `synos_monitor_live` | the real app and shell; the real guard on a made-up machine moves a bar and measures when the button is tapped; a stand-in for synos-audio has a drop-out |

Not tested: real throttling, a granted real-time priority, a drop-out of a real graph, a touch panel.
