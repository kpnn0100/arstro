# synos — requirements (as-built tier)

What the code contractually does **today**. Descriptive, present tense. An entry is current or it
is a bug. Each cites the intent it serves in [`../REQUIREMENTS.md`](../REQUIREMENTS.md). Anchors
are a file and a symbol, so they survive an edit above them.

## Service

- **DR-CORE-1** (R-CORE-1) `ShellService` holds a `Model` of plain data and a `Navigator`. It has
  no include of SDL, Cairo or Artboard, reads no file and forks nothing: `task.spawn`, `task.kill`
  and `task.back` are events the host acts on. Installed apps arrive through an injected `Scanner`.
  — `core/ShellService.h`
- **DR-CORE-2** (R-CORE-2) `commandSpecs()` is one table of 43 kinds, each with a name, an
  `ArgShape` and a grammar line. `parseCommand` matches the longest name, then one parser per
  shape; `formatCommand` is its inverse. An unknown command, an extra argument, an unknown `set`
  key, an out-of-range number and an unknown notification field are each rejected naming the
  offending text. `Set` validates every pair, applies them with event sinks held, and restores the
  previous values if any pair fails. — `core/Command.cpp`, `ShellService::dispatch`
- **DR-CORE-3** (R-CORE-3) `ShellService::reject` writes `lastError`, bumps the revision and emits
  `error message=…`. `lastError` is cleared by the
  next command that is not a `touch`, `tick`, `service report` or `shade extent`.
- **DR-CORE-4** (R-CORE-4) `apiMarkdown()` / `apiJson()` are built from `commandSpecs`,
  `eventSpecs`, `settingSpecs` and the `gesture::` constants. `synos_shell_api_doc` (ctest)
  compares `docs/API.md` and `docs/api.json` byte for byte. — `core/ShellService.cpp`
- **DR-CORE-5** (R-CORE-5) Three ways in with no display: `synos-cc run <script|->` prints
  each event as `[evt] …` and the final dump; `synos-shell --headless --size WxH --script F` runs
  the real host on a virtual 60 Hz clock; `--control <path>` on a running shell takes the same
  lines, replies `ok` or `error: …`, and after `events` streams `[evt]` lines. `synos-cc
  send <socket> <line…>` is the client. A socket path must fit `sockaddr_un` (107 bytes).
- **DR-CORE-6** (R-CORE-6) `ShellService::dump` prints `screen`, `nav`, `shade`, `app`, `task`,
  `notification`, `setting`, `error` lines; `revision` and `gesture` are never printed. Also `live=`,
  `locked=`, `agent=`, and `held`, `toast`, `dialog`, `service` records. `dump(true)` (`state --full`) adds
  `elapsed_s`, `bar` and `beat`. `get(key)` is one setting, one fact, or every line of a list.

## Gestures

- **DR-GEST-1** (R-GEST-1, R-GEST-2) `Navigator::feed` records one candidate per press from the
  zone it starts in (`gesture::kBottomZone` 24, `kSideZone` 20, `kTopZone` 32, `kShadeCloseZone`
  72 dp). It claims on travel past `kSlop` 10 dp in the gesture's direction when that direction is
  the larger component. `Feed{claimedNow, consumed, ended, result}` is what the host reads through
  `ShellService::lastTouch()`. — `core/Navigator.cpp`
- **DR-GEST-2** (R-GEST-3) `Navigator::decide`, Home: under `kMinTravel` 28 dp → cancelled; from
  Home → recents; from Recents → home; from an app, upward speed over `kFlingSpeed` 700 dp/s or
  travel over `kHomeFraction` 0.45 of the height → home, over `kRecentsFraction` 0.12 → recents.
  Speed is measured over the last `kVelocityWindowMs` 90 ms, so a finger that stops before lifting
  reads as zero.
- **DR-GEST-3** (R-GEST-4) Back commits at `kBackCommit` 56 dp of sideways travel.
  `ShellService::back` closes the shade, else leaves recents, else emits `task.back` — or goes home
  directly when the task has not attached. `task back-unhandled <n>` is what sends it home.
