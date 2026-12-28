# arstro-shell — developing

Status is in [`PROGRESS.md`](PROGRESS.md). If this file and the ledger disagree, the ledger wins
and this file is the bug.

## Build and run

```sh
cmake -S . -B build && cmake --build build --target arstro-shell arstro-shell-cc arstro-pm -j
B=build/apps/synos

$B/arstro-shell --apps $B/bundles                          # a 1280x800 window; the mouse is a finger
$B/arstro-shell --display 1 --fullscreen --apps $B/bundles # cover the second display
$B/arstro-shell --size 800x480 --apps $B/bundles           # a 5" panel's pixels
$B/arstro-shell-cc api                                     # the grammar, events, settings, thresholds
```

Needs SDL3, Cairo and FreeType. Without SDL3 the host is skipped and everything else still builds.

## Drive it without touching it

```sh
$B/arstro-shell --control $XDG_RUNTIME_DIR/arstro-shell.sock --apps $B/bundles &
$B/arstro-shell-cc send $XDG_RUNTIME_DIR/arstro-shell.sock app launch arstro.clock
$B/arstro-shell-cc send $XDG_RUNTIME_DIR/arstro-shell.sock swipe 480 536 480 300 120   # dp
$B/arstro-shell-cc send $XDG_RUNTIME_DIR/arstro-shell.sock scene                       # live eased values
$B/arstro-shell-cc send $XDG_RUNTIME_DIR/arstro-shell.sock shot /tmp/frame.png
```

Headless, on a virtual clock, with the real app processes — what the tests use:

```sh
printf 'clock 09:41 Friday, 27 November\ntap 428 422\nwait 120\nshot mid.png\nwait 1200\nshot app.png\nstate\n' > s.script
$B/arstro-shell --headless --size 1920x1080 --script s.script --apps $B/bundles
```

Script and control lines are any service command plus the host verbs `state`, `scene`,
`tap x y`, `swipe x0 y0 x1 y1 ms`, `clock HH:MM date…`, `shot file.png`, `quit`; a script also has
`wait ms`. Coordinates are dp: a 1920×1080 output is 960×540 dp.

## Test

```sh
ctest --test-dir build -R arstro_shell --output-on-failure
```

`arstro_shell_core` (the service by text lines) · `arstro_shell_api_doc` (the committed API
document equals the generated one — after changing a table, regenerate with
`arstro-shell-cc api > docs/API.md; arstro-shell-cc api --json > docs/api.json`) ·
`arstro_shell_scene` (the motion law, measured) · `arstro_shell_live` (headless host, real apps) ·
`arstro_shell_pm` (pack, install, update, remove).

## Write an app

Copy `apps/clock/`: a `manifest.arstro`, one `App` subclass, `arstro::app::run`. Link `arstro_app`.
Sizes are dp; keep controls out of `ctx.insetTop` / `ctx.insetBottom`; return `true` from `back()`
only if you used it; call `ctx.setContinuous(true)` while something animates on its own. Draw with
`kit/` so the app is one of the family.

```sh
arstro-pm pack <bundle-dir>            # -> <id>-<version>.arstro
arstro-pm install <file.arstro>        # into ~/.local/share/arstro/apps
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
| `audio/` | `synos-audio` | devices, sample rate and buffer, routes, drop-outs — the PipeWire manager |
| `video/` | `synos-video` | sources, capture, raw `.arh`, coders as helper processes, takes, jobs |
| `guard/` | `synos-guard` | priorities, cores, processor speed, heat, Live mode's freeze; the numbers Monitor shows |
| `mcp/` | part of `synos-cc` | the MCP server over every service |
| `apps/<name>/` | `synos.<name>` bundle | system apps |
| `packaging/` | the `.deb`, units, session, `install.sh` | |

**Names.** Programs `synos-shell`, `synos-cc`, `synos-pm`, `synos-<service>`. Libraries
`synos_shell_core`, `synos_kit`, `synos_app`, `synos_svc`. Bundles `synos.<name>` with
`manifest.synos`; a package is `<id>-<version>.synos`. Tests `synos_<unit>_<what>`. C++ stays in
the family's `arstro::` namespace (`arstro::svc`, `arstro::audio`, …).

**Run time.** Sockets live in `$SYNOS_RUNTIME_DIR`, else `$XDG_RUNTIME_DIR/synos/`:
`shell.sock audio.sock video.sock clock.sock control.sock guard.sock` (a path must stay under 108
bytes). State that persists is under `$XDG_STATE_HOME/synos/<service>/`, settings under
`$XDG_CONFIG_HOME/synos/`. A write is never half a file (write beside, rename).

**Install.** Every target and bundle carries `COMPONENT synos` so the package holds synos and
nothing else of the suite: programs to `${CMAKE_INSTALL_BINDIR}`, system bundles to
`lib/synos/apps/<id>/`, data to `share/synos/`. Units and the session are `packaging/`'s.

**Documents per unit.** `<unit>/REQUIREMENTS.md` (intent, `R-<UNIT>-n`, written BEFORE the code),
`<unit>/docs/requirements.md` (as built, `DR-`), `<unit>/docs/API.md` + `api.json` generated by the
service itself with a ctest that fails on drift. Status is only in `docs/PROGRESS.md` here.

**On this development machine.** Build in your own directory (`cmake -S <repo> -B /dev/shm/synos-<you>
-G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS_DEBUG="-O2 -g"`, then build only your targets);
`/` is nearly full. Run tests with `DISPLAY=` — display `:1` is the founder's desktop and no window
may open there. **Never change the machine's own PipeWire graph, defaults, governor, cgroups or
network**: a test uses a fake back end or a private root (`--root <dir>`), and a live check only
reads. No `sudo`.
