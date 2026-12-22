---
name: arstro.solaris.aether.continue
description: Use when the user invokes `/arstro.solaris.aether.continue` (or says "continue aether", "next aether item", "aether is ok / fix X in aether") — builds Aether by arstro, the vocal chain (Gate → Tune → De-ess → EQ → Compress → Warmth, sends Chorus / Harmony / Delay / Reverb, Output; Realtime and Full modes; the Rack face the user chose), ONE module per invocation, in that order, starting with Gate. Holds the state of every item, what the user said about each, and exactly how to build and prove the next one. Each item stops at "built — awaiting your check"; the user's words on the next invocation accept it or ask for changes.
---

# arstro.solaris.aether.continue — build Aether, one module at a time

> Load first: `arstro.rule`, `arstro.solaris.instrument.implement` (the recipe: files, shapes, VST3, telling Solaris),
> `arstro.instrument` (the map), `arstro.rule.design` + `arstro.rule.animation` for the face, `arstro.dsp.implement` for any
> new building block. Once item 1 exists, also `arstro.instrument.aether` (in `apps/solaris/instrument/aether/`).
> This file holds what is LEFT and HOW. Update its state table at the end of every invocation and commit it with the work.

The user, 2026-12-21: *"write skill to implement it arstro.solaris.aether.continue, everytime i invoke this skill you know
what to implement left, and how to implement it, each item one, i need to check each item start with gate"*.

## 0. Each invocation, in this order

1. **Read the state table (§1).** The CURRENT item is the first row that is not ✅.
2. **Read the user's words in this invocation as their verdict on the current item, if it is 🧪:**
   - they ask for a change, or report a fault → fix THAT item (it stays 🧪), write what they said in its row, hand over
     again. Do not start the next item.
   - they approve ("ok", "good", "next", or nothing but the invocation) → mark it ✅ with today's date and their words,
     then build the next item.
   - unsure whether it was approval → ask one short question; build nothing.
3. **Build exactly ONE item** (§3 says how; §2 holds what every item shares). Never two. Never start item n+1 before the
   user has spoken on item n.
