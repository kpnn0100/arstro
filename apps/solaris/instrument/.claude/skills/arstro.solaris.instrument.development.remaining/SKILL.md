---
name: arstro.solaris.instrument.development.remaining
description: Use when the user asks what is left to build to open / remake their song Sugary Side in Solaris, which effect or instrument to do next, or when one of them is chosen, designed, built, tested or accepted. Holds THE list of effects and instruments the Sugary Side FL Studio project uses and the state of each in Solaris (accepted, built awaiting the user's test, to do, needs the user's input, not needed), and the user's six-step loop — tell what is left → the user chooses → design options on localhost → the user chooses a design, then build → the user tests and accepts → write it here. Update this file at every step. Invoke for "what is left", "what effect next", "list remaining", "sugary side", "I accept Prism", "next effect".
---

# arstro.solaris.instrument.development.remaining — what Sugary Side still needs

The user's goal (2026-12-04): **open and remake their song Sugary Side in Solaris** — the FL Studio project
`/home/namdln/1.workspace/m.yspace/music/sugaryside-20261204T014709Z-1-001/sugaryside/sugaryside.flp` (170 BPM, A major /
F♯ minor, 167.5 bars; read with PyFLP — a venv with `pyflp` was in the session scratchpad; recreate one if it is gone:
`python3 -m venv v && v/bin/pip install pyflp`, then read `p.mixer` inserts' `slots` and `p.channels`).

**This file is the record of what is left.** Read it before answering "what is left"; change it at every step of the loop.

## The loop — the user's order (2026-12-04, their words: *"the order is: tell me what is left · i choose what to implement ·
## you design show me design option in local host · i choose design, you implement · i test and accept · you write to doc
## so you know what left to implement"*)

| step | who | what you do |
|---|---|---|
| 1. **Tell what is left** | you | From the table below: every row not ✅, grouped by state, the 📋 rows in the suggested order with how much of the song each one unlocks (the inserts it sits on). Short. Then stop — the choice is theirs. |
| 2. **The user chooses** | user | Mark the row 🎨 **designing**, dated. Ask nothing they already answered. |
| 3. **Design options on localhost** | you | Load `arstro.instrument` (§3.1): a live page `apps/solaris/instrument/<name>/docs/design-options.html`, three or four options sharing one state, Arstro tokens, served on 127.0.0.1, checked headless; recommend one; list what you assumed. Never publish it. **Build nothing yet.** |
| 4. **The user chooses a design → you build** | both | Mark 🔨 **building** with the option picked and the features they added. Build it the `arstro.instrument` way: its folder, its sound from the DSP building blocks, its device, its face, its VST3, its tests, its skill; commit and push. Then mark 🧪 **built — awaiting your test**, with how to try it (the menu, the window, the plugin). |
| 5. **The user tests and accepts** | user | They try it by hand / by ear. A change they ask for goes back to step 4 (the row stays 🔨 / 🧪). Only their word moves a row to ✅. |
| 6. **Write it here** | you | Mark ✅ **accepted**, dated, with the commit; move anything they deferred into "Open" of the instrument's own skill. Commit this file. |

States: ✅ accepted · 🧪 built, awaiting the user's test · 🔨 building · 🎨 designing · 📋 to do · ❓ needs the user's input ·
➖ not needed to open the song.

## What Sugary Side uses, and where Solaris is

Read from the project 2026-12-04: 139 channels (about 65 used), 75 mixer inserts. Counts are inserts / channels using it.

### Effects

| FL Studio plugin | used on | Solaris answer | state | note |
|---|---|---|---|---|
| Fruity Parametric EQ 2 ×≈49, FabFilter Pro-Q 3 ×5 (master ×2) | nearly every insert; 9 Pro-Q band-frequency automations | **Prism** (`prism`) | 🧪 built 2026-12-04 — awaiting your test | window, IIR/FIR, mid/side, spectrum, right-click menus, `ArstroPrism.vst3`; automate `dv_n.bandN.freq` |
| TruePosition ×2 (ins 10, 38) | a pad, a snare | **True Position** (`trueposition`) | 🧪 built 2026-12-04 — awaiting your test | the user's own plugin, ported; the head-shadow choice is still theirs (its skill) |
| Fruity Peak Controller ×1 (Main Vocal) | ducking by the vocal | a formula reading **`ch_n.level`** (R-AUTO-15) | 🧪 built 2026-12-04 — awaiting your test | `set <address>==0-9*ch_1.level` |
| Youlean Loudness Meter 2 (master) | metering | Solaris's loudness window (LUFS) | ✅ exists | not an effect |
| Fruity Reeverb 2 ×16 | ins 4, 10, 12, 15, 23, 26, 27, 29, 30, 32, 38, 45, 46, 47, 50 ("reverb" bus), 61 ("short verb" bus) | **Entangle** (`entangle`, "Entangle by arstro") | 🧪 built 2026-12-04 — awaiting your test | design A picked, narrowed, knobs left in two columns; "+ Effect" › Entangle in Solaris, `ArstroEntangle.vst3`; on the design page and still unanswered: ducking, a Send switch, tempo-synced pre-delay, freeze |
| Fruity Compressor ×16, FabFilter Pro-C 2 ×1 | ins 0, 1, 6, 12, 15, 23, 24, 28, 29, 32, 36 (kick, Pro-C), 47, 48, 53, 58, 63, 71 | **Venturi** (`venturi`, "Venturi by arstro") | 🧪 built 2026-12-05 — awaiting your test | design C3 "Tall" (picked from C1–C4 after a redesign); "+ Effect" › Venturi in Solaris, `ArstroVenturi.vst3` (no side-chain bus in the plugin yet); a side chain is `send add <kick> --to <ch> --sidechain` then the Side chain switch; on the design page and still unanswered: lookahead, stereo link, a range limit, styles (opto / VCA / vintage) |
| Fruity Limiter (master), Maximus (ins 6), Fruity Balance (master) | the master chain | a **limiter / maximizer** (and gain-pan, which a strip already has) | 📋 to do — suggested 3rd | no limiter block now (the old one was deleted 2026-12-03): new block; `effects/MultibandCompressor` exists for Maximus's bands |
| Fruity Delay 3 ×2 | ins 29, 59 | a **delay** (tempo-synced, ping-pong) | 📋 to do | DSP block `effects/Repeater` exists |
| Fruity Stereo Shaper ×3 | ins 11, 30, 63 | a **stereo shaper** (width, mid/side, L/R mix) | 📋 to do | DSP block `effects/Imager` exists |
| Fruity Chorus ×1 | ins 25 | a **chorus** | 📋 to do | DSP block `effects/Chorus` exists |
| Fruity Soft Clipper ×1 | ins 74 (a vocal) | a **clipper** | 📋 to do | small; `effects/Overdrive` (tanh) is near it |
| Effector ×1 | ins 63 ("Your", a vocal chop) | a **multi-effect** (filter / distortion / bitcrush / delay…) — or the blocks one by one | 📋 to do | which Effector mode the song uses: read its state, or ask |
| Auto-Tune Pro ×2 | ins 23 (Serum #3), 64 (a vocal) | **pitch correction** — inside **Aether** (`aether`, the vocal chain the user asked for 2026-12-21: de-ess, pitch correction, EQ, compressor, chorus, harmony as a send, delay, reverb) | 🎨 designing 2026-12-21 — face A (Rack) chosen; round 4 on `aether/docs/design-options-4.html` (192.168.1.90:8797), awaiting the user's choice | no block (the tuner and the pitch shifter were deleted 2026-12-03): pitch detection + correction to new blocks |
| six unnamed VST slots | ins 1, 46, 48 (Main Vocal), 51, 58, master | unknown — FL Studio stored no name | ❓ needs your input | the user to say what they are, or open the project in FL Studio and look |
| Edison ×5 | ins 29, 30, 32, 50, 64 | — | ➖ not needed | a recorder / editor, no sound of its own in playback |

### Instruments and sounds

| FL Studio | used on | Solaris answer | state | note |
|---|---|---|---|---|
| Serum ×32 channels, Massive ×4, 3x Osc ×2, GMS ×3 | basses (reese, horn), arps, chords, leads, FX | **Pulsar** patches — sound design, judged by ear (`arstro.solaris.sound.design`) | 📋 to do (per sound) | if a patch needs what Pulsar lacks (a Serum wavetable, an FX), that is a Pulsar change through its skill |
| DirectWave "Close Grand" (88 samples, present in the project folder) | the piano | a **sampled piano** — a multisample player over those 88 files (or the DSP's physical `Piano` block re-offered) | 📋 to do | |
| Samplers: drums, FX, 11 vocal stems (208.8 s each) | many | Solaris audio clips | ✅ exists | |
| `Kick_Hunk.wav`, `Tag Im not.wav` | ins 70, a tag | — | ❓ needs your input | missing from the project folder: the user to supply them |

### Suggested order (by how much of the song each one opens)

1. Reverb (16 inserts, two buses — chosen 2026-12-04: Entangle) · 2. Compressor (17 — chosen 2026-12-05: Venturi, built) · 3. Limiter / maximizer (the master) · 4. Delay ·
5. Stereo shaper · 6. Sampled piano · 7. Chorus · 8. Clipper · 9. Effector · 10. Pitch correction — then the Pulsar
patches, sound by sound. The user chooses; this is only a suggestion.

## History (step 6 writes here)

| date | what | state | commit |
|---|---|---|---|
| 2026-12-04 | Prism (EQ), design D + IIR/FIR, ±24 dB scale, spectrum; right-click menus; its VST3 | 🧪 built | c415bdf, fd9a899, f467f3a, 06430d4 |
| 2026-12-04 | `ch_n.level` in formulas (the Peak Controller's job) | 🧪 built | 3163529 |
| 2026-12-04 | True Position (ported from the user's JUCE plugin) | 🧪 built | 03a13d9 |
| 2026-12-04 | Entangle (reverb): chosen by the user and named; four design options shown on localhost | 🎨 designing | ab1d12c |
| 2026-12-04 | Entangle built: design A narrowed, knobs left in two columns; its VST3; in Solaris's "+ Effect" | 🧪 built | e85b245 |
| 2026-12-05 | Venturi (compressor): chosen by the user and named; four design options shown on localhost, then redesigned, then C1–C4 | 🎨 designing | b8ac763, 3540a6c, 68a3613 |
| 2026-12-05 | Venturi built: design C3 "Tall"; its VST3; in Solaris's "+ Effect" | 🧪 built | (this commit) |
| 2026-12-21 | Aether (vocal chain): asked for and named by the user; five design options (Chain, Spectrum, Ribbon, Stage, Pages) shown on the LAN; gate, warmth and output proposed as additions | 🎨 designing | (this commit) |
| 2026-12-21 | Aether round 2, on the user's correction: every module its own controls (Tune: key + scale), Harmony a list of voices added/removed at any interval following Tune, Realtime / Full modes; the same five faces | 🎨 designing | (this commit) |
| 2026-12-21 | Aether round 3 (`design-options-3.html`), on the user's "hard to watch": fixed size, a colour a module, a picture and a value each, nothing moving; three faces — Rack, Board, Perform | 🎨 designing | (this commit) |
| 2026-12-21 | Aether: the user CHOSE face A (Rack); round 4 (`design-options-4.html`) lays each module's panel by importance — big / medium / small knobs, sliders, faders, button rows, switches — no equal boxes | 🎨 designing — face chosen, not yet told to build | (this commit) |
| 2026-12-21 | Aether item 1 built: the folder, the chain and its modes, the Gate, the Rack face (ten tiles "soon"), "+ Effect", its VST3 | 🧪 built — the Gate awaits the user | (this commit) |
| 2026-12-21 | Aether item 2 built: Tune (pitch correction — key, scale, custom notes; the library's PitchTracker + Psola); the Gate accepted by the user | 🧪 built — Tune awaits the user | (this commit) |
| 2026-12-22 | Aether item 3 built: De-ess (split / wide, Listen, look-ahead in Full); Tune accepted by the user | 🧪 built — De-ess awaits the user | (this commit) |
| 2026-12-22 | Aether item 4 built: the EQ (Prism's filters; low cut, body, presence, air; linear phase in Full, whose delay is now 120 ms); De-ess accepted by the user | 🧪 built — the EQ awaits the user | b46e07a |
| 2026-12-22 | Aether item 5 built: Compress (Venturi, with clean / opto / vintage and a look-ahead in Full); the EQ accepted by the user | 🧪 built — Compress awaits the user | 4fbc985 |
| 2026-12-22 | Aether item 6 built: Warmth (tape, tube, soft clip; oversampled in Full by the DSP library's new `Oversampler`); Compress accepted by the user | 🧪 built — Warmth awaits the user | bdcb68e |
| 2026-12-22 | Aether item 7 built: Chorus, the first send (2, 4 or 6 swinging copies, spread left to right); Warmth accepted by the user | 🧪 built — Chorus awaits the user | e48f316 |
| 2026-12-22 | Aether item 8 built: Harmony (up to eight voices at intervals of Tune's key and scale, added and removed in a list); Chorus accepted by the user | 🧪 built — Harmony awaits the user | 5f573b5 |
| 2026-12-22 | Aether items 9 and 10 built together at the user's word: Delay (in the song's time) and Reverb (four types over Entangle's network); Harmony accepted by the user | 🧪 built — Delay and Reverb await the user | (this commit) |
