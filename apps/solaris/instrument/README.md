# instrument/ — every arstro instrument and effect, as Solaris has it

The user (2026-12-04): *"put all instrument and effect inside solaris folder under sub folder name instrument"*.
Each folder holds everything Solaris has of one instrument — its face, its adapters (in Solaris, in its VST3 editor),
its design page, and its **skill**. Its SOUND is the DSP library's (`core/DigitalSignalProcessing`), never here.

| folder | registry | kind | face | adapters | skill |
|---|---|---|---|---|---|
| `pulsar/` | `pulsar` | instrument | `PulsarDeck` (also the standalone `apps/pulsar`'s) | `PulsarInSolaris.h` | `arstro.instrument.pulsar` |
| `drumfactory/` | `drumfactory` | instrument | `DrumFactoryEditor` | `DrumFactoryInSolaris.h`, `DrumFactoryInPlugin.h` | `arstro.instrument.drumfactory` |
| `trueposition/` | `trueposition` | effect | `TruePositionEditor` | `TruePositionInSolaris.h`, `TruePositionInPlugin.h` | `arstro.instrument.trueposition` |
| `prism/` | `prism` | effect | `PrismEditor` | `PrismInSolaris.h` | `arstro.instrument.prism` |

How an instrument is developed — new or changed — is the skill `arstro.instrument` (`.claude/skills/` here).
`<Name>InSolaris.h` is included by `app/widgets/DevicePanel.cpp` only; `<Name>InPlugin.h` by
`plugins/InstrumentEditor.cpp` only. Built into `solaris_app` (`app/CMakeLists.txt`); include as `"prism/PrismEditor.h"`.