- **DR-GEST-4** (R-GEST-5) With `shadeOpen` the only candidate is `ShadeClose`. The shade commits
  at 0.4 of its travel (0.6 of the height) or on a fling over 500 dp/s. A press within 40 dp of
  `Model::shadeExtent`, which the host reports with `shade extent`, is a candidate too.
- **DR-GEST-5** (R-GEST-6) While a gesture is active `Model::gesture` carries `dx`, `dy`,
  `progress`, `edge` and `hint`. The model's gesture is cleared **before** the result is applied.

- **DR-GEST-6** (R-LIVE-2) Live, inside an app: a press in the bottom zone is claimed at once as `Leave`.
  `Navigator::tick` completes it at `kLeaveHoldMs` 600 ms with no new sample from the finger;
  `kLeaveDrift` 24 dp of travel breaks it; the rest of the press is swallowed. Ended early, it is
  `cancelled` and `live.hint reason=tap|swipe` follows. The host sends `tick` each frame while
  `needsTick()`.
- **DR-GEST-7** (R-LOCK-2, R-DIALOG-2) Locked: every press is `Unlock`, committed by a tap, by
  `kUnlockCommit` 0.3 of the height or by a fling. With a dialog open there is no candidate at all.
- **DR-GEST-8** (R-GEST-7) SDL gives the first finger as a mouse; `host/main.cpp` follows one more by its finger id
  and calls `ShellHost::secondTouch`, which sends it (`TouchEvent.id` 1) to the app that has the first finger, to the
  end of that finger even if the first one left. The SDK offers every sample to `App::finger` in dp; when that says
  false the first finger goes on to the gesture recogniser and the second is dropped. The verb `fingers` scripts two.

## Live mode, toasts, dialogs, agents, services

- **DR-LIVE-1** (R-LIVE-1, R-LIVE-3) `ShellService::setLive` emits `live.changed on=`. While on, a posted
  notification goes to `Model::held` (`notify.held`) and a toast to `heldToasts` (`toast.held`); `live off`
  replays both through the ordinary paths. `live` is not a setting and is not saved.
- **DR-LIVE-2** (R-LIVE-6, R-DIALOG-4) `takeOrigin` strips `--origin user|agent` from a line; `Command::origin`
  carries it. `refuseAgent` rejects with `<command> refused reason=live|screen (…)` and emits
  `agent.refused`. Exempt while live: `VerbSpec::query` verbs, `agent attach|detach`, and a `shot` to a file
  that does not exist yet in `runtimeDir()` (`ShellHost::runLine`). Refused always: `dialog answer`, and
  `tap`, `hold`, `swipe`, `touch` with a dialog open. A line with no mark is the user's.
- **DR-LOCK-1** (R-LOCK) `setLocked` closes the shade and pauses the focused task. `Scene::lock()` springs
  to 1; during the gesture it is `1 - travel / height`. `pose::lock` gives the travel and the fade.
- **DR-TOAST-1** (R-TOAST) `pumpToasts` runs on the clock of `tick`: `kToastHoldMs` 3200 alone,
  `kToastShortMs` 1400 with one waiting, `kToastGapMs` 260 between. `frontTask` refuses one whose task
  is not in front.
- **DR-DIALOG-1** (R-DIALOG) `Model::dialogs` is a queue of at most four, one for each task; the first is
  shown. `dialog.closed` carries the asker's `name` and the `answer`. A task that leaves the front or
  closes has its dialog closed with `cancel`.
- **DR-TEXT-1** (R-TEXT-1, R-TEXT-3) `text::TextEdit` (`core/TextEdit.h`, header only) is a text, an anchor and a
  caret in bytes, a kind and a longest length in code points. A step is one code point with the combining
  marks (and joiner sequences) after it; no other grapheme rule is applied. `clean` drops broken UTF-8 and
  control characters. The kit's field and the shell's dialog use the same one.
- **DR-TEXT-2** (R-TEXT-2, R-TEXT-5) `Model::field` is the one field with the focus: a `task` or a `dialog`. An app's text
  lives in the app: the service hands what is typed to the `TextSink` (`insert`, `key`, `blur`) and learns the
  result by `text report`. A dialog's text is `Dialog::edit`, changed by the service. `setNav`, `lock`, a dialog that
  opens and the end of the task drop the focus.