4. **Prove it** (§2.4) — measured sound, looked-at face, `DISPLAY= ctest` green (`:1` is the user's live desktop).
5. **Record and commit** (§2.5), mark the row 🧪 with the commit, then **hand over** (§2.6) and stop.

States: 📋 to do · 🔨 building · 🧪 built — awaiting the user's check · ✅ accepted by the user (only their word) ·
❓ blocked on the user.

## 1. State

| # | item | state | commit | the user's words / notes |
|---|---|---|---|---|
| 1 | **Gate** + the foundation (folder, device, chain, Rack face shell, mode switch, Solaris, VST3, tests, skill) | ✅ 2026-12-21 | 472fefb | the user: *"ok, next implement tune"* (the question whether the Gate stays was not answered apart from that ok) |
| 2 | **Tune** (pitch correction; key, scale, custom notes) — on the DSP library's new `PitchTracker` + `Psola` | ✅ 2026-12-22 | 151d96b | the user: *"continue implement Aether"* (nothing said of its sound). Open: Realtime is a flat 10 ms now (was 0) — offered "0 ms while Tune is off"; key and scale are steppers, not drop-downs |
| 3 | **De-ess** | ✅ 2026-12-22 | de9c39c | the user: *"continue implement eq Aether"* (nothing said of its sound). The split cut is wider than the detector (Q 0.707 / 1.4); a level meter beside the picture is an addition to the page |
| 4 | **EQ** | ✅ 2026-12-22 | b46e07a | the user: *"continue implement compression Aether"* (nothing said of its sound or of the 120 ms). Full's delay raised 48 → 120 ms for the linear phase (told to the user) |
| 5 | **Compress** | ✅ 2026-12-22 | 4fbc985 | the user: *"continue implement warmth Aether"* (nothing said of its sound). Amount scales the makeup too (the page: the ratio alone); the live dot and the reduction bar are additions to the page |
| 6 | **Warmth** | ✅ 2026-12-22 | bdcb68e | the user, told it was Claude's addition and could be skipped, asked for it: it stays; then *"continue implement chorus Aether"* (nothing said of its sound). Full's budget has 5.7 ms left for Output |
| 7 | **Chorus** (send) | ✅ 2026-12-22 | e48f316 | the user: *"continue implement Harmony Aether"* (nothing said of its sound). On at 25 % by default; the pitch bend held under half a semitone (mine); the left-to-right row under the picture is an addition to the page |
| 8 | **Harmony** (send; up to 8 voices following Tune) | ✅ 2026-12-22 | 5f573b5 | the user: *"continue implement both delay and reverb Aether"* (nothing said of its sound). Off by default (Claude's; the page draws every module on); 10 ms behind the singer in Realtime, with them in Full; follows the sung note with Tune off too; interval a stepper, not a drop-down; `muted` beside on and off |
| 9 | **Delay** (send) | ✅ 2026-12-22 | 204a4b4 | the user: *"aether is done"* (nothing said of its sound). built with item 10 at the user's word (both in one run). Built and measured; unseen, unheard, no real voice. Off by default; hears the harmonies and the chorus (asked); the Send is on the way in, so a word can be thrown; the notes in two rows |
| 10 | **Reverb** (send) | ✅ 2026-12-22 | 204a4b4 | the user: *"aether is done"*. built and measured; unseen, unheard. Entangle's network set up by type (what makes a plate or a hall is Claude's choice of numbers); Quality high = two networks, Full only; off by default |
| 11 | **Output** (gain, limiter, width) — needs a limiter block in the DSP library first | ⏸ | | NOT BUILT: the user closed Aether before it (*"aether is done"*, 2026-12-22). Build only if they ask |
| 12 | **Finish**: Realtime / Full latency measured end to end, presets, the plugin's editor checked, the remaining list | ⏸ | | NOT DONE, same words: no presets, latency not measured end to end. Only if they ask |

Open with the user (ask at the item it touches, never before): Gate / Warmth / Output were MY additions (Gate and
Warmth stay) — at item 11 say so again in the hand-over; each module's control list is my proposal; 8 voices at most; whether Realtime
should also switch to round 3's big-pad "Perform" view (ask at item 12).

## 2. What every item shares

### 2.1 The accepted design (the source of truth)

- `apps/solaris/instrument/aether/docs/design-options-4.html` — **the Rack**, round 4, chosen by the user. Open it
  (`python3 -m http.server 8797 --bind 192.168.1.90` from `aether/docs`, if it is not already served) and build what it
  shows. In its script: `MODS` = each module's controls (name, label, unit, range, default, `full` = Full mode only),
  `LAY` = each module's panel (groups, their width shares, rows; `:L` `:M` `:S` knob sizes, `:H` slider, `:V` fader,
  `:seg` button row, `:sw` switch), `COL` = the module's hue, `VZ` = its picture, `readout` = the value in its tile.
- `aether/docs/requirements.md` — REQ-aether-1…14, the user's words quoted. Rounds 1–3 (`design-options.html`,
  `-3.html`) are history; their faces were not chosen.
- Taste (from the user, this instrument and Grand): fixed size, no empty space, a colour per module, controls sized by
  importance, nothing animated for decoration, the main face simple.

### 2.2 Where the files go (`apps/solaris/instrument/aether/`)

```
CMakeLists.txt        arstro_instrument(aether dsp/Aether.cpp dsp/<Module>.cpp… device/AetherDevice.cpp)
                      target_link_libraries(arstro_instrument_aether PUBLIC arstro_instrument_venturi arstro_instrument_prism arstro_instrument_entangle)   (as each is reused)
                      arstro_instrument_tests(aether tests/aetherTests.cpp) ; include(vst3/plugin.cmake)
dsp/Aether.{h,cpp}    the chain: one class, per-sample stereo; owns one object per module; README.md = ## Math, a section per module (AE-n equations)
dsp/<Module>.{h,cpp}  a module that is aether's own (Gate, DeEss, Warmth, Harmony…); reused engines are LINKED, never copied
device/AetherDevice.cpp   instrument::aether() — the ONLY description of every parameter; readings for the face
face/AetherEditor.{h,cpp} the Rack, behind AetherAccess; face/AetherInSolaris.h; face/AetherInPlugin.h
vst3/plugin.cmake     ArstroAether.vst3, "Aether by arstro", kFxVocals if the SDK has it, else kFxDynamics; ids made ONCE at item 1, then frozen
tests/aetherTests.cpp + tests/integration_checks.py
.claude/skills/arstro.instrument.aether/SKILL.md   created at item 1, kept current every item
```
Add `aether` to `ARSTRO_INSTRUMENTS` (`apps/solaris/instrument/CMakeLists.txt`) at item 1, last in the list.

