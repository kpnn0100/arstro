# synos — architecture (the shell unit)

```
   host        SDL3 window · GPU · input · processes · sockets · files          knows everything
   ─────────────────────────────── seam ───────────────────────────────
   front ends  synos-shell (host/) · synos-cc · control socket · tests      peers, not layers
   ─────────────────────────────── seam ───────────────────────────────
   service     core/  Command in · Model + Event out                            THE shell
   ─────────────────────────────── seam: protocol/ ─────────────────────
   apps        separate processes: an Artboard tree + sdk/ + kit/
```

## Why it is shaped this way

**The shell owns the screen and is not a display server.** Only Arstro apps run (R-SCOPE-2), so
there is no Wayland to speak. An app draws into shared memory and commits; the shell copies that
into a texture. System gestures therefore need no bridge — every touch reaches the shell first —
and a transition is the shell moving textures it already has, whether the app is paused, slow or
gone.

**Two-stage drawing.** Artboard draws through Cairo, on the CPU. That is fine for a surface that
changes occasionally and too slow for a full-screen surface 60 times a second on a small board. So
each shell surface is drawn into a texture only when it changes, and the GPU composites textures
every frame (R-PERF-1). Motion lives in the compositor, content in Artboard.

**The scene is separate from both.** `Scene` is pure maths — springs in, poses out — with no SDL
and no Cairo, so the motion law is measured by a unit test rather than watched.

**Platform seams, two of them.** SDL3 (window, GPU, input) and `protocol/Channel` (socket, shared
memory). A Windows port replaces `Channel.cpp` and the fork/exec/reap in `ShellHost`.

## Threading

One thread per process. The shell's loop: read the app and control sockets → reap → read the services
→ `tick` if something ends by itself → play scripted
touches → advance views and scene → upload committed app frames → redraw stale layers → composite
→ present → send `FrameDone`. The service is not re-entrant: a command born inside an event
handler is deferred (`ShellHost::dispatch`).

## A frame of an app, end to end

```
finger ─▶ SDL ─▶ ShellHost::touch ─▶ service `touch` (Navigator: claim?) ─┬─ claimed ─▶ gesture in Model ─▶ Scene
                                                                          └─ not ─▶ Touch ─▶ app (sdk: GestureRecognizer ─▶ root)
app: advance · layout · render (Cairo ─▶ shm) ─▶ Commit ─▶ shell copies to texture ─▶ composite ─▶ present ─▶ FrameDone ─▶ app may draw again
```

## The shell and the services

```
synos-audio ┐ state --full, events            service report …
synos-video ├──────────────▶ ServiceLink ─────────────────────▶ ShellService ─▶ Model ─▶ cards, status bar
synos-clock │  (svc::Client,                                         │
synos-guard │   never waits) ◀── volume · play/stop · live on|off ◀──┘ setting.changed · service.send · live.changed
synos-net   ┘ Wi-Fi and Bluetooth on|off, both ways
```

The service never opens a socket: what a media service says reaches it as a command, and what it wants
said leaves it as an event. So every rule about Live mode, cards and transport is tested by text lines.

## Module map