- **DR-TEXT-3** (R-TEXT-4) The sink is a callback, not an event, because every listener hears events. A password
  has no `text.value`, no `text=` in `text.changed` and `dialog.closed`, and no text in an error; the SDK sends its
  length alone and `text report` refuses more. The answer of a dialog is read with `answerText()` while
  `dialog.closed` is told, and goes in the third line of `DialogAnswer`. `synos_shell_keyboard` and `synos_shell_typing`
  look for the typed text in every event, the full dump and the error.
- **DR-TEXT-4** (R-TEXT-8) `keyboard key|type`, `hardware …`, `text select|report` with `--origin agent` are refused
  `reason=screen` while a dialog is open, and like everything else `reason=live` in Live mode.
- **DR-KEYB-1** (R-KEYB-2..5) `Keyboard` (`core/Keyboard.cpp`): `keyLayouts()` is the table of layouts; a row is a string, `^`
  at its start is shift and `<` at its end backspace. `rebuild` places the keys of the layer for the size of the
  screen (R-KEYB-11): `unit` is a tenth of the sheet, at most 84 dp, `end` one and a half, and a row is centred. `height` is 252 dp, or 224 when
  the screen is 520 dp high or less. The narrowest key is 41 dp wide, at 480×800.
  `test_the_rows_line_up` holds it. Other marks are behind a held comma and full stop (`kOthers`).
- **DR-KEYB-2** (R-KEYB-3, R-KEYB-4) `keyAt` gives the nearest key, the row first; more than one key's height above the sheet
  is no key. `kHoldMs` 400 opens the other letters; the choice is counted in cells of 48 dp from where the
  finger was, mirrored near the right edge. Backspace: 420 ms, then 120 ms × 0.86 each time, down to 32 ms.
  Shift locks when tapped twice in 350 ms.
- **DR-KEYB-3** (R-KEYB-6, R-TEXT-6) `mKeysAway` is set by Back, the hide key and `keyboard hide` and cleared by the next focus
  or tap. `hardware` is set by the commands of a real keyboard and cleared by a touch. A touch that lands on
  the keyboard is its own until the lift (`touchOnKeyboard`).
- **DR-AGENT-1** (R-AGENT-1) `agent attach` on the control socket counts while that connection is open:
  `ShellHost::pumpControl` detaches what a closed peer had attached, and refuses `agent detach` from a peer
  that attached none.
- **DR-SVCLINK-1** (R-SVCLINK, R-LIVE-5, R-SHADE-4) `ServiceLink` (`host/Services.cpp`) keeps one
  `svc::Client` for each of the four. It asks `state --full` after an event, at most every 100 ms, and every
  500 ms without one, and turns the answer into `service report`. `rate_now` and `quantum_now` win over
  `rate` and `quantum`; a figure that is no number is left out. Between two answers the beat is carried
  forward from `beats_total` by `beatAt`. The guard gets `live on|off` at each connection. The volume goes
  as `volume <output> <v>`, one at a time, newest last.
- **DR-SVCLINK-2** `--services <dir>` says where the sockets are. A window uses `runtimeDir()`;
  headless uses none unless told, so a test never meets a real service.
- **DR-HOME-1** (R-HOME-5, R-BAR-2) The words on the cards and in the status bar are pure functions of the
  model (`core/Media.cpp`). `card open` picks `synos.patchbay` / `synos.camera` when installed, else
  launches Settings with `page=audio|video|midi`. The page goes to the app as `app.page` once it is
  attached. **Settings does not act on it yet** (S2.1).
- **DR-HOME-2** (R-HOME-6, R-HOME-7) `HomeMetrics` is the one table of sizes: short ≤ 520 dp, narrow
  < 720 dp (the cards stack), medium ≤ 1100 dp. The cards have a layer of their own, so a beat redraws only
  them.

## Tasks

