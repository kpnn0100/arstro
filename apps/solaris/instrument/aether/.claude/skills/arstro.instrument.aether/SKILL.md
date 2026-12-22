---
name: arstro.instrument.aether
description: Use when developing, changing or fixing Aether (Aether by arstro), the vocal chain — its modules (Gate, Tune, De-ess, EQ, Compress, Warmth, Chorus, Harmony, Delay, Reverb built; Output to come), its Realtime and Full modes and their latency, its Rack face (a hue a module, controls sized by importance), its device parameters, its VST3. To BUILD THE NEXT MODULE use arstro.solaris.aether.continue, which holds the order, the state and the how.
---

# arstro.instrument.aether — Aether by arstro

> Load `arstro.instrument` first. What is left, in order, and how to build each: `arstro.solaris.aether.continue`
> (`.claude/skills/` at the repo's root) — one module a run, each checked by the user before the next.

**What it is.** One device for a voice: `x → Gate → Tune → De-ess → EQ → Compress → Warmth`, sends Chorus / Harmony /
Delay / Reverb, then Output. The user, 2026-12-21: *"now make me Arstro Aether / this will be a filter use for vocal"*.
Two modes: **Realtime** (one fixed 10 ms — what Tune needs, spent whether Tune is on or not; for singing through it)
and **Full** (look-ahead inside ONE fixed delay of 120 ms that a host compensates). **Built so far: the Gate (accepted
2026-12-21), Tune (accepted 2026-12-22), De-ess (accepted 2026-12-22), EQ (accepted 2026-12-22), Compress (accepted 2026-12-22), Warmth (accepted 2026-12-22), Chorus (accepted 2026-12-22), Harmony (accepted 2026-12-22), Delay and Reverb (awaiting the user).**

## Files (in `apps/solaris/instrument/aether/`)

| part | file |
|---|---|
| sound | `dsp/Aether.{h,cpp}` the chain and the Full budget's pad (`latency()`, `latencyMs(full)`); `dsp/Gate.{h,cpp}` (also `aether::Lag`, a whole-sample delay); `dsp/Tune.{h,cpp}` (pitch correction over the library's `PitchTracker` + `Psola`; `scaleMask`, `nearest`, `kRealtimeDelayMs` 10, `kFullDelayMs` 30); `dsp/DeEss.{h,cpp}` (listens at Q 1.4, cuts at Q 0.707; `reductionFor`, `splitGainDb`); `dsp/Eq.{h,cpp}` (two of Prism's engines, one IIR, one kernel; `responseDb`); `dsp/Compress.{h,cpp}` (Venturi run on what is heard; its gain put on the sound; opto and vintage are Aether's); math `dsp/README.md` AE-0 … AE-10; `dsp/Echo.{h,cpp}` (Delay; not named so, the library has a `::Delay`), `dsp/Room.{h,cpp}` (Reverb: Entangle's network, set up by type), `dsp/Tap.h` (a line that crossfades to a new lateness and forgets at once), `dsp/Duck.h` (is the voice singing: for both); `dsp/Ear.{h,cpp}` (which note is sung: Tune's and Harmony's); `dsp/Harmony.{h,cpp}` (a send; hears the voice BEFORE the pad); `dsp/Chorus.{h,cpp}` (a send: it ADDS its copies to the voice); `dsp/Warmth.{h,cpp}` (three curves in the library's `Oversampler`) |
| device | `device/AetherDevice.cpp` — `instrument::aether()`: `mode`, `gate.on/amount/threshold/range/attack/hold/release/lookahead`; then Tune's 25 (`tune.on` … `tune.tracking`, indices 9…33); then De-ess's 8 (`deess.on/amount/frequency/threshold/range/band/listen/lookahead`, 34…41); then the EQ's 11 (`eq.on/amount/lowcut/slope/body/bodygain/presence/presencegain/air/airgain/linear`, 42…52); then Compress's 11 (`comp.on/amount/threshold/ratio/attack/release/knee/makeup/style/mix/lookahead`, 53…63); then Warmth's 7 (`warm.on/amount/type/drive/tone/mix/oversampling`, 64…70); then Chorus's 8 (`chorus.on/send/voices/rate/depth/delay/width/lowcut`, 71…78); then Harmony's 48 (`harmony.on` … `harmony.width`, 79…86, then `harmony.vN.on/interval/level/pan/detune` for N = 1…8, 87…126); then Delay's 11 (`delay.on` … `delay.duck`, 127…137) and Reverb's 11 (`reverb.on` … `reverb.quality`, 138…148); the tempo by `setTransport`; readings `gate.level`, `gate.gain`, `tune.pitch`, `tune.target`, `tune.confidence`, `deess.level`, `deess.reduction`. APPEND ONLY |
| face | `face/AetherEditor.{h,cpp}` behind `AetherAccess` — 960 × 432: `modeRect(0…1)`, `tileRect(0…10)`, `powerRect()`, `pictureRect()`, `controlRect(param)` (knob, slider, fader, stepper, switch), `segRect(param, choice)`, `chipRect(semitone)`, `hits()`; LIVE `shown(param)`, `modeAt()`, `powerLit()` (the chosen module's), `panelIn()`, `lit(param, index)`, `fullOnlyLit()`, `deessCut()`, `deessLevel()`, `eqCurveDb(hz)`, `compCurveDb(dB)`, `warmCurve(x)`, `chorusDelayMs(i, s)`, `placeRect(i)`, `removeRect(i)`, `rowIn(i)`, `sings(i)`, `echoAt(k)`, `tailAt(s, highs)`, `compLevel()`, `compCut()`; `latencyText()`, `scaleText()`. `layout()` is per chosen module (`select()` re-runs it); kinds Knob (3 sizes), Slider, Fader, Stepper, Chip, Seg, Switch |
| in Solaris | `face/AetherInSolaris.h`; wired in `DevicePanel::build` / `layout` / `readingsH`, `FloatWindow.cpp` `openDevice` |
| in its plugin | `face/AetherInPlugin.h`; `plugins/InstrumentEditor.{h,cpp}` |
| its plugin | `vst3/plugin.cmake` — `ArstroAether.vst3`, "Aether by arstro", kFxVocals, ids A2452B34-A82E40B9-9404CE75-E4F63A5A / 186219B7-4FD04726-877BF67D-F8417888 (FROZEN) |
| hues | `apps/solaris/app/Theme.h` `aether::hue(module)` and its few neutrals |
| requirements | `docs/requirements.md` (REQ-aether-1…14 the design, 15…26 as built); Solaris R-FX-23, R-UI-39 |
| design | `docs/design-options-4.html` — the Rack, chosen (`MODS`, `LAY`, `COL`, `VZ`); rounds 1–3 are history |

## Tests

`instrument_aether` (`tests/aetherTests.cpp`, thirty-nine — four Tune's, four De-ess's, three the EQ's, five Compress's, five Warmth's, three Chorus's, four Harmony's, two Delay's, two Reverb's) · `instrument_integration` (`tests/integration_checks.py`, scenarios
`aether <mode>`, `aether-tune <0 off|1 realtime|2 full>`, `aether-deess <0 off|1 split|2 wide>`, `aether-eq <0 realtime|1 linear>`, `aether-comp <0 realtime|1 full>`, `aether-warm <0 tape|1 tube|2 soft|3 tube, Full>`, `aether-chorus <0 realtime|1 full>`, `aether-harmony <0 realtime|1 full>`, `aether-delay <0|1>`, `aether-reverb <type, +10 in Full>` in `instrument/tests/render.cpp`) · `vst3_equivalence` (its scene) · `vst3_validate_aether` ·
UI `test_aethers_window_is_its_rack` (frames `aether.png`, `aether-full.png`, `aether-off.png`, `aether-tune.png`, `aether-tune-custom.png`, `aether-tune-realtime.png`, `aether-deess-realtime.png`, `-wide`, `-full`, `-live`, `aether-eq.png`, `-full`, `-realtime`, `aether-comp.png`, `-playing`, `aether-warm-realtime.png`, `-full`, `aether-chorus.png`, `-six`, `aether-harmony.png`, `-muted`, `-eight`, `aether-delay.png`, `-free`, `aether-reverb.png`, `-hall`) · plugin
`test_aethers_editor_is_its_face` · the catalog's name list and the "+ Effect" menu's five.

## Decided

- The user chose the Rack; their taste: one fixed size, a hue a module, no empty space, controls sized by importance
  ("box will not work"), nothing moving for decoration, the main face simple.
- Parameters are only appended; a Full-only control stays a parameter and is dim, "Full only", undraggable in Realtime.
- Full = one fixed 120 ms (48 until the EQ, 2026-12-22: Claude's decision, told to the user) (`kFullBudgetMs`); every module's look-ahead must fit inside it; the pad is what is left.
- A stopped song's reading is exactly 0: the face treats it as "nothing to read" and draws its example phrase.
- Realtime's delay is 10 ms flat since Tune (Claude's decision, 2026-12-21: latency by mode only) — the user was offered
  "0 ms while Tune is off" instead; unanswered.
- Tune's key and scale are steppers (◀ value ▶), not the page's drop-downs. A chip click sends `tune.scale=9` and all
  eleven `tune.noteN` in ONE `set`. Choice words on the face come from the registry (not translated).
- A new note is read only after the tracker's window fills (≈11 / 21 / 43 ms for high / middle / low); `auto` picks the
  shortest window that can read the note.
- De-ess: `split` is a bell subtracted from the sound (bit-exact when idle), not a crossover; its cut is twice as wide as its
  detector. The level meter beside its picture is an addition to the page, so the threshold can be set by eye.
- The EQ in Full is late by Prism's kernel whether linear or not, so `eq.linear` is a cross-fade. Its engines are made with
  the sample rate: choosing linear allocates nothing.
- Compress's amount scales the makeup as well as the ratio (0 = the sound itself). A module with a look-ahead should be
  late by it in Full whether on or off (Compress, EQ); the gate and De-ess still give it back when off.
- A choice is never named by a bare number (`set …=2` would be read as the name). A send hears the voice after the pad and
  adds to it; it stays off in every test that measures another module. `arstro::Chorus` is the library's: say `aether::Chorus`.
- Warmth keeps the level of a voice at −18 dBFS RMS, so a hard drive lowers louder ones. A choice that cannot glide (its
  type, its rate) is changed while its wet share is 0. A knob of size 3 (radius 58) is for one that is alone in its group.
- A reading that changes every frame is followed by a pole, never by `animateTo` (a tween restarted each frame never moves).
- Solaris writes renders as 24-bit WAV — read them by their sample width when measuring.

## Open

Tune takes a reading's age as W/2 where Harmony takes the exact ¾W − P/2 (AE-8a): Tune's vibrato tracking could be
tightened, but its sound is accepted — ask first. Delay and Reverb hear the harmonies and the chorus — Claude's decision, asked. The user's check of
Delay and Reverb (Tune, De-ess, the EQ, Compress, Warmth, Chorus and Harmony were accepted without a word on their sound); Realtime 10 ms flat vs 0 ms with Tune off; one module, Output; the
plugin's reported latency in a real host is unchecked; no live window, no real voice yet.