| file | layer | what | requirement |
|---|---|---|---|
| `core/Model.h` | service | the observable model | R-CORE-1 |
| `core/Command.{h,cpp}` | service | command, event and setting tables; the text codec | R-CORE-2, R-CORE-3, R-SET-1 |
| `core/Navigator.{h,cpp}` | service | system gestures | R-GEST-1..6 |
| `core/ShellService.{h,cpp}` | service | the application; the API document | R-CORE-1..6, R-NAV-1..5 |
| `core/TextEdit.h` | service, kit | one line of text being edited: caret, selection, kinds | R-TEXT-1, R-TEXT-3 |
| `core/Keyboard.{h,cpp}` | service | the keyboard's layouts, where its keys are, what a finger does | R-KEYB-2..6 |
| `core/Media.{h,cpp}` | service | the words of the cards and the status bar; the beat carried forward | R-HOME-5, R-BAR-2 |
| `core/AppRegistry.{h,cpp}` | host-side helper | manifests, bundle roots | R-PKG-1, R-PKG-2 |
| `core/Paths.{h,cpp}` | host-side helper | where the programs, bundles, settings and sockets are | R-SYNOS-12, R-SYNOS-13 |
| `protocol/Wire.h` | seam | the app protocol's messages | R-APP-1..5 |
| `protocol/Channel.{h,cpp}` | seam | framing, descriptor passing, shared memory | R-APP-6 |
| `kit/Theme.h` | kit | tokens (aliases cosmo's) | R-UI-1, R-UI-2 |
| `kit/Draw.h` · `kit/IconTypes.h` | kit | rounded rect, measured text, icons | R-UI-1 |
| `kit/Widgets.h` | kit | touch controls | R-UI-3, R-SDK-4 |
| `kit/TextField.h` · `kit/InputFocus.h` | kit | the text field; who has the focus and where the keyboard begins | R-TEXT-1, R-KEYB-7 |
| `kit/Fonts.{h,cpp}` | kit | the embedded typeface | R-UI-4 |
| `kit/icons-src/` · `kit/icons-svg-to-header.py` | kit | icon sources and generator | R-SDK-4 |
| `sdk/App.{h,cpp}` | sdk | the app interface and run loop | R-SDK-1..3, R-SDK-6 |
| `host/Scene.{h,cpp}` | front end | poses and springs | R-ANIM-1..5, R-NAV-3 |
| `host/Poses.h` | front end | how a toast, a dialog, the keyboard, the lock and the hold bar move: time in, pose out | R-ANIM |
| `host/Views.{h,cpp}` | front end | home and its cards, status bar, quick panel | R-HOME, R-BAR, R-SHADE |
| `host/Overlays.{h,cpp}` | front end | toast, dialog, lock screen | R-TOAST, R-DIALOG, R-LOCK |
| `host/KeyboardView.{h,cpp}` | front end | the keyboard's sheet, the letter over the finger, the other letters | R-KEYB-1, R-KEYB-8 |
| `host/HardwareKeys.h` | front end | a real key's name | R-TEXT-6 |
| `host/Services.{h,cpp}` | front end | the clients of synos-audio, -video, -clock and -guard | R-SVCLINK, R-LIVE-5 |
| `host/ShellHost.{h,cpp}` | front end | compositor, input routing, app server, control socket | R-HOST-1..8, R-PERF-1..2 |
| `host/main.cpp` | host | window or headless; the script runner | R-HOST-2, R-CORE-5 |
| `cli/main.cpp` | front end | `synos-cc` | R-CORE-4, R-CORE-5 |
| `pm/main.cpp` | tool | `synos-pm` | R-PKG-3..5 |
| `apps/clock/` | app | the example app | R-SDK-1 |
| `apps/settings/main.cpp` | app | Settings: pages, navigation, the event parser | R-SET-2 |
| `apps/settings/Controls.h` | app | Card, Block, Segmented, Swatches, Note | R-SET-2, R-UI-3 |
| `tests/coreTests.cpp` | test | L2: the service by text lines; API drift | R-CORE, R-GEST, R-NAV |
| `tests/sceneTests.cpp` | test | the motion law, measured | R-ANIM |
| `tests/keyboardTests.cpp` | test | L2: text, layouts, fingers, focus, secrecy, the kit's field, the motion | R-TEXT, R-KEYB |
| `tests/typing.py` · `tests/fieldsApp.cpp` · `tests/wakeApp.cpp` | test | L5: real apps typed into and woken | R-TEXT, R-KEYB, R-SDK-6 |
| `tests/live.sh` · `tests/pm.sh` | test | L5 headless with real apps; the package round trip | R-APP, R-PKG |
| `tests/services.py` · `tests/fakeService.cpp` · `tests/askApp.cpp` | test | the host beside stand-in services, an agent, and an app that asks | R-SVCLINK, R-LIVE, R-AGENT, R-DIALOG |
| `tests/relocate.sh` | test | an installed tree in any prefix, with an empty environment | R-SYNOS-12, R-SYNOS-13 |

The class diagram is [`architecture.puml`](architecture.puml).
