# synos — requirements (as-built tier)

What the code contractually does **today**. Descriptive, present tense. An entry is current or it
is a bug. Each cites the intent it serves in [`../REQUIREMENTS.md`](../REQUIREMENTS.md). Anchors
are a file and a symbol, so they survive an edit above them.

## Service

- **DR-CORE-1** (R-CORE-1) `ShellService` holds a `Model` of plain data and a `Navigator`. It has
  no include of SDL, Cairo or Artboard, reads no file and forks nothing: `task.spawn`, `task.kill`
  and `task.back` are events the host acts on. Installed apps arrive through an injected `Scanner`.
  — `core/ShellService.h`
- **DR-CORE-2** (R-CORE-2) `commandSpecs()` is one table of 32 kinds, each with a name, an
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
- **DR-HOST-5** (R-HOST-5, R-HOST-6) `tap`, `hold` and `swipe` queue samples that `frame()` feeds to
  `ShellHost::touch`. `scene` prints zoom, home, shade, scroll, lock, hold, toast, dialog, scale and
  every card pose.
- **DR-HOST-6** (R-HOST-8) Left mouse button = one finger (SDL also synthesises these from a real
  touch). Esc back · Home/F1 home · F2 recents · F3 shade · Ctrl+Q quit.
- **DR-HOST-7** Touch routing: every sample goes to the service first; an unclaimed press is
  captured by the dialog, the shade (if open), a Home card, Home, the recents row, or the focused app, by state. A claim
  cancels the captured target — an Up far off screen for a view, `TouchPhase::Cancel` for an app.

## Apps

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

## Not built (the intent exists, the code does not)

R-GEST-7 multi-touch · R-NAV-6 memory pressure · R-SDK-5 standalone window · R-PKG-6 signing and
confinement · R-PERF-3 the Pi measurement · R-PERF-4 present-on-change · R-PERF-5 GPU app drawing ·
R-SET-3 hardware back ends.
