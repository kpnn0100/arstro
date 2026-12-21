---
name: arstro.instrument.aether
description: Use when developing, changing or fixing Aether (Aether by arstro), the vocal chain — its modules (Gate built; Tune, De-ess, EQ, Compress, Warmth, Chorus, Harmony, Delay, Reverb, Output to come), its Realtime and Full modes and their latency, its Rack face (a hue a module, controls sized by importance), its device parameters, its VST3. To BUILD THE NEXT MODULE use arstro.solaris.aether.continue, which holds the order, the state and the how.
---

# arstro.instrument.aether — Aether by arstro

> Load `arstro.instrument` first. What is left, in order, and how to build each: `arstro.solaris.aether.continue`
> (`.claude/skills/` at the repo's root) — one module a run, each checked by the user before the next.

**What it is.** One device for a voice: `x → Gate → Tune → De-ess → EQ → Compress → Warmth`, sends Chorus / Harmony /
Delay / Reverb, then Output. The user, 2026-12-21: *"now make me Arstro Aether / this will be a filter use for vocal"*.
Two modes: **Realtime** (no added delay — for singing through it) and **Full** (look-ahead inside ONE fixed delay of
48 ms that a host compensates). **Built so far: the Gate.**

## Files (in `apps/solaris/instrument/aether/`)

| part | file |
|---|---|
| sound | `dsp/Aether.{h,cpp}` the chain and the Full budget's pad (`latency()`, `latencyMs(full)`); `dsp/Gate.{h,cpp}` (also `aether::Lag`, a whole-sample delay); math `dsp/README.md` AE-0, AE-1 |
| device | `device/AetherDevice.cpp` — `instrument::aether()`: `mode`, `gate.on/amount/threshold/range/attack/hold/release/lookahead`; readings `gate.level`, `gate.gain`. APPEND ONLY |
| face | `face/AetherEditor.{h,cpp}` behind `AetherAccess` — 960 × 432: `modeRect(0…1)`, `tileRect(0…10)`, `powerRect()`, `pictureRect()`, `controlRect(param)`, `hits()`; LIVE `shown(param)`, `modeAt()`, `powerLit()`, `fullOnlyLit()`; `latencyText()` |
| in Solaris | `face/AetherInSolaris.h`; wired in `DevicePanel::build` / `layout` / `readingsH`, `FloatWindow.cpp` `openDevice` |
| in its plugin | `face/AetherInPlugin.h`; `plugins/InstrumentEditor.{h,cpp}` |
| its plugin | `vst3/plugin.cmake` — `ArstroAether.vst3`, "Aether by arstro", kFxVocals, ids A2452B34-A82E40B9-9404CE75-E4F63A5A / 186219B7-4FD04726-877BF67D-F8417888 (FROZEN) |
| hues | `apps/solaris/app/Theme.h` `aether::hue(module)` and its few neutrals |
| requirements | `docs/requirements.md` (REQ-aether-1…14 the design, 15…17 as built); Solaris R-FX-23, R-UI-39 |
| design | `docs/design-options-4.html` — the Rack, chosen (`MODS`, `LAY`, `COL`, `VZ`); rounds 1–3 are history |

## Tests

`instrument_aether` (`tests/aetherTests.cpp`, seven) · `instrument_integration` (`tests/integration_checks.py`, scenario
`aether <mode>` in `instrument/tests/render.cpp`) · `vst3_equivalence` (its scene) · `vst3_validate_aether` ·
UI `test_aethers_window_is_its_rack` (frames `aether.png`, `aether-full.png`, `aether-off.png`) · plugin
`test_aethers_editor_is_its_face` · the catalog's name list and the "+ Effect" menu's five.

## Decided

- The user chose the Rack; their taste: one fixed size, a hue a module, no empty space, controls sized by importance
  ("box will not work"), nothing moving for decoration, the main face simple.
- Parameters are only appended; a Full-only control stays a parameter and is dim, "Full only", undraggable in Realtime.
- Full = one fixed 48 ms (`kFullBudgetMs`); every module's look-ahead must fit inside it; the pad is what is left.
- A stopped song's reading is exactly 0: the face treats it as "nothing to read" and draws its example phrase.
- Solaris writes renders as 24-bit WAV — read them by their sample width when measuring.

## Open

The user's check of the Gate (and whether it stays — it was Claude's addition); ten modules; the key and scale in the
bar (with Tune); the plugin's reported latency in a real host is unchecked; no live window, no real voice yet.