### 2.3 Rules that bind every item

- **Parameters are only appended** (hosts store ids by index). So the device grows item by item in this order — never
  insert, never reorder. Names `<module>.<control>` (group = module, `groupLabels` titled): `gate.on`, `gate.amount`,
  `gate.threshold` … ; a send's level is `<module>.send`. Global ones come first at item 1: `mode` (choice
  `realtime`, `full`). A Full-only control (`full:1` in `MODS`) is still a parameter; in Realtime the DSP ignores it and
  the face greys it ("Full only").
- **Signal flow** (`dsp/README.md` AE-0): `x → Gate → Tune → De-ess → EQ → Compress → Warmth → v`;
  `chorus = Chorus(v)`, `harmony = Harmony(v)`; `bus = v + chorus·sendC + harmony·sendH`;
  `out = Output(bus + Delay(bus)·sendD + Reverb(bus)·sendR)`. (Delay and Reverb hearing the harmonies is MY decision —
  say so at item 9.) A module that is off passes its input untouched (bit-exact); a send that is off adds nothing.
  The pad stands BEFORE the sends (`Aether::process`): a send adds to `left, right` from the finished voice `vl, vr`. A choice
  is never named by a bare number ("2 voices", not "2").
  Unbuilt modules are simply absent from the chain until their item.
- **The two modes** (REQ-aether-9). `latency()` depends on `mode` ONLY — Realtime: a FIXED 10 ms
  (`Aether::kRealtimeBudgetMs`, all of it Tune's since item 2 — a later module may add NOTHING to it: no look-ahead in
  Realtime); Full: a FIXED budget, 120 ms (`kFullBudgetMs`): Tune 30, the gate's look-ahead up to 10, De-ess's up to 5, the EQ's
  kernel up to 58.1 — Compress up to 10, Warmth's oversampling 1.3 — 5 are kept for Output; every look-ahead and window
  fits inside it, the dry path is delayed to match). Solaris reads latency when it builds the engine
  (`SolarisService::latencyOf`, `core/service/ServiceTransport.cpp:108`): at item 1 check that `set dv_n.mode=full`
  rebuilds (not a live update); if it does not, make `mode` a rebuild parameter — a Solaris change with its R- line.
- **Amount** on a dry-chain module = how much of its effect (0 = none, 1 = all; for Gate: the share of its range; for
  Tune: the share of correction; for EQ: the gains scaled). **Send** = the return level, 0 … 1 → −∞ … 0 dB.
- **Readings** feed the pictures: each module publishes the few scalars its picture needs (`gate.level`, `gate.gain`,
  `tune.pitch`, `tune.target`, …); the face keeps its own short history of them for a moving trace. A picture with no
  reading draws from the parameter values (curves) as the page does.
