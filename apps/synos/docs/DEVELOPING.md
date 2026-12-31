# synos — developing

Status is in [`PROGRESS.md`](PROGRESS.md). If this file and the ledger disagree, the ledger wins
and this file is the bug.

## Build and run

```sh
cmake -S . -B build && cmake --build build --target synos-shell synos-cc synos-pm -j
B=build/apps/synos

$B/synos-shell --apps $B/bundles                          # a 1280x800 window; the mouse is a finger
$B/synos-shell --display 1 --fullscreen --apps $B/bundles # cover the second display
$B/synos-shell --size 800x480 --apps $B/bundles           # a 5" panel's pixels
$B/synos-cc shell api                                     # the grammar, events, settings, thresholds
```

Needs SDL3, Cairo and FreeType. Without SDL3 the host is skipped and everything else still builds.

## Drive it without touching it

```sh
$B/synos-shell --apps $B/bundles &     # a shell with a screen listens on shell.sock by itself
$B/synos-cc send $XDG_RUNTIME_DIR/synos/shell.sock app launch synos.clock
$B/synos-cc send $XDG_RUNTIME_DIR/synos/shell.sock swipe 480 536 480 300 120   # dp
$B/synos-cc send $XDG_RUNTIME_DIR/synos/shell.sock scene                       # live eased values
$B/synos-cc send $XDG_RUNTIME_DIR/synos/shell.sock shot /tmp/frame.png
```

Headless, on a virtual clock, with the real app processes — what the tests use:

```sh
printf 'clock 09:41 Friday, 27 November\ntap 68 235\nwait 120\nshot mid.png\nwait 1200\nshot app.png\nstate\n' > s.script
$B/synos-shell --headless --size 1920x1080 --script s.script --apps $B/bundles
```

Script and control lines are any service command plus the host verbs (`docs/API.md`, *Verbs of a
running shell*): `state`, `get`, `scene`, `tap x y`, `hold x y ms`, `swipe x0 y0 x1 y1 ms`,
`clock HH:MM date…`, `shot file.png`, `watch`, `quit`; a script also has `wait ms`. Coordinates are dp: a
1920×1080 output is 960×540 dp, and a screen whose short side is 800 pixels or less is one dp to the pixel.

`--services <dir>` says where the media services' sockets are. A shell with a screen looks in the runtime
directory; **a headless one looks nowhere unless told**, so its cards say "Not running". To see them
filled, start stand-ins (`tests/fakeService.cpp`) or real services in a private directory:

```sh
D=$(mktemp -d); $B/synos_shell_fake_service clock $D & $B/synos_shell_fake_service audio $D xruns=2 &
$B/synos-shell --headless --size 1280x800 --script s.script --apps $B/bundles --services $D
```

**A program that acts for an agent** puts `--origin agent ` in front of every line and sends `agent attach`
once on the connection it keeps open. In Live mode its lines that change something are refused:
`error: <command> refused reason=live (…)`.

## Test

```sh
ctest --test-dir build -R synos_shell --output-on-failure
```