- **DR-NAV-1** (R-NAV-1, R-NAV-2) `app launch` focuses an existing task of that app or creates one
  (`Starting`). `ShellService::syncTaskStates` is the one rule: `Running` iff attached, focused and
  `nav == App`; attached otherwise → `Paused`. The focused task is rotated to the front of
  `Model::tasks`.
- **DR-NAV-2** (R-NAV-5) `ShellHost::reap` maps a reaped pid to its task and dispatches
  `task exited`; exit status 127 first posts "*name* could not start". A client that hangs up is
  treated as exited and its process is sent `SIGTERM`. Closing the focused card in recents keeps
  recents open while another task remains.

## Scene and motion

- **DR-ANIM-1** (R-ANIM-2) `Scene` holds critically damped `artboard::Spring`s for zoom, home,
  shade, scroll and, per card, presence, slot and dismiss, advanced at `motion::springNav()` 14
  rad/s (spatial) and `motion::springFade()` 20 rad/s (opacity). While `Model::gesture` is active
  it `reset`s the driven springs to a value computed from the travel. — `host/Scene.cpp`
- **DR-ANIM-2** (R-ANIM-3, R-ANIM-5) A card's row rectangle is the screen scaled by
  `lerp(1, kRecentsScale 0.62, zoom)`. With `toIcon` (set when the front changes Home↔App) the
  rectangle is interpolated to the app's home icon and `iconMix` rises; the compositor draws the
  app's texture at one scale, cropped (`ShellHost::composite`), and cross-fades it to the icon over
  `iconMix` 0.45–0.85.
- **DR-ANIM-3** (R-ANIM-4) Toward the icon a card's alpha is `clamp(presence / 0.85)`. A card whose
  task is gone becomes `dying`, keeps moving, and is erased under presence 0.004; its textures are
  released 30 frames after it leaves the pose list.
- **DR-ANIM-4** (R-ANIM-1) The display scale is a spring (`ShellHost::frame`); while it moves the
  dp screen is re-derived every frame and apps are re-configured. Brightness is an eased dim.
- **DR-ANIM-5** (R-ANIM-6) `setting.changed` calls `artboard::setReducedMotion` in the shell and
  re-sends `Configure` to every app, where the SDK calls it too.

- **DR-ANIM-6** (R-ANIM-1, R-ANIM-4) The toast, the dialog and the hold bar are pure functions of time
  (`host/Poses.h`); their fades are 220 ms so that no 8 ms changes opacity by more than 0.06.

## Host

- **DR-HOST-1** (R-PERF-1, R-PERF-2) Home, its cards, status bar, shade, toast, dialog and lock are each an Artboard tree drawn
  through `CairoTarget` into a `Layer` (a Cairo surface and an SDL streaming texture). A layer is
  redrawn when it is marked stale or its view is `busy()` (700 ms after the last touch or change,
  or while its scroller or list is moving), and only while it is visible.
- **DR-HOST-2** (R-HOST-7) `ShellHost::quad` is the only compositing primitive. With a renderer it
  emits a triangle fan plus a one-pixel feather ring (premultiplied blending); with none it draws
  the same quad with Cairo into `canvas()`. SDL's software renderer is not used.
- **DR-HOST-3** (R-HOST-3) `automaticScale`: 1 when `min(w,h)` ≤ 800, else `min(3, min(w,h) / 540)`;
  times the `scale` setting. `--scale` replaces the first factor.
- **DR-HOST-4** (R-HOST-4) Settings are `key=value` lines in `$XDG_CONFIG_HOME/synos/shell.conf`,
  by default `~/.config/synos/shell.conf`
  (`--config`), written to a `.tmp` and renamed. Headless persists nothing unless `--config` is
  given. A line that no longer parses is skipped.
- **DR-HOST-5** (R-HOST-5, R-HOST-6) `tap`, `hold`, `swipe` and `fingers` queue samples that `frame()` feeds to
  `ShellHost::touch`. `scene` prints zoom, home, shade, scroll, lock, hold, toast, dialog, scale and
  every card pose.
- **DR-HOST-6** (R-HOST-8) Left mouse button = one finger (SDL also synthesises these from a real
  touch). Esc back · Home/F1 home · F2 recents · F3 shade · Ctrl+Q quit.
