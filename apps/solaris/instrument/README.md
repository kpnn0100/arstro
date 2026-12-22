# instrument/ — every arstro instrument and effect, one folder each

The user (2026-12-04): *"put all instrument and effect inside solaris folder under sub folder name instrument"*, then
*"make those instrument a source that can be build to vst3 and import to solaris as default so the structure is more
clear"*. Each folder is the WHOLE instrument: its sound, its device and parameters, its face, its VST3, its tests, its
docs and its skill. It is built from the DSP library's building blocks (`core/DigitalSignalProcessing`), which offers no
instrument of its own.

| folder | name | kind | plugin | skill |
|---|---|---|---|---|
| `pulsar/` (+ `app/`, the standalone) | `pulsar` | instrument | `ArstroPulsar.vst3` | `arstro.instrument.pulsar` |
| `drumfactory/` | `drumfactory` | instrument | `ArstroDrumFactory.vst3` | `arstro.instrument.drumfactory` |
| `trueposition/` | `trueposition` | effect | `ArstroTruePosition.vst3` | `arstro.instrument.trueposition` |
| `prism/` | `prism` | effect | `ArstroPrism.vst3` | `arstro.instrument.prism` |
| `entangle/` | `entangle` | effect (reverb) | `ArstroEntangle.vst3` | `arstro.instrument.entangle` |
| `venturi/` | `venturi` | effect (compressor) | `ArstroVenturi.vst3` | `arstro.instrument.venturi` |
| `grand/` | `grand` | instrument (physically modelled grand piano) | `ArstroGrand.vst3` | `arstro.instrument.grand` |
| `aether/` | `aether` | effect (vocal chain; built a module at a time — the Gate, Tune, De-ess, EQ, Compress, Warmth, Chorus, Harmony, Delay and Reverb so far) | `ArstroAether.vst3` | `arstro.instrument.aether` |

In each: `dsp/` (the sound; `README.md` its math) · `device/` (its parameters; `arstro::instrument::<name>()`) ·
`face/` (`<Name>Editor`, `<Name>InSolaris.h`, `<Name>InPlugin.h`) · `vst3/plugin.cmake` (its frozen ids) · `tests/` ·
`docs/` (`requirements.md`) · `.claude/skills/`.

**Default in Solaris:** `ARSTRO_INSTRUMENTS` in `CMakeLists.txt` lists them, in the order Solaris offers them; the
generated catalog (`DeviceRegistry::types()`, `find()`, `create()`) is linked into Solaris as `arstro_instruments`.
Each plugin links a catalog of its own instrument only.

```bash
cmake --build build -j 8                                   # every instrument, its plugin (build/vst3/), Solaris
cmake --build build --target vst3_install                  # the plugins → ~/.vst3
DISPLAY= ctest --test-dir build -R 'instrument|vst3|editor' # each instrument, the catalog, integration, the plugins
```

How an instrument is developed — new or changed — is the skill `arstro.instrument` (`.claude/skills/` here). What is
still to build for the Sugary Side remake, and the loop each one goes through, is the skill
`arstro.solaris.instrument.development.remaining`.
