# Settings — requirements (as built)

What the code does today. The intent is in [`../REQUIREMENTS.md`](../REQUIREMENTS.md).

- **DR-SET-1** `Links` keeps one `svc::Client` for each service and one for the shell's socket. On a connection it asks
  `api --json` and `state --full` (`state` of the shell; `check` too of the guard), reads the state again 60 ms or more
  after an event, and once a second for the services of the open page. (R-SET-6, -9, -11, -12)
- **DR-SET-2** `makePage(id, World)` gives a `Page` of `Group`s of `Row`s. It opens no socket and reads no clock. `commandFor(row,
  value)` puts the value in the row's line at `{}`, quoted when it must be; a disabled row gives no line. (R-SET-7, -10, -20)
- **DR-SET-3** `Pending` holds the changes on their way. A row waits until the state has the value; when a service answered
  `ok` and the next state has another value, that value stands. For audio's rows (`asks`) only the state or
  `request.failed` ends the wait. After 5 s without either: "No answer from synos-…". A refusal stays in the row until the
  next try or until the page is left. (R-SET-8)
- **DR-SET-4** Rate and buffer: the highlight is what was asked, the figure at the right what is in force; when they differ
  the row says so. (R-SET-6)
- **DR-SET-5** Drop-outs: `synos-audio` has no reset, so *Reset* puts a mark in Settings and shows the count since; the row
  tells the whole count too. The mark lives as long as the app, and means nothing when the service starts again. (R-SET-14)
- **DR-SET-6** *System volume* sends the shell's `set volume=` (the quick panel's slider is the same one) and shows the
  volume of the main output node. *Live mode* sends the shell's `live on|off`. (R-SET-6, -7)
- **DR-SET-7** `Links` reads without drawing, on `Context::wakeEvery(100)` and `watchFd`. The page is built when something
  came; when `textOf(page)` is what is on the screen already, no frame is asked for. A flung list and a held button ask
  for the next frame themselves. (R-SET-23)
- **DR-SET-8** `page=` names: the ten ids `audio video live midi display network storage apps agent system`, and `sound`,
  `camera`, `performance`, `guard`, `control`, `clock`, `about`. (R-SET-5)
- **DR-SET-9** The rail is 272 dp wide; 224 up to 1100 dp of width; 188 up to 520 dp of height; icons alone (72) under
  660 dp of width. It does not scroll by itself to a page that was opened from outside. (R-SET-4)
- **DR-SET-10** `SYNOS_SETTINGS_TRACE=<file>`: after each frame that changed it, the file holds `page <id>`, a `row` line for
  every row (id, place in dp, title, value, enabled, pending, sub, error) and a `part` line for every place to touch. (R-SET-21)
- **DR-SET-11** Disabled, with the reason in the row: keep the screen on, system sounds, Bluetooth audio and MIDI, OSC, stage
  output, rotation, sleep, the Wi-Fi and Bluetooth switches, SSH, the agent's switch, question and pairing, install from a
  file, update, developer mode, restart and shut down; *Open* for an app that is not installed. (R-SET-10)

## Tests

`synos_settings_{pages,absent,audio,video,live,midi,rest,pending}`: the pages against `tests/data` and the committed
`<service>/docs/api.json`. `synos_settings_live_app`: `tests/live.py`, the real app, shell and services (fake back ends) and a
finger. `tests/shots.py <build>/apps/synos <dir> [WxH …]` makes a picture of every page, with and without the services.
- **DR-SET-12** (R-SET-24) `displayPage` in `model/Pages.cpp`: the row `screen` builds its choices from the shell's `displays`; two screens of one name, or a name of digits, go by number. The row `autostart` is a switch. Tested in `synos_settings_rest`.
- **DR-SET-13** (R-SET-25) page `network` in `model/Pages.cpp`, from synos-net's state alone; `main.cpp` `attend` asks for a scan every 20 s while the
  page is open and Live mode is off. A password goes from the dialog to the service's socket and into no trace.
- **DR-SET-14** (R-SET-26) page `devices`; `attend` sends `monitor on` for as long as it is open. Rows of `Kind::Keys` (`view/RowView.h`) draw the piano.
  The values are synos-control's `playing` and `controls` lists.