- **DR-HOST-7** Touch routing: every sample goes to the service first; an unclaimed press is
  captured by the dialog, the shade (if open), a Home card, Home, the recents row, or the focused app, by state. A claim
  cancels the captured target — an Up far off screen for a view, `TouchPhase::Cancel` for an app.

- **DR-HOST-8** (R-KEYB-1, R-KEYB-8) `KeyboardView` draws the model's keys into a layer as large as the sheet; the letter over
  the finger and the other letters are small layers of their own, so a press redraws little. A plate or word
  that both states have stays; the rest dissolve in 160 ms. `pose::keyboard` starts from where the sheet is. It
  lies over the apps and under the quick panel, or over the dialog when it is the dialog's.
- **DR-HOST-9** (R-KEYB-7) `tellKeyboard` sends `Keyboard` with the pixels covered to the app that has the field, when the
  keyboard begins to rise or leave. A text dialog is laid out in the middle of the screen; `DialogView::lift` moves its
  finished picture up on the keyboard's own curve, and touches are moved back by the same. On a low screen its body is cut
  to the lines that fit.
- **DR-HOST-10** (R-TEXT-6) While a field has the focus SDL's text input is on: `SDL_EVENT_TEXT_INPUT` is `hardware type`, and
  `host/HardwareKeys.h` names the editing keys. Home is then the start of the line; F1 is still Home.

