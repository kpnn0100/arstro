# Arstro

**Top technical for art.**

Arstro is an indie project founded by **Nam Doan** ([@kpnn0100](https://github.com/kpnn0100)).
It builds the technical foundation that creative software stands on — a 2D rendering and UI
framework, a DSP engine, and an image-processing engine — and then builds real creative
applications on top of them.

The name is *art* + *astro*: using art to reach for the star — the dream — and getting there by
precise engineering, the way you reach a star in a spaceship. Ambition is the destination;
precision is the vehicle. The apps are named for what's out there: cosmo, pulsar, genesis,
solaris, interstellar.

## The core libraries

The three libraries under [`core/`](core/) are the point of the project. Each is headless,
dependency-light, and usable on its own.

| Library | What it is |
|---|---|
| [`core/Artboard`](core/Artboard/) | A **platform-free 2D drawing and UI framework**. Your app builds a scene of drawables and a tree of interactive segments against one abstract surface; a thin adapter renders it to a real device. The core contains no platform code — it is a HAL for graphics and input. Adapters exist for web (Canvas2D), native (Cairo), and test (a recording target). |
| [`core/DigitalSignalProcessing`](core/DigitalSignalProcessing/) | The **DSP / synth engine** (namespace `arstro`). Composable signal processors, generators, filters, effects and reverb, all channel-aware and driven by one shared audio config. Includes a physical-modelling piano. |
| [`core/ImageProcessing`](core/ImageProcessing/) | The **image edit engine** — the image-domain mirror of the DSP library. Parameters in, pixels out: tone, colour, masks, detail, transforms, with CPU and GPU compute backends. UI-free and codec-free, so it compiles natively and to WebAssembly. |

An Arstro **app is platform-free**: it depends only on these libraries and renders through an
adapter, so it adapts to any screen or OS the same way a driver adapts to hardware.

## The applications

| App | What it is | State |
|---|---|---|
| [`apps/cosmo`](apps/cosmo/) | Professional photo editor | **Building** — Linux desktop, plus an Android build path |
| [`apps/genesis`](apps/genesis/) | Animation designer whose deliverable is source code — draw a control, bind its geometry, and it emits a `.h`/`.cpp` pair that compiles against Artboard | **Building** — editor, CLI and core |
| [`apps/pulsar`](apps/pulsar/) | Analog synthesiser — the DSP library's `pulsar` (a virtual-analog voice through its own effects rack) with a hardware-style face and a keybed; the same instrument as the `ArstroPulsar.vst3` plugin and as Solaris's Pulsar | **Building** — Linux desktop, a VST3 plugin, and a shell front end (`pulsar render`) |
| [`apps/launcher`](apps/launcher/) | An Android-style touch shell for GNOME and KDE Plasma, drawn entirely with Artboard | **Building** — milestones code-complete, live-desktop verification pending |
| [`apps/arstrobench`](apps/arstrobench/) | Benchmark that answers "can this computer run cosmo?" — times the image pipeline and the signal pipeline, scores each as `1/seconds`, and reports the chip, RAM and OS it measured | **Building** — Linux and Windows desktop |
| [`apps/solaris`](apps/solaris/) | Digital audio workstation | **Spec only** — no code yet |
| [`apps/interstellar`](apps/interstellar/) | Professional video editor: cuts and composites, and **hosts a live Cosmo project as its colour authority** — colour is graded in the rack, the timeline only cuts, and every parameter is addressable, automatable and bindable to a calculation | **Spec only** — no code yet; [fully specified](apps/interstellar/docs/) |

[`examples/`](examples/) holds small demos — `scope`, `studio`, `synth`, `piano`, `ui_demo` —
kept deliberately minimal as references for building an app on the stack.

The long-term plan is a creative suite that shares one project model, version control and
resource pool, so a project made in one app can be embedded live into another. See
[docs/vision.md](docs/vision.md) for the overview and [docs/shared-core.md](docs/shared-core.md)
for the shared **Nebula** core.

## Layout

```
arstro/
├── core/          the libraries — Artboard, DigitalSignalProcessing, ImageProcessing
├── apps/          the applications — cosmo, genesis, pulsar, launcher, arstrobench, solaris, interstellar
├── examples/      small demos built on the stack
├── docs/          suite vision and shared-core design
└── cmk            CLI over CMake: list targets, build or run one (cmk.cmd on Windows)
```

## Build

Clone with submodules:

```bash
git clone --recurse-submodules https://github.com/kpnn0100/arstro.git
# or, after a plain clone:
git submodule update --init --recursive
```

Everything at once, via CMake:

```bash
cmake -S . -B build && cmake --build build -j
ctest --test-dir build            # all libraries' and apps' tests
```

Or one target at a time via `./cmk`, a thin CLI over the same CMake build (configures
on first use, reconfigures when a `CMakeLists.txt` changes):

```bash
./cmk list                        # every executable and library, with its source dir
./cmk list cosmo                  # filter by substring or glob ('*_tests')
./cmk build cosmo cosmo-cc        # build just those targets
./cmk run interstellar -- clip.mp4  # build an executable, then run it with args
./cmk test -R artboard            # build all, then ctest (extra args go to ctest)
./cmk --debug build cosmo         # Debug build in build-debug/
```

On Windows, run `.\cmk ...` from PowerShell or cmd (`cmk.cmd` puts the MSYS2 MinGW64
toolchain on PATH, then runs the same script).

See [DEVELOPMENT.md](DEVELOPMENT.md) for the app-creation workflow, build targets, and
submodule upgrade steps.

## Repos

Each core library is developed in its own repository and can be used without the rest of Arstro.

| Path | Remote | Linked as |
|------|--------|-----------|
| (this) | https://github.com/kpnn0100/arstro.git | — |
| `core/Artboard/` | https://github.com/kpnn0100/artboard.git | submodule |
| `core/DigitalSignalProcessing/` | https://github.com/kpnn0100/DigitalSignalProcessing.git | submodule |
| `core/ImageProcessing/` | https://github.com/kpnn0100/ImageProcessing.git | vendored — its sources are committed into this repo directly, so a plain clone already has it |

## Licence

GNU Lesser General Public License v2.1 ([LICENSE](LICENSE)) © 2025 Nam Doan
([@kpnn0100](https://github.com/kpnn0100)).

The core libraries may be linked into closed-source applications; changes to the libraries
themselves must be published under the same terms. Artboard and DigitalSignalProcessing were
previously published under the MIT License — those earlier releases remain available under MIT.

Third-party code keeps its own licence: `core/ImageProcessing/lib/LibRaw` is vendored LibRaw,
dual-licensed CDDL / LGPL-2.1.