- **Nothing allocates after warm-up; the same samples whatever the block size** (128 vs 77) — tests for both, always.
- **The face** — one fixed size, **960 × 432** (the page's rows add up to that; 426 was a miscount). HOW IT GROWS (as done for Tune): in `face/AetherEditor.cpp` set the module's `kBuilt`, `kOn`, `kAmount`, `kAbout`, add its numeric parameters to `kAll`, add its branch to `layout()` (groups into `mGroups`, hits of kind Knob / Slider / Fader / Stepper / Chip / Seg / Switch — all already drawn and handled), give it a picture (`paint<Module>Picture`, called for the tile and the panel) and a tile readout, and `valueText` cases; new words into `lang/vi.strings`. The UI test `test_aethers_window_is_its_rack` grows a section a module. Top bar: Realtime / Full, the latency in ms (from the
  device), Tune's key + scale. The tile row shows all eleven modules from item 1: built ones live; the ones not built
  yet dim with "soon", not clickable (the layout never changes). Below: the selected module's panel laid out from
  `LAY`, its picture at left, its Amount / Send fader at right. Hues in `apps/solaris/app/Theme.h`, namespace
  `aether::` (from `COL`, with the reason). Every word via `tr(N_(…))` + a line in `apps/solaris/lang/vi.strings`.
  A drag sends at most one `set` a frame; values drawn through eased copies; right-click = the face's items, then
  `DevicePanel::paramItems`. Draw your own ◀ ▶ (the font has none).

### 2.4 Prove it (every item)

- **Unit tests** (`tests/aetherTests.cpp`, ctest `instrument_aether`): the module's math MEASURED (the numbers in §3's
  item), off = bit-exact bypass, block-size independence, no allocation after warm-up, `latency()` per mode.
- **Integration** (`tests/integration_checks.py`, from `instrument_render`): one check per module against its README
  equation.
- **End to end** through `solaris-cc` with the scratch settings (`SOLARIS_SETTINGS`, `SOLARIS_RECENTS` in the
  scratchpad; `SOLARIS_TEST_DIR`, `SOLARIS_UI_TEST_DIR` set): a voice-like test file (ffmpeg: a sung-like tone with
  vibrato, gaps and noise bursts for "s" — or a real vocal if the user gave one), `device add <strip> --type aether`,
  set the module, `render`, then MEASURE the WAV (python `wave` + numpy).
- **The face**: a UI test that opens Aether's window, clicks the module's tile, drags its big control, catches the move
  mid-tween, writes a PNG — then READ the PNG. Compare it with the page's panel for that module.
- `DISPLAY= ctest --test-dir build -R 'instrument|vst3|editor|solaris'` green (the known `solaris_control`
  song-path/pluginFolders difference aside — check it is still only that). Watch the new test fail first (a mutant),
  and say which.

### 2.5 Record and commit (every item)