- **DR-HOST-11** (R-HOST-9) `host/main.cpp`: `findDisplays` reads SDL's displays, `display report`
  hands them to the service, which keeps them as the setting `displays` (type `info`: `set` refuses
  it by name, `settingsText` leaves it out of the file). `chooseDisplay` turns `display` into an
  index; `placeWindow` moves the window (full screen: the display's bounds; a window: its centre).
  It runs after the settings are read, when `display` changes, and on SDL's display added/removed.
  On a Wayland desktop it asks for a full-screen window first — written from SDL's behaviour, not
  run on one. Tests: `test_the_display_and_autostart_settings` (core); the host path was driven
  once on SDL's dummy screen.
- **DR-HOST-12** (R-HOST-10) `writeAutostart` in `host/main.cpp`, called when `autostart` changes:
  the entry is written beside and renamed, or removed. `Exec` is `synos-session` next to the shell
  when it is there, else `synos-shell --fullscreen`. A headless shell touches the folder only when
  `SYNOS_AUTOSTART_DIR` names it. Test: `synos_shell_autostart` (`tests/autostart.sh`).
- **DR-HOST-13** (R-HOST-11) `host/main.cpp` calls `SDL_HideCursor` after `SDL_Init` when it runs full screen.

## Apps

- **DR-APP-6** (R-TEXT-2, R-KEYB-7) `FieldFocus`, `FieldMoved`, `FieldChanged`, `FieldBlur` from the app; `TextInsert`, `TextKey`,
  `FieldRelease`, `Keyboard` from the shell. A focus that is refused is answered with `FieldRelease`. The protocol
  stays version 1: an older app sends none of them and ignores the rest.
- **DR-APP-1** (R-APP-2) `protocol/Wire.h`: `Hello`, `Buffer` (+ one descriptor), `Commit`,
  `BackResult`, `Request`, `Notify`, `Finish` from the app; `Configure`, `FrameDone`, `Touch`,
  `Lifecycle`, `Back`, `ShellEvent` from the shell. Pixels are premultiplied ARGB32, native order.
  The shell copies a committed buffer on its next frame and sends `FrameDone` after presenting.
- **DR-APP-2** (R-APP-4) `Hello` is refused unless its task exists, its app id matches and no
  client already holds the task. A `Buffer` is mapped only if the file is at least `stride × height`.
- **DR-APP-3** (R-APP-5) `Request` is dispatched only for a client whose `AppInfo::system` is true;
  such a client receives every event except `gesture.*`, and the current settings and Live mode on attach.
- **DR-APP-5** (R-APP-5, R-TOAST-2, R-DIALOG-3) Any client may send `Toast` and `Dialog`, one `key=value`
  line for each field; the shell adds the `task` itself and ignores one in the payload. `DialogAnswer` is
  `name\nanswer`. `app.page` goes to the client of its task and to nobody else. In the SDK:
  `Context::toast`, `Context::ask`, `App::answered`.
- **DR-APP-4** (R-APP-6) `protocol/Channel.cpp` is the only file with `socket`, `sendmsg`,
  `SCM_RIGHTS` or `memfd_create`.
- **DR-SDK-1** (R-SDK-1..3) `arstro::app::run` (`sdk/App.cpp`): connects to `$SYNOS_SHELL_SOCKET`
  as `$SYNOS_TASK`, registers the fonts, sizes the root, feeds an `artboard::GestureRecognizer`
  (drag threshold 8 dp, no double-click), and draws when resumed, not awaiting `FrameDone`, and
  either continuous or within 700 ms of the last input, event or `invalidate()`.
- **DR-SDK-2** (R-SDK-4) `kit/`: `Theme.h` aliases `cosmo_v2::palette` and `font` and declares the
  touch metrics; `Widgets.h` has `Pressable`, `Tile`, `TouchSlider`, `ListRow`, `TouchScroll`,
  `IconButton`, `TextButton`. `TouchScroll` keeps its content out of the child list so a vertical
  drag that starts on a row becomes a scroll (Artboard does not bubble a captured drag — AB-7).
- **DR-SDK-3** (R-TEXT-1, R-KEYB-7) `kit/TextField.h` and `kit/InputFocus.h`: the field with the focus is one pointer for each process.
  Every turn `run` compares it with what the shell was last told. `TouchScroll` takes the keyboard's edge as the
  end of its viewport and travels until the field is clear of it. The caret beats for 12 s after the last key,
  then stays lit, so a field left alone draws nothing.
- **DR-SDK-4** (R-SDK-6) `Context::wakeEvery(ms)`, `watchFd(fd)`, `unwatchFd(fd)` and `App::tick(ctx)`. The beat is the timeout of the
  one `poll` in `run`, the descriptors are in it. Late beats are not made up for. Ticks come at least 4 ms
  apart when a descriptor is left unread. While paused both are looked at once a second, or on the beat if it is slower.

## Packages

- **DR-PKG-1** (R-PKG-1, R-PKG-2) `parseManifest` / `scanApps` / `defaultAppRoots` in
  `core/AppRegistry.cpp`. Roots: `$SYNOS_APPS`, else `userAppRoot()`
  (`$XDG_DATA_HOME/synos/apps`, by default `~/.local/share/synos/apps`), `installedAppRoot()`
  (DR-SYNOS-2), `/opt/synos/apps`; the first root to hold an id wins. A broken bundle is skipped and reported.
- **DR-PKG-2** (R-PKG-3..5) `pm/main.cpp`: `pack` (`tar -czf`), `install` (stage directory beside
  the destination → `readManifest` → rename; the old bundle is put back if the rename fails),
  `remove`, `list`, `info`. `tar` and `cp` are run with an argument vector, never through a shell.
  `readManifest` refuses a program or icon outside the bundle and a program that is not executable.

## Names, places, install

- **DR-SYNOS-1** (R-SYNOS-11) Targets `synos-shell`, `synos-cc`, `synos-pm`, `synos-app-settings`,
  `synos-app-clock`; static libraries `synos_shell_core`, `synos_kit`, `synos_app`; tests
  `synos_shell_*`. An app process gets `$SYNOS_SHELL_SOCKET`, `$SYNOS_TASK` and `$SYNOS_APP_ID`.
  Files and directories under an old name are not read.
- **DR-SYNOS-2** (R-SYNOS-12) `programDir()` is the directory of `/proc/self/exe`;
  `installedAppRoot()` is `../lib/synos/apps` from it. `ShellHost::spawn` puts `programDir()` first
  in the app's `PATH`. `synos-pm list` without `--root` scans every root of DR-PKG-1; `install` and
  `remove` without it use the first directory of `$SYNOS_APPS`, else `userAppRoot()`. —
  `core/Paths.cpp`, `pm/main.cpp`
- **DR-SYNOS-3** (R-SYNOS-12, R-SYNOS-8) Install rules, all `COMPONENT synos`: the three programs to
  `${CMAKE_INSTALL_BINDIR}`; `synos_bundle(<target> <id> <dir>)` puts a system app in
  `lib/synos/apps/<id>/` (`bin/<target>`, `manifest.synos`) and lays the same bundle in the build
  tree. No library is installed: they are static. — `CMakeLists.txt`
- **DR-SYNOS-4** (R-SYNOS-13) `runtimeDir()` makes the directory with mode 0700 and returns nothing
  if it is not a directory of this user's or, in `/tmp`, is open to others or a link; the mode of one
  that already exists is not changed. Without
  `--headless` and `--control`, `host/main.cpp` listens on `shell.sock` in it. `ShellHost` first
  connects to the path: if something answers it logs that and runs with no control socket. The app
  socket is `shell-apps-<pid>.sock` in the same directory. `synos_shell_relocate` (ctest) covers
  DR-SYNOS-2 and this entry from a copied tree with an empty environment.

## Added 2026-12-29

- **DR-LOG-1** (R-SYNOS-14, R-LOG-1..6) `svc/src/Log.cpp`: a directory of numbered files (`$SYNOS_LOG_DIR`, else
  `$XDG_STATE_HOME/synos/log`, else `~/.local/state/synos/log`), 32 parts of 512 MB together. Each program appends whole lines
  to the newest; a lock orders the moment a file is added and the oldest removed. A private runtime directory has no log unless it names one.
  `synos-cc log [-f] [-n <lines>] [<source>]`, `log path`. Suite `synos_svc_log`.
- **DR-BAR-3** (R-BAR-3) `ShellHost::pumpMachine` reads the batteries every 3 s and sends the command the bar's model is made from;
  `BatteryItem` in `host/Views.*` draws it. `--machine ROOT` reads under another root; headless reads nothing without it. Suite `synos_shell_machine`.
- **DR-PLUG-1** (R-PLUG-1..4) the same pump compares the kernel's sound cards, sequencer clients and V4L2 devices every 500 ms with the last ones.
  HDMI and Bluetooth come from the events of synos-video and synos-net (`host/Services.cpp`). `notify … show=1` makes the notification a short message too.
- **DR-NET-LINK-1** (R-SVCLINK-1) the shell's `wifi` and `bluetooth` settings follow synos-net's radios and set them; for 4 s after a change
  here an older report does not turn it back.
- **DR-NAV-3** (R-NAV-7) `Scene` keeps the strip's order from recents; a launch from home starts at the icon's place and is never given a sideways one.
- **DR-NAV-4** (R-NAV-8) `ShellHost::watchApps`: a `Ping` every 2 s to the running task, `Pong` from the SDK's loop. 5 s without one, and a main
  thread that worked less than a fifth of it (`/proc`), is `nav home` and a warning toast; 1.5 s when it was left before. An app that never
  answered once (an older SDK, one still starting) is not judged. Real time, by the monotonic clock.
- **DR-SDK-5** (R-SDK-7) `kit/Touch.h`: `TouchInput` (8 dp to begin, 40 dp/s to run on) and `Momentum` (friction 2.6 a second, stops under
  6 dp/s). `TouchInput` hands on **Fling before Up and Drop**: a `Segment` lets go of its captured child at Up, so in Artboard's own order a
  fling stayed at the root and no nested scroller ran on. `Momentum::keepDrawing` keeps an app drawing until all stand. Suite `synos_shell_keyboard`.
- **DR-TEXT-5** (R-TEXT-10) `Kind::Terminal` (`core/TextEdit.h`), `isTerminalKey`; `host/HardwareKeys.h` `terminalKey` names a key with its
  modifiers. `kit::TextField::type` and `key` are virtual; `apps/terminal/view/TerminalView.h` answers them.

## Not built (the intent exists, the code does not)

R-GEST-7 multi-touch · R-NAV-6 memory pressure · R-SDK-5 standalone window · R-PKG-6 signing and
confinement · R-PERF-3 the Pi measurement · R-PERF-4 present-on-change · R-PERF-5 GPU app drawing ·
R-SET-3 hardware back ends.