`synos_shell_core` (the service by text lines) · `synos_shell_api_doc` (the committed API
document equals the generated one — after changing a table, regenerate with
`synos-cc shell api > docs/API.md; synos-cc shell api --json > docs/api.json`, with no shell running) ·
`synos_shell_scene` (the motion law, measured) · `synos_shell_live` (headless host, real apps) ·
`synos_shell_pm` (pack, install, update, remove) · `synos_shell_relocate` (an installed tree in any
prefix, with an empty environment) · `synos_shell_services` (the host beside stand-in services: they
come, stop and restart; the guard, the volume, the transport, an agent, an app's dialog) ·
`synos_shell_keyboard` (the text field and the keyboard, measured) · `synos_shell_typing` (real apps, typed into
and woken).

## Write an app

Copy `apps/clock/`: a `manifest.synos`, one `App` subclass, `arstro::app::run`. Link `synos_app`.
Sizes are dp; keep controls out of `ctx.insetTop` / `ctx.insetBottom`; return `true` from `back()`
only if you used it; call `ctx.setContinuous(true)` while something animates on its own. Draw with
`kit/` so the app is one of the family. `category = sound | picture | system` in the manifest is its group
on Home. While the app is in front, `ctx.toast(text)` shows a line and `ctx.ask({…})` a dialog, answered in
`answered(name, answer)`. `shellEvent("app.page … page=audio")` says which page it was opened at.

An app that has to look at something by itself (a level, a service's socket) does not draw for that:

```cpp
ctx.wakeEvery(50);        // tick() every 50 ms; 0 stops it
ctx.watchFd(socket);      // tick() when there is something to read; unwatchFd() before you close it
void tick(app::Context &ctx) override { if (readAll()) ctx.invalidate(); }   // no frame unless you ask
```

While the app is not in front `tick` comes at most once a second. Read all there is, without blocking.

**Work with a deadline says so by its thread's name** (R-GUARD-20): `rt::beginWork(rt::Role::Audio, "looper")` first thing in the
thread (`guard/include/rt/Rt.h`, a header, nothing to link) names it `audio:looper`. While such a thread lives the guard keeps the fast
cores for it; `video:capture` does the same for a camera. Start it when you play and end it when you stop. Threads
without a name, and programs an app starts, go to the small cores meanwhile; the app's screen keeps its own.

An app that wants the fingers themselves (a timeline that scrolls and zooms) overrides `bool finger(const Finger &)`:
the first two, every sample. Return true and no gesture is made of them. `apps/solaris/synos/Hands.h` is an example.

### Use a text field

```cpp
#include "TextField.h"
auto name = std::make_shared<kit::TextField>();   // 48 dp high; you set x, y and width
name->placeholder = "Device name";
name->setKind(kit::TextField::Kind::Plain);       // Plain, Password, Number, Email, Url
name->enter = kit::TextField::Enter::Next;        // Done, Next, Search, Go: the word on the enter key
name->next = email;                               // where Next goes
name->setMaxLength(32);
name->onChange = [&](const std::string &s) { … }; // the person's changes, not setText()
name->onEnter = [&] { save(name->text()); };
```

That is all: a tap takes the focus, the keyboard rises, and a `TouchScroll` around the field brings it above the
keyboard. What does not scroll can move by `ctx.keyboard` (dp covered, eased). A page that goes away calls
`blur()`. A password reaches your app only. For one text and nothing else, ask the shell:

```cpp
app::Context::Question q;
q.name = "wifi"; q.title = "Studio 5G"; q.ok = "Join";
q.asksText = true; q.kind = text::Kind::Password;
ctx.ask(q);                                       // answeredText("wifi", text), or answered("wifi", "cancel")
```

Try it without a finger: `keyboard type "hello"`, `keyboard key enter`, then `state` (`text.value=`).
A new layout is one entry in `keyLayouts()` (`core/Keyboard.cpp`) and its name in the setting `keyboard-layout`.

```sh
synos-pm pack <bundle-dir>            # -> <id>-<version>.synos
synos-pm install <file.synos>         # into ~/.local/share/synos/apps
```

## Which document decides what

| question | the file that decides |
|---|---|
| What was asked for, and why? | `REQUIREMENTS.md` |
| What does the code do today? | `docs/requirements.md` |
| What is done, and what is next? | `docs/PROGRESS.md` |
| Which commands, events, settings and thresholds exist? | `docs/API.md` (generated — never edit) |
| Where does a behaviour belong? Which file is which? | `docs/architecture.md` |
| How should it look and move? | `arstro.rule.design`, `arstro.rule.animation`; the values in `kit/Theme.h` |
| How do I build, run, drive and test it? | this file |

## Units and conventions (R-SYNOS-6…10) — read before adding anything

synos is this folder. The shell is the original unit (`core/ host/ protocol/ sdk/ kit/ pm/ cli/
apps/`). Every other part is **its own folder with its own `CMakeLists.txt`**, picked up by the
`foreach(unit …)` at the end of `apps/synos/CMakeLists.txt` — nobody edits that file to add a unit.

| folder | builds | what |
|---|---|---|
| `svc/` | `synos_svc` | the shape every service shares: spec tables → API document, text codec, control socket, client |
| `clock/` | `synos-clock` | one tempo and transport for the machine; a shared page apps read |
| `control/` | `synos-control` | MIDI devices and routing (ALSA sequencer), clock out |
| `net/` | `synos-net` | Wi-Fi (NetworkManager) and Bluetooth (BlueZ): list, scan, connect, pair |
| `audio/` | `synos-audio` | devices, sample rate and buffer, routes, drop-outs — the PipeWire manager |
| `video/` | `synos-video` | sources, capture, raw `.arh`, coders as helper processes, takes, jobs |
| `guard/` | `synos-guard` | priorities, cores, processor speed, heat, Live mode's freeze; the numbers Monitor shows |
| `mcp/` | part of `synos-cc` | the MCP server over every service |
| `apps/<name>/` | `synos.<name>` bundle | system apps |
| `packaging/` | the `.deb`, units, session, `install.sh` | |

**Names.** Programs `synos-shell`, `synos-cc`, `synos-pm`, `synos-<service>`. Libraries
`synos_shell_core`, `synos_kit`, `synos_app`, `synos_svc`. A system app's program is
`synos-app-<name>` (`synos-clock` is the tempo service, not the Clock app). Bundles `synos.<name>` with
`manifest.synos`; a package is `<id>-<version>.synos`. Tests `synos_<unit>_<what>`. C++ stays in
the family's `arstro::` namespace (`arstro::svc`, `arstro::audio`, …).

**Run time.** Sockets live in `$SYNOS_RUNTIME_DIR`, else `$XDG_RUNTIME_DIR/synos/`:
`shell.sock audio.sock video.sock clock.sock control.sock guard.sock net.sock` (a path must stay under 108
bytes). State that persists is under `$XDG_STATE_HOME/synos/<service>/`, settings under
`$XDG_CONFIG_HOME/synos/`. A write is never half a file (write beside, rename).

**Install.** Every target and bundle carries `COMPONENT synos` so the package holds synos and
nothing else of the suite: programs to `${CMAKE_INSTALL_BINDIR}`, system bundles to
`lib/synos/apps/<id>/`, data to `share/synos/`. Units and the session are `packaging/`'s.
A system app's `CMakeLists.txt` calls `synos_bundle(<target> synos.<name> ${CMAKE_CURRENT_SOURCE_DIR})`,
which builds the bundle and installs it. An installed tree finds its own apps in
`<prefix>/lib/synos/apps`, from where the program itself is (R-SYNOS-12).

```sh
DESTDIR=/dev/shm/root cmake --install <build> --component synos --prefix /usr
```

**Documents per unit.** `<unit>/REQUIREMENTS.md` (intent, `R-<UNIT>-n`, written BEFORE the code),
`<unit>/docs/requirements.md` (as built, `DR-`), `<unit>/docs/API.md` + `api.json` generated by the
service itself with a ctest that fails on drift. Status is only in `docs/PROGRESS.md` here.

**On this development machine.** Build in your own directory (`cmake -S <repo> -B /dev/shm/synos-<you>
-G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS_DEBUG="-O2 -g"`, then build only your targets);
`/` is nearly full. Run tests with `DISPLAY=` — display `:1` is the founder's desktop and no window
may open there. **Never change the machine's own PipeWire graph, defaults, governor, cgroups or
network**: a test uses a fake back end or a private root (`--root <dir>`), and a live check only
reads. No `sudo`.

## Contracts between units — the model keys others read

Written 2026-12-28 so units built at the same time meet. A unit may add keys; it may not rename
these. Every service is built on `svc/` (read `svc/README.md` first) and also carries
`available` (boolean) and `reason` (text, empty when available) per R-SYNOS-9.

| service | keys the shell, Settings, Monitor and the agent read |
|---|---|
| `shell` | `live` `locked` (boolean), `agent` (how many) — **the shell owns Live mode**; it tells `guard` (`live on|off`) and everything else reads it from the shell |
| `clock` | `bpm` `playing` `bar` `beat` `signature` `source` (`internal` \| `midi`) |
| `control` | list `ports` (id, name, direction), list `routes` (from, to), `clock_out` |
| `audio` | `backend` (`pipewire` \| `fake` \| `none`) `rate_now` `quantum_now` (in force; `rate` `quantum` are what was asked) `latency_ms` `xruns` `output` `input`; lists `devices`, `nodes`, `links` |
| `video` | `recording` `source` `width` `height` `fps` `elapsed_s` `disk_free_gb`; lists `sources`, `takes`, `jobs` |
| `guard` | `live` `cpu_percent` `temp_c` `governor` `rt_granted` `mem_used_mb` `mem_total_mb` `disk_free_gb`; list `threads` |

A client that finds a service missing shows "not running" and carries on; no unit may fail because
another is absent.