`aether/docs/requirements.md` (the item's REQ lines as built), `arstro.instrument.aether` skill (files, parameters,
readings, tests, decisions, open), `apps/solaris/REQUIREMENTS.md` + `docs/requirements.md` when Solaris itself changed
(item 1: the face, R-UI-n next free), `docs/PROGRESS.md`, `app/NOTES.md` (each new control's command line),
`docs/api.json` + `API.md` + `ntwb-api.json` regenerated (the registry is in them), the row in
`arstro.solaris.instrument.development.remaining`, and **this file's state table**. DSP library first when it moved:
commit, test, push `core/DigitalSignalProcessing` (`feature/1.0.0`), then the umbrella records the pointer.
**Commit through a temporary index** when another session has files staged (check `git diff --cached --stat` before
EVERY commit; never a plain `git commit` over someone's staged files):
`export GIT_INDEX_FILE=<scratch>/idx; rm -f <scratch>/idx; git read-tree HEAD; git add -- <your paths>; git diff --cached --stat; git commit …; unset GIT_INDEX_FILE; git reset -q -- <your paths>`.
Then `git push origin main`. Commit trailer: the one the harness gives.

### 2.6 Hand over (every item) — then STOP

Plain words, short: what was built; what was MEASURED (and that their ears and eyes have not judged it); what differs
from the page; **how to check it**: Solaris → a track with a voice → "+ Effect" › Aether → open its window → the module's
tile; or the plugin `ArstroAether.vst3` (`cmake --build build --target vst3_install`); plus a dry/processed WAV pair in
the scratchpad with full paths. End with: *"Say ok to go on to <next item>, or tell me what to change."*

## 3. The items — how

### Item 1 — Gate, and the foundation

Foundation: the folder (§2.2), `ARSTRO_INSTRUMENTS`, `Aether` chain class, the device (kind Effect, label "Aether",
summary "a vocal chain"), the VST3 (new ids: `python3 -c "import uuid; print(uuid.uuid4().hex, uuid.uuid4().hex)"`),
the Solaris wiring (`DevicePanel.h/.cpp`: accessor, members, friend, `build` / `layout` / `readingsH` 0; `FloatWindow.cpp`:
size + fixed; `plugins/InstrumentEditor.{h,cpp}`: the same face), the Rack shell (§2.3) with only Gate live, the
`arstro.instrument.aether` skill, the instrument README row (`instrument/README.md`, `arstro.instrument` §7).

Parameters (in this order): `mode` (realtime | full); `gate.on` (on), `gate.amount` (0…1, 0.6), `gate.threshold`
(−80…0 dB, −45), `gate.range` (−60…0 dB, −24), `gate.attack` (0.1…50 ms log, 1), `gate.hold` (0…500 ms, 60),
`gate.release` (10…1000 ms log, 150), `gate.lookahead` (0…10 ms, 3, Full only). Readings: `gate.level` (dBFS of the
detector), `gate.gain` (dB applied now).

Sound (`dsp/Gate`, README AE-1): detector = max(|L|,|R|) through a peak follower (instant up, 10 ms down); open when
the detector ≥ threshold, close below threshold − 3 dB (hysteresis, so a voice's tail does not chatter); after closing
wait `hold`, then the gain glides to `range × amount` dB with time constant `release`; opening glides to 0 dB with
`attack`. Gains smoothed in dB, one-pole. Full: the audio is delayed by `lookahead` inside the fixed budget, the
detector is not — an onset opens before it arrives. Realtime: no delay.

Measure: a 1 kHz burst at −20 dBFS passes within ±0.1 dB; at −60 dBFS (threshold −45) it settles at −24 dB × amount
(±0.5 dB); attack / release reach 63 % within ±10 % of their settings; hold delays the close by `hold` ±1 ms; in Full
the first 5 ms of a burst are not attenuated, in Realtime they are; `latency()` Realtime 0, Full = the budget.

Face: tile = the level bars + threshold line (`VZ.gate`, drawn from the `gate.level` history), readout = threshold.
Panel (`LAY.gate`): "Opens at" — Threshold BIG, Look-ahead slider; "Envelope" — Attack, Hold, Release MEDIUM, Range
slider; Amount fader at the right.

Hand over: Gate was my addition — ask if it stays.

### Item 2 — Tune

**DSP library first** (`arstro.dsp.implement`, its own REQ- in `core/DigitalSignalProcessing/docs/requirements.md`):
a **pitch shifter** block, TD-PSOLA (grains two periods long at the detected period's marks, re-spaced at the target
period; keeps the formant by itself; `formant shift` = resample each grain), pitch marks from the existing `Yin`
(`src/meter/Yin.h`, allocation-free `period`). One block serves Tune and Harmony. Test it there: a 220 Hz voice-like
tone shifted +2 st reads 246.9 Hz ±1 cent; formant peaks stay within ±3 % with Keep formant.

Parameters: `tune.on`, `tune.amount` (0.7), `tune.key` (C…B), `tune.scale` (major, minor, harmonic minor, dorian,
mixolydian, major pentatonic, minor pentatonic, blues, chromatic, custom), `tune.note1` … `tune.note11` (on/off: the
custom scale's degrees above the key — degree 0 is always in), `tune.speed` (0…400 ms, 25), `tune.humanize` (0…100 %),
`tune.vibrato` (keep vibrato 0…100 %), `tune.transpose` (−12…12 st, integer), `tune.fine` (−100…100 ct),
`tune.reference` (425…455 Hz, 440), `tune.range` (auto, low, middle, high), `tune.formant` (keep, on),
`tune.formantshift` (−12…12 st), `tune.tracking` (fast, fine; Full only). Readings: `tune.pitch` (sung, MIDI fractional),
`tune.target` (snapped), `tune.confidence`.

Sound (AE-2): Yin window by `range` (high 512, middle 1024, low/auto 2048 at 48 kHz; Full `fine` = 2048 with overlap);
target = nearest note in the scale (custom: the 12 switches); glide to it with time constant `speed`; keep `vibrato` %
of the deviation's fast part (> 3 Hz, a one-pole split); `humanize` lengthens the glide for long notes; then
transpose + fine; unvoiced (low confidence or noise, an "s") passes unshifted.

Measure: a sung-like 2.6 % flat A4 lands within ±5 cents of 440 Hz after `speed`; amount 0 = bit-exact; a C♯ in C major
goes to C or D; custom scale honoured; an "s" burst passes untouched; Realtime latency = what the window costs —
REPORT the number honestly (the ~10 ms target may not hold for low voices; say so).

Face: tile = sung line vs corrected line (`VZ.pitch` from the reading history), readout = key + scale. Panel (`LAY.pitch`):
Key + Scale selects, the 12 note buttons (click = custom), Voice button row; Amount and Retune speed BIG, Humanize and
Keep vibrato sliders; Transpose, Fine tune MEDIUM, Ref A, Formant SMALL, Keep formant switch, Tracking row. Tune's
panel has no fader (Amount is a big knob). The top bar's key + scale reads from here.

### Item 3 — De-ess

Parameters: `deess.on`, `deess.amount` (0.6), `deess.frequency` (3…12 kHz log, 7k), `deess.threshold` (−60…0 dB, −28),
`deess.range` (0…24 dB, 8), `deess.band` (split, wide), `deess.listen` (off), `deess.lookahead` (0…5 ms, 2; Full).
Readings: `deess.level`, `deess.reduction`.

Sound (AE-3): detector = band-pass (`StateVariableFilter`, Q ≈ 1.4) at `frequency`, its envelope (1 ms / 40 ms);
reduction = min(range, (level − threshold)) × amount, soft knee 3 dB; split band: subtract that much of the band from
the signal (high band only, via the SVF's band and a complementary split, sums flat when idle); wide: the whole signal;
listen = output only the band being reduced.

Measure: white noise burst band-limited to 6–9 kHz at −10 dBFS reduced by `range` ±1 dB; a 300 Hz tone at the same
level untouched (±0.1 dB); idle path sums flat (±0.05 dB, 20 Hz–20 kHz); listen outputs the band.

Face: tile/picture = spectrum hump with the reduced band (`VZ.deess`), readout = frequency. Panel: "Where" — Frequency
BIG, Band row; "How much" — Threshold, Range MEDIUM, Look-ahead slider, Listen switch; Amount fader.

### Item 4 — EQ

Reuse **Prism** (`apps/solaris/instrument/prism/dsp/Prism.h`; link `arstro_instrument_prism`): band 0 high-pass
(low cut, slope 12 / 24 / 48 → Prism's shapes or cascaded), band 1 bell (body), band 2 bell (presence), band 3 high
shelf (air); `lin` (linear phase, Full only) = Prism's FIR mode (its latency must fit the Full budget — check).
Parameters: `eq.on`, `eq.amount` (1.0 — scales the three gains), `eq.lowcut` (20…400 Hz log, 90), `eq.slope`,
`eq.body` (80…600 Hz, 220), `eq.bodygain` (±15 dB, +1.5), `eq.presence` (1…6 kHz, 3.2k), `eq.presencegain` (+2.5),
`eq.air` (6…18 kHz, 11k), `eq.airgain` (+3), `eq.linear` (off; Full).

Measure: each band's gain at its frequency ±0.2 dB; low cut −3 dB at its frequency ±5 %, slope per octave ±1 dB;
amount 0 = flat; linear phase: symmetric impulse response.

Face: the EQ curve (`VZ.eq`); panel: "Low cut" MEDIUM knob + Slope row + Linear phase switch; Body / Presence / Air each
a FADER (gain) over a SMALL frequency knob; Amount fader.

### Item 5 — Compress

Reuse **Venturi** (`venturi/dsp/Venturi.h`, `setParams`, `process(l, r, key)`; link `arstro_instrument_venturi`), key =
the signal itself. Parameters: `comp.on`, `comp.amount` (0.55 — how far the ratio applies: ratio_eff = 1 + (ratio − 1) × amount;
`comp.mix` is the separate parallel mix), `comp.threshold`
(−60…0, −20), `comp.ratio` (1…20 log, 3), `comp.attack` (0.1…100 ms, 8), `comp.release` (10…1000 ms, 120),
`comp.knee` (0…24 dB, 6), `comp.makeup` (0…24 dB, 4), `comp.style` (clean, opto, vintage), `comp.mix` (0…100 %),
`comp.lookahead` (0…10 ms, 3; Full). Styles are aether's (AE-5): opto = release lengthened by the reduction
(program-dependent), vintage = RMS detector + a touch of saturation on the gain path. Readings: `comp.reduction`.

Measure: static curve at threshold + 12 dB = threshold + 12/ratio ±0.3 dB; attack / release ±10 %; makeup exact; mix 0 =
dry; look-ahead catches a transient in Full.

Face: the curve with threshold line (`VZ.comp`) + live reduction; panel: "Level" — Threshold, Ratio BIG, Knee slider;
"Time" — Attack, Release MEDIUM, Look-ahead slider; "Output" — Makeup MEDIUM, Mix slider, Style row; Amount fader.

### Item 6 — Warmth

Parameters: `warm.on`, `warm.amount` (0.3), `warm.type` (tape, tube, soft clip), `warm.drive` (0…24 dB, 6),
`warm.tone` (0…100 %), `warm.mix` (0…100 %, 60), `warm.oversampling` (2×, 4×, 8×; Full — Realtime runs 1×).
Sound (AE-6): tape = tanh with slight asymmetry + gentle HF loss; tube = asymmetric (even harmonics); soft clip =
cubic. `effects/Overdrive` / `effects/Shaper` blocks where they fit; oversampling by the library's resampler
(`src/resample`) or a half-band pair — a new block goes to the library first. Level-compensated (drive does not just
make it louder). Measure: THD rises with drive, 2nd harmonic dominant for tube, 3rd for tape/soft; level at −18 dBFS
within ±1 dB of dry; aliasing at 8 kHz input lower in Full than Realtime (measure, report).
Face: transfer curve (`VZ.warm`); panel: Drive BIG; "Character" — Type row, Tone, Mix sliders, Oversampling row; Amount
fader. Hand over: Warmth was my addition — ask if it stays.

### Item 7 — Chorus (send)

`effects/Chorus` (`setRateHz`, `setDepthMs`, `setBaseDelayMs`, `setMix`) — several instances spread for `voices`.
Parameters: `chorus.on`, `chorus.send` (0.25), `chorus.voices` (2, 4, 6), `chorus.rate` (0.05…5 Hz log, 0.6),
`chorus.depth` (0…100 %), `chorus.delay` (5…40 ms, 14), `chorus.width` (0…100 %), `chorus.lowcut` (20…800 Hz, 200).
Wet only (the dry voice is the chain's). Measure: wet modulation depth/rate from the delay trace; width 0 = mono wet;
low cut −3 dB point. Face: `VZ.chorus`; panel: "Movement" — Rate, Depth BIG; "Voices" — Voices row, Delay MEDIUM, Low
cut SMALL, Width slider; Send fader.

### Item 8 — Harmony (send)

The PSOLA block from item 2, one instance per voice; target = Tune's snapped note moved `interval` scale steps in
Tune's key + scale (`steps()` in the page). Parameters: `harmony.on`, `harmony.send` (0.5), `harmony.humanize`,
`harmony.timing` (0…60 ms spread), `harmony.formant` (keep), `harmony.formantshift`, `harmony.lowcut`, `harmony.width`;
then 8 voices × (`harmony.vN.on`, `.interval` (−14…14 integer steps; 0 = double), `.level` (−24…6 dB), `.pan`
(−100…100), `.detune` (−50…50 ct)) — voices 1–2 on (+3rd, +5th) by default, 3–8 off. "+ Add voice" = turn the next off
voice on; × = turn it off and shift the later ones up (one edit, several values). Measure: +3rd over A4 in C major reads
C5 (523.3 Hz ±2 ct), over C5 reads E5; −5th, octave, double; level/pan exact; Tune off → harmony follows the sung pitch
snapped to the scale anyway (say which you chose). Face: `VZ.harmony`, the voice list (8 places, empty ones "+ Add
voice"), small sliders for level/pan, detune number; Send fader.

### Item 9 — Delay (send)

`effects/Repeater` (`setDelayMs`, `setFeedback`, `setToneCutoffHz`, `setMix`) + ping-pong. Tempo from the device's
timing seam (`samplesPerBeat`, `src/device/Device.h:193`). Parameters: `delay.on`, `delay.send` (0.35), `delay.sync`
(on), `delay.note` (1/16, 1/8, 1/8 dot, 1/4, 1/4 dot, 1/2), `delay.time` (20…2000 ms, 375 — used when sync is off),
`delay.feedback` (0…95 %, 45), `delay.pingpong` (on), `delay.width`, `delay.lowcut`, `delay.highcut`, `delay.duck`
(0…24 dB: the echoes dip while the voice sings). Measure: echo spacing = note at the song's bpm ±1 sample; feedback
decay per repeat; ping-pong alternates; duck depth while the dry is loud. Face: `VZ.delay`; panel: "Time" — Sync switch,
Note row, free Time slider; "Repeats" — Feedback BIG, Ping-pong switch; "Tone" — Duck MEDIUM, cuts SMALL, Width slider;
Send fader. Hand over: say Delay and Reverb hear the harmonies and chorus too (§2.3) — ask.

### Item 10 — Reverb (send)

Reuse **Entangle** (`entangle/dsp/Entangle.h`; link `arstro_instrument_entangle`); `type` = a preset of Entangle's
params (plate, room, hall, chamber), then size / decay over it. Parameters: `reverb.on`, `reverb.send` (0.5),
`reverb.type`, `reverb.size` (55 %), `reverb.decay` (0.2…10 s log, 2.2), `reverb.predelay` (0…200 ms, 30),
`reverb.lowcut`, `reverb.highcut`, `reverb.width`, `reverb.duck`, `reverb.quality` (normal, high; Full). Measure: RT60
from the impulse response ±15 % of `decay`; pre-delay to the sample; duck. Face: `VZ.reverb`; panel: "Space" — Type row,
Size, Decay BIG, Quality row; "Shape" — Pre-delay, Duck MEDIUM, cuts SMALL, Width slider; Send fader.

### Item 11 — Output

**DSP library first**: a limiter block (no limiter exists since 2026-12-03): Full = look-ahead brick-wall (true-peak-ish,
`lookahead` ms inside the budget, gain never above the ceiling); Realtime = no look-ahead, fast attack + soft clip
above the ceiling. `spatial`/`effects/Imager` for width (mid/side). Parameters: `out.on`, `out.amount` (0.7 — the output trim after gain and limiter, 0…1 → −∞…0 dB), `out.gain`
(−24…24 dB), `out.limiter` (on), `out.ceiling` (−12…0 dB, −1), `out.release` (10…1000 ms, 100), `out.width`
(0…200 %), `out.lookahead` (0…5 ms, 1.5; Full). Measure: a +12 dB overload never exceeds the ceiling in Full (sample
peaks), in Realtime by at most 0.5 dB (report); width 0 = mono, 100 = unchanged. Face: `VZ.out`; panel: "Level" — Gain,
Ceiling BIG; "Limiter" — switch, Release MEDIUM, Look-ahead and Width sliders; Amount fader. Hand over: Output was my
addition — ask.

### Item 12 — Finish

Measure Realtime and Full latency through Solaris end to end (`transport` latencyMs) and write the real numbers in the
requirements and the face's top bar text; presets `apps/solaris/presets/aether/` (20 or more — a service test counts:
"Pop lead", "Rap", "Ballad", "Choir 3rds", "Radio", "Live stage" in Realtime…), each rendered and measured (none silent,
none clipping; say they are not judged by ear); the plugin's editor test (`plugins/tests/editorTests.cpp`:
`test_aethers_editor_is_its_face`); the VST3 equivalence scene (`instrument/tests/vst3Equivalence.cpp`); the remaining
list row → 🧪 for the whole instrument. Ask the user about the Perform view for Realtime.
