# Pulsar — an analog synthesiser

Pulsar is one instrument in three places:

| where | what it is |
|---|---|
| **this application** (`pulsar`) | the synth on its own: its hardware face, a keybed, presets, sound through the sound server, a MIDI keyboard |
| **a VST3 plugin** (`ArstroPulsar.vst3`, listed as "Pulsar by arstro") | the same instrument and the same face inside any VST3 host |
| **Solaris** (`clip add --instrument pulsar`) | the same instrument on a strip of the DAW, every parameter an address |

All three play the DSP library's registry device `pulsar`:

- **the voice** — the analog synth's: two alias-free oscillators with the JP-8000's seven-voice unison, a sub, noise, a
  four-pole ladder, three envelopes, a beat-locked LFO, mono / legato glide;
- **a wavetable layer** beside it — seven tables, a position the envelope or the matrix moves, its own unison and filter;
- **a rack of thirteen effects**, each with a switch, in this order: Distortion · Crusher · Vowel · FX Filter ·
  Multiband · Pump · Phaser · Flanger · Chorus · Delay · Reverb · Tone · Width;
- **a modulation matrix** — eight slots; sources LFO 1 … 3, Env 1 … 3, Macro 1 … 4 and the mod wheel; a destination is
  any continuous parameter. **Drag an Env or LFO tab onto a knob** to connect them; the knob's cyan dot is the
  amount (drag it; double-click to disconnect).

The face has four pages — **Main · Voice · Matrix · FX** — in a fixed design; the window is one size. No sound lives in this directory. The face is Solaris's generated instrument panel in its Hardware
skin, so a parameter the DSP library adds appears here with no code.

- What it must do: [`REQUIREMENTS.md`](REQUIREMENTS.md) · what it does today: [`docs/requirements.md`](docs/requirements.md)
  · status: [`docs/PROGRESS.md`](docs/PROGRESS.md)
- The sound: `core/DigitalSignalProcessing/src/instrument/README.md` (## AnalogSynth, ## Pulsar) · the plugin:
  `core/DigitalSignalProcessing/apps/vst3/README.md` · the face: Solaris R-UI-19

## Build, test, run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j     # from the repository's root
ctest --test-dir build -R 'pulsar|vst3|^unit$'                               # engine, window, plugin, the DSP library
build/apps/pulsar/pulsar                                                      # the window
cmake --build build --target vst3_install                                     # the plugin → ~/.vst3/ArstroPulsar.vst3
```

The window needs GTK3 and `libpulse-simple` (and ALSA for MIDI); the face needs Solaris's instrument editor, which
needs the VST3 SDK (`~/sdk/vst3sdk`) and X11. Without them the engine and its tests still build.

## Playing it

| | |
|---|---|
| the keybed | click or slide; struck harder toward a key's front |
| computer keys | `A W S E D F T G Y H U J K O L P` — an octave and a half from the deck's octave; `Z` / `X` the octave |
| a MIDI keyboard | every ALSA keyboard is connected when the window opens: notes, the pitch wheel, the mod wheel |
| presets | click the preset's name for the browser (folders by genre); or the ◀ ▶ steps beside it, or `,` / `.` — the presets Solaris ships for `pulsar` (`apps/solaris/presets/pulsar`), then your own (`~/.local/share/solaris/presets/pulsar`, where Solaris's `preset save` writes) |
| tempo | `-` and `=` — the LFO's and the Pump's beat (shown beside the preset) |
| an LFO's shape | pick one, or double-click its display and draw: drag a point, double-click to add or remove one |
| the wheels | pitch (springs back) and modulation, left of the keys |
| a knob | drag up / down (Shift: finer), double-click for its default; a switch: click a key |

## The compact layout (a small touch screen)

The gear — on the nameplate, before the page tabs — opens **Layout: Full · Compact** (and the tempo). Compact is
800 × 480 with no keybed: play it from a MIDI keyboard. The choice is remembered (`~/.config/pulsar/settings`).

| | |
|---|---|
| start in it | `pulsar --layout compact` (once; the gear's choice is what is remembered) · `--fullscreen` fills the screen, the layout scales |
| PLAY | the pad: cutoff across, resonance up · eight knobs: Attack, Release, Glide, Volume, Drive, Filter Env, Delay, Reverb (an effect's knob at nothing switches it off) |
| EDIT | a tab along the bottom (Osc, Wave, Filter, Env, LFO, Matrix, FX, Voice), then a group, then its switches and knobs — every parameter |
| a knob | drag up / down anywhere on it; tap twice for its default · a long choice: the steps either side, or drag sideways |
| presets | ◀ ▶, or the name for the browser: a folder, then tap a preset (the browser stays; tap the name again to shut it) · SAVE writes over your own, makes "<name> 2" of a shipped one · SAVE AS NEW always makes a copy |
| not here | drawing an LFO's curve, typing a preset's name: the full layout |

## From a shell (no window)

```bash
pulsar params                                             # every parameter: name, range, default, unit
pulsar presets
pulsar render --out chord.wav --preset "apps/solaris/presets/pulsar/FB Supersaw Chords.slpreset" \
              --notes 57,60,64 --hold 2 --seconds 4 --bpm 150 --set reverb.mix=0.3
pulsar shot --out pulsar.png                              # the window drawn into a picture
pulsar shot --out c.png --layout compact --screen edit --tab 6 --group 4   # the compact layout: play | edit | presets | settings
```

A name or a value Pulsar does not have is refused naming it (exit 3) — never accepted quietly. For a whole song,
automation and formulas on its parameters, use Solaris (`solaris-cc`), where Pulsar is a device like any other.
