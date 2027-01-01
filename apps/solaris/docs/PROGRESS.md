# Solaris — Progress Ledger

**The only authority on what is done and what is next.** Committed, so work resumes on any machine.
A session reads **NEXT**, does one task, updates this file, and commits — in the same commit.

- Rules: `.claude/skills/arstro.rule` · `.claude/skills/arstro.rule.design`
- Skill: `.claude/skills/arstro.solaris.implement` (the DSP half: `arstro.dsp.implement`)
- Intent: [`../REQUIREMENTS.md`](../REQUIREMENTS.md) · As-built: [`requirements.md`](requirements.md)
  · Format: [`project-format.md`](project-format.md) · Audio: [`../../../docs/audio-format.md`](../../../docs/audio-format.md)
  · Architecture: [`architecture.md`](architecture.md) · Defects: [`DEFECTS.md`](DEFECTS.md)
  · Why it is shaped like this: [`discussion.md`](discussion.md)
- Legend: `[ ]` not started · `[~]` in progress · `[x]` done + verified · `[!]` done but UNVERIFIED

*Last updated: 2026-12-30 — Live acoustic (R-LIVE-4 … 7); the text field's caret (D-34); macro knobs (R-CTRL-4); named MIDI ports, an instrument fixed to one, several lines live, macros with capture (R-MIDI-4/5/6, R-CTRL-3).*

---

## NEXT

**2027-01-02 (one input of an interface).** `[x]` R-DEV-13 — EVO 4 Input 1 and 2, each mono, through the card's own driver.

**2027-01-01 (D-37).** `[x]` R-DEV-12 — a stopped output no longer stops Solaris; it is said.

**2027-01-01 (D-36).** `[x]` An instrument added by itself has its track at once (R-LANE-3 amended).

**2026-12-31 (a sound card itself).** `[x]` R-DEV-11, R-SYNOS-7 — the ALSA driver, measured on the ES8388 of an RK3588 at
64, 128 and 256 frames. `[!]` an EVO 4 has not been tried, nor the plugging of a real one, nor real-time priority.

**2026-12-30 (Solaris on synos).** `[x]` R-SYNOS-1 … 5 — `solaris-synos`, an app of the touch stack: fingers, the
on-screen keyboard, a file page, autosave on leaving. `[!]` a real finger on a real panel, two of them above all, and
the sound by ear are untried. Open: real keys outside a field, a clipboard shared with synos.

**2026-12-30 (Live acoustic).** `[x]` R-LIVE-4 … 7 — the accepted page built: `LiveView`, pinned numbers (`pin`, `#apin`),
meters with the song stopped (D-35), windows down to 800 × 480, `solaris --live`. `[!]` a real small panel, a finger, a
real MIDI controller and the sound by ear are untried; the show's recording (on the page's Monitor) is NOT built. NEXT:
the user's rehearsal; then Live beat (the song runs), Live looping.

**2026-12-30 (the text field's caret).** `[x]` D-34 — the caret and the selection stand where the letters end (they were
placed by a guessed width), Backspace takes a whole Vietnamese letter.
`[x]` R-UI-40 — a click, Left / Right, Home / End move the caret; typing, Backspace and Delete work there.
`[x]` R-UI-41 — a part of the text selected (Shift+arrows, a drag, Shift+click, a double click, Ctrl+A), copied, cut and
pasted through the desktop's clipboard. `[!]` the real window's clipboard is compiled and read, not driven live.

**2026-12-30 (macro knobs).** `[x]` R-CTRL-4 — the song's knobs, turned by a CC of a named port, linked to any number by a
formula, their destinations listed; heard live with the song stopped or playing, no engine rebuilt. `[!]` a real
controller and the user's ears not yet. Decisions: the control is the SONG's (as a macro's trigger), not the machine's as
`map add`; the first link moves the knob, not the number; a switch or a choice is not linkable (a macro sets those).

**2026-12-30 (a port's range on a piano).** `[x]` R-MIDI-4 amended: every port on Settings › MIDI has an 88-key piano — keys
played light where they arrive, the left button dragged across sets the range. `[!]` the user's own keyboard not tried.

**2026-12-30 (a live show: MIDI ports, fixed instruments, macros).** `[x]` R-MIDI-4/5/6, R-CTRL-3 — Settings › MIDI
names devices and chains ports; "MIDI Input…" fixes an instrument; every line monitored On is heard beside them; View ›
Show Macros captures a key, builds or records what it does. `[!]` virtual keyboards and fake sound devices only: the
user's keyboard, microphone and ears not yet; Windows cross-built, not run, and does not notice a device plugged in
later. NEXT: the user's rehearsal, then what it shows. Decisions: a macro sets the song's REAL values (undo steps, "unsaved"),
as a mapped control does; a trigger is the key as pressed, so a transpose never moves it; a value it could never take is
refused when written.

**2026-12-22 (a performance mode — proposed).** `[~]` three options as one working page,
`docs/performance/design-options.html` (R-LIVE-1, R-LIVE-2): A Stage, B Launch, C Rig. Nothing built; NEXT is the user's
choice. Aether closed by the user (*"aether is done"*): its items 11 (Output) and 12 (Finish) are not built.

**2026-12-21 (files dropped from outside).** `[x]` audio (and .mid) dragged from the file manager onto the window: one
`clip add --src` a file, its own sample strip, at the pointer's beat (R-BROWSE-5). `[!]` the GTK drop signal was not
tried with a real drag; no hint follows the pointer while the files are held.

**2026-12-22 (the line added or chosen sounds).** `[x]` R-REC-6: `input add` arms its line and monitors it ("on") — heard at
once; a track's header clicked sends `strip arm` — the keyboard plays the chosen instrument, the chosen input is heard.
`[!]` fake devices only; on Windows neither the keyboard nor the microphone has been tried by anyone yet.

**2026-12-21 (an input kept close).** `[x]` `core/TrimIn.h` (R-REC-5): the default input's backlog — what its device
captured before the first read, up to half a second — is dropped instead of standing as delay. `[!]` simulated capture
only; not measured on a real interface. Shared-mode output (WASAPI shared / the sound server) still adds its buffers:
an exclusive or ASIO driver is not built.

**2026-12-21 (MIDI on Windows).** `[x]` `host/MidiWinmm.*` — MIDI input, a surface's output and the transport keys on
Windows through winmm (R-MIDI-2 amended), in the window and both command-line tools; the byte rules tested everywhere
(`solaris_midi_bytes`). Audio in on Windows checked: already whole (WASAPI capture, device list, 2026-12-13). `[!]`
cross-built with mingw only — neither MIDI nor audio has run on a real Windows machine.

**2026-12-22 (Aether, items 9 and 10 of 12: Delay and Reverb).** `[x]` Harmony accepted by the user ("continue implement both
delay and reverb Aether" — two items in one run at their word). `[x]` Delay (REQ-aether-25): `dsp/Echo`, in the song's time or free, 11
parameters. `[x]` Reverb (REQ-aether-26): `dsp/Room` over Entangle's network, four types, 11 parameters. `[x]` found on the way: an export ended at
the first silence after the song, so a slow echo's return was lost — R-RENDER-3 amended, the file waits 6 s and still ends where the sound does; songs
without such echoes keep their bytes. `[!]` unheard and unseen by the user; no real voice. NEXT for Aether is the user's word on both, then
Output (a limiter block in the DSP library first) — `arstro.solaris.aether.continue`.

**2026-12-22 (Aether, item 8 of 12: Harmony).** `[x]` Chorus accepted by the user ("continue implement Harmony Aether"). `[x]`
Harmony (REQ-aether-24): `dsp/Harmony`, up to eight voices at intervals of Tune's key and scale, 48 parameters, a list on the
Rack to add, mute and remove them; measured end to end. `[x]` the ear taken out of Tune into `dsp/Ear`, Tune's sound the
same sample for sample. `[!]` unheard and unseen by the user; no real voice. NEXT for Aether is the user's word on
Harmony, then Delay — `arstro.solaris.aether.continue`.

**2026-12-22 (Aether, item 7 of 12: Chorus).** `[x]` Warmth accepted by the user ("continue implement chorus Aether"). `[x]`
Chorus (REQ-aether-23), the first send: `dsp/Chorus`, 2, 4 or 6 swinging copies, 8 parameters, its panel on the Rack;
measured end to end. `[x]` a catalog test refuses a choice named by a bare number. `[!]` unheard and unseen by the user;
no real voice. NEXT for Aether is the user's word on Chorus, then Harmony — `arstro.solaris.aether.continue`.

**2026-12-22 (Aether, item 6 of 12: Warmth).** `[x]` Compress accepted by the user ("continue implement warmth Aether"). `[x]` the
DSP library's `Oversampler` (REQ-resample-4). `[x]` Warmth (REQ-aether-22): `dsp/Warmth`, three curves, 7 parameters, its panel
on the Rack; measured end to end (level −0.2 dB at the defaults; off = dry). `[!]` unheard and unseen by the user; no real
voice. NEXT for Aether is the user's word on Warmth, then Chorus, the first send — `arstro.solaris.aether.continue`.

**2026-12-22 (Aether, item 5 of 12: Compress).** `[x]` the EQ accepted by the user ("continue implement compression Aether").
`[x]` Compress (REQ-aether-21): `dsp/Compress` over Venturi, 11 parameters, 2 readings, its panel on the Rack; measured end to
end (phrases 18 dB apart: 13.5 at the defaults, 6.9 driven; off = dry). Decision: Amount scales the makeup as well as the
ratio, so that 0 is the sound itself. `[!]` unheard and unseen by the user; no real voice. NEXT for Aether is the user's word
on Compress, then Warmth — `arstro.solaris.aether.continue`.

**2026-12-22 (Aether, item 4 of 12: EQ).** `[x]` De-ess accepted by the user ("continue implement eq Aether"). `[x]` the EQ
(REQ-aether-20): `dsp/Eq` over Prism, 11 parameters, its panel on the Rack; measured end to end (220 Hz +1.51, 3.2 kHz
+2.51 dB at the defaults, the same linear; off = dry). Decision: Full's fixed delay is 120 ms (was 48) — a linear phase needs
58 of it, and 16 are kept for the modules to come, so that it changes once. `[!]` unheard and unseen by the user; no real
voice. NEXT for Aether is the user's word on the EQ, then Compress — `arstro.solaris.aether.continue`.

**2026-12-22 (Aether, item 3 of 12: De-ess).** `[x]` Tune accepted by the user ("continue implement Aether"). `[x]` De-ess
(REQ-aether-19): `dsp/DeEss`, 8 parameters, its panel on the Rack; measured end to end (an "s" −4.4 dB at the defaults,
vowels 0.00, off = dry). Decision: the split cut is twice as wide as the detector — as narrow, it missed its range on a
real width of "s" (the test caught it). `[!]` unheard and unseen by the user; no real voice. NEXT for Aether is the
user's word on De-ess, then EQ — `arstro.solaris.aether.continue`.

**2026-12-21 (Aether, item 2 of 12: Tune).** `[x]` the Gate accepted by the user ("ok, next implement tune"). `[x]` Tune
(REQ-aether-18): the DSP library's `PitchTracker` + `Psola` (REQ-pitchtracker-1, REQ-fx-psola-1), `dsp/Tune`, 25
parameters, its panel on the Rack (steppers, note keys, button rows, a switch), measured end to end (45 cents flat →
440.00 Hz; C♯+20 → D; vibrato ±33 → ±9 ct). Decision: Realtime is now a flat 10 ms (was 0) — latency by mode only.
`[!]` unheard and unseen by the user; no real voice; a new low note is read only after ~43 ms. NEXT for Aether is the
user's word on Tune, then De-ess — `arstro.solaris.aether.continue`.

**2026-12-21 (Aether, item 1 of 12: the Gate).** `[x]` the instrument folder, the chain and its two modes (Realtime 0,
Full 48 ms — compensated), the Gate (REQ-aether-15, measured), the Rack face at 960 × 432 with ten tiles "soon"
(R-UI-39), "+ Effect" › Aether (R-FX-23), `ArstroAether.vst3`. `[!]` unseen and unheard by the user; no live window, no
real voice; the plugin's latency in a real host not checked. NEXT for Aether is the user's word on the Gate, then
Tune — `arstro.solaris.aether.continue`.

**2026-12-21 (the input, made easy).** `[x]` an input line's lane is its TRACK (R-LANE-3 amended): the take lands on
it, its header has the arm ring, a device combo, Rename…, Delete Input (R-REC-3). `[x]` a header clicked chooses the
line R records — `transport record --strip` (R-REC-4). `[x]` the take is pre-effect, pre-fader — measured. `[x]` a
track renamed renames its strip (R-LANE-9). `[x]` a device chip's menu removes any device, an offline or unknown one
too (R-MIX-25). `[!]` the offline plugin's chip was not tried in a window (the service removes an unknown type — seen
from a shell); no real microphone; unseen by the user. OPEN still: "temp folder" for takes.

**2026-12-21 (the user's six items).** `[x]` a deleted instrument leaves nothing behind (R-MIX-24: its tracks and the
patterns only it played go with it — the user: "when delete an instrument, it still there"). `[x]` Settings in titled
segments, MIDI input on the MIDI page (R-SET-7). `[x]` an input as an instrument: `input add`, "Audio Input" in the
browser, its device from the line's menu (R-REC-3). `[x]` R records; with nothing armed the first input line is armed;
begun while playing it starts where the song is; the take lands on the line's own lane (R-REC-4). `[x]` an output from
the mixer: `output add`, "New Output…" and "Device of <port>…" in the Out menus, the master's Out names its device
(R-DEV-10). `[!]` all of it through the fake devices of the tests — no real microphone or second sound card was
recorded or played; not seen by the user in a window. OPEN (asked): the user said takes go in a "temp folder at
project place" — they are written to `<song folder>/Recordings/` as before; an unsaved song still refuses an audio
take ("save the song first"). Decisions: an input line's lane is a PLAIN lane found by its name (a track stays an
instrument's, R-LANE-3 untouched); the device is not drawn on the strip (no room) — it is in the menu and the model.

**2026-12-17 (Grand's face).** `[x]` Grand's own face, "Night" (R-UI-38, REQ-grand-15) — the design the user chose of
three rounds of pages (`instrument/grand/docs/design-options-3.html`, K): the piano seen from the keys, six dials,
every other value in a Details sheet; in Solaris and in the plugin's editor. `[x]` microphones that move
(REQ-grand-13: `mic.height/.lalong/.lacross/.ralong/.racross`, appended; bit-equal at their defaults; through
`solaris-cc`, lifted 0.4 m: C2's 55–260 Hz −9.7 dB, 2–4 kHz unchanged). `[x]` the device says what rings
(REQ-grand-14: nine readings). `[!]` seen only in the UI test's frames, not by the user in a window; whether the
readings stay live during a `note preview` with the transport stopped was not checked (the face draws a clicked key
by the laws either way); the lifted microphones are measured, not heard; no touch layout; a parameter bound to a
formula is not drawn where it plays on this face. NEXT: the user's eyes and ears on it.

**2026-12-13 (Grand).** `[x]` a physically modelled grand piano, Grand by arstro (R-INST-20, REQ-grand-1…12):
`instrument/grand/` — implicit felt hammer, modal stiff strings, unisons coupled through the bridge, a soundboard of
bending modes, dampers, pedal, sympathetic strings; fitted to and measured against a real grand
(`instrument/grand/docs/calibration.md`); `ArstroGrand.vst3`; third in the instrument menu, on the default panel.
`[!]` not heard by the user (`grand-demo.wav` at the repo root is a render through `solaris-cc`); no face of its own, no
presets, no phantom partials; the plugin not tried in a host. NEXT: the user's ears, then what they say.

**2026-12-13 (no limit on instruments).** `[x]` the user: "adding it, remove the rule, that rule is only for base
developement, now it time to extend" — R-INST-16's limit withdrawn (its clean-out stands); the two tests that counted
instruments count none.

**2026-12-09 (the lab: one wall, one floor).** `[x]` R-UI-36e (user request): the user chose option A of five drawn
(`instrument/pulsar/docs/lab-layouts.html`) — sources the whole top left to a wall at 660, filter + amp over the
modulation (one screen, six tabs) and its macros, effects and control under the floor. NEXT: the user's test.

**2026-12-08 (the lab: noise in the sub, amp over a wide filter, one wall).** `[x]` R-UI-36d (user request). NEXT: the
user's test.

**2026-12-08 (the lab: the sources lead).** `[x]` R-UI-36c (user request): Sources 640 wide with 250-wide oscillator
screens; Filter + Amp 260, Modulation 280, their screens shorter; five macro rows in view. NEXT: the user's test.

**2026-12-08 (the lab's compact layout; wavetable presets).** `[x]` R-UI-37 (the user accepted the page and asked
for it built): `pulsar --layout compact` is the lab face at 800 × 480 — a rail of sections, finger-sized cells, a strip
with a fine step and a MOD sheet of sources to tap. `[x]` 46 presets made of wavetables (user request: "especially
bell and dubstep bass"): 20 in a new folder Bell, 20 in Dubstep, six more; every one rendered and its level measured;
none judged by ear. `[!]` UNVERIFIED: on a real touch panel; by ear. NEXT: the user's test.

**2026-12-08 (the lab: sheets over the page, macro names, eased lists, a light drag).** `[x]` R-UI-36b, R-INST-19
(user request): the page stays drawn under the browser and the voice sheet; `device label` and a macro's name typed;
the lists' rows eased; a held control told to the song a frame at most. A COMPACT design for a small touch screen is
on localhost for the user to accept (`instrument/pulsar/docs/lab-compact.html`) — not built. NEXT: the user's word.

**2026-12-08 (the lab's presets; a window it fits).** `[x]` R-UI-36a (user request after seeing the lab): the bar's
previous · name · next · save · save as; the name's browser of folders; a step within the folder in its listed order;
the default and shipped presets never written over; the face scaled down into a window kept inside the app. NEXT:
the user's test.

**2026-12-08 (Pulsar's lab face).** `[x]` REQ-pulsar-17…19, R-UI-36 (the user accepted the page on localhost): in
Solaris Pulsar is one flat page — sources, filter, amp, modulation, an effects rack, the selected control — where a
right-click, a dropped source and a typed equation write the same matrix route; macros to twenty, vel and pitch as
sources, thirty-two routes, the rack reordered. `[!]` UNVERIFIED: by the user on a display. NOT in it (said to the
user): an effect twice in the rack, functions in an equation, macro names, the Paper tone, the plugin's editor and the
standalone (they keep the machine face), per-voice vel / pitch. NEXT: the user's test.

**2026-12-08 (Pulsar's oscillators are wavetables).** `[x]` REQ-pulsar-12…16, R-INST-18, R-UI-35 (user request; face
option B picked on localhost): the wavetable layer is withdrawn — each oscillator plays a shape or a table (`basic` …
`fold`, `user`) at `position`; `device table <dv> <osc> --src <file>` makes a sound the oscillator's table (its note
found, or a table file as it is) and the song keeps the cycles; old songs and presets are migrated at open, said; the
plugin's parameter ids are frozen in a file so the layer's leave without moving the rest. `[!]` UNVERIFIED: by ear
(the user's); the plugin in a host; the live window on a display. Open: a way to give the PLUGIN's editor a sound;
the standalone plays the basic table for `user`. NEXT: the user's test — `sugaryside-pro-tables.slp` is their song
migrated (1–3 dB louder in the mids: the tables now play through the oscillators' unison).

**2026-12-07 (Pulsar plays a wavetable file).** `[x]` REQ-pulsar-11 (user request, for the Sugary Side remake: Serum's
patches by Pulsar with Serum's own tables): Pulsar takes a sample (`--sample` / `<dv>.sample`) and its layer's `wt.table`
= `sample` plays it, cut into 2048-point cycles — a Serum table's frames. Measured through solaris-cc with Serum's
`MsPw.wav`: its first and last frames give different harmonics, both unlike the basic table. `device draw` now refuses a
device whose sample is a wavetable (it took "plays a sample" for "is a drum"). The plugin has no file: basic table there.
`[x]` D-33: a render of a bridged plugin (Serum through yabridge) with a value set was silent — its values now go in a
block of silence, not an empty one.

**2026-12-07 (lanes and dock).** `[x]` the user's list: a track's header focuses its strip in the dock (R-LANE-8); the view
slides at the edge — a scrub held there, a playing playhead past 85 % (R-TIME-9); zoom has no floor and stays at the pointer,
the wiggle gone (R-UI-33, amends R-UI-17(b)); audio clips draw their waveforms (R-UI-34); a strip's menu mutes and solos it
(R-MIX-22). `[x]` "optimize midi open": D-32 — not slow, FROZEN: after a pause a click drew one frame, so the opening
roll stalled until the mouse moved (the activity stamp was the last frame's clock); fixed and guarded. `[x]` right-clicking
any S with something soloed unsolos every strip in one line (R-MIX-23). `[x]` a selection's clips resize
together from one clip's end (R-CLIP-13). `[x]` and their fades from one clip's handle (R-CLIP-14). `[x]` an export shows how far it is —
stage, percent, song time, elapsed, time left, file k of n (R-RENDER-5). `[x]` 2026-12-08: Settings › Plugins — the plugin
folders the user's to add and remove, Scan now, what it found and could not read (R-VST-12). NEXT: the user's test.

**2026-12-05 (Venturi).** `[x]` the compressor, Venturi by arstro — design C3 "Tall" (R-FX-22, R-UI-32,
REQ-venturi-1…7), `ArstroVenturi.vst3`, in "+ Effect". `[!]` not heard by the user; the window and the plugin not tried
by hand; the plugin has no side-chain bus. NEXT: the user's test (step 5 of
`arstro.solaris.instrument.development.remaining`).

**2026-12-05 (web).** `[x]` `solaris-web`: the window's UI in a browser on this machine (R-WEB-1) — the same App
streamed to `http://127.0.0.1:8796/`. `[!]` not tried by the user in a real browser; no screen reader, agent or file drop
there yet.

**2026-12-04 (Entangle).** `[x]` the reverb, Entangle by arstro — design A narrowed, knobs left in two columns (R-FX-21,
R-UI-31, REQ-entangle-1…7), `ArstroEntangle.vst3`, in "+ Effect". `[!]` not heard by the user; the window and the plugin
not tried by hand. NEXT: the user's test (step 5 of `arstro.solaris.instrument.development.remaining`).

**2026-12-04 (one folder each).** `[x]` every instrument WHOLE in `apps/solaris/instrument/<name>/` — sound, device,
face, VST3, tests, docs, skill; the DSP library is the building blocks and offers nothing; Solaris offers the catalog of
`ARSTRO_INSTRUMENTS` (R-UI-30 amended, R-DSP-1/-2 amended). `[x]` `ArstroPrism.vst3`. `[!]` Prism's plugin not tried in a
third-party host; it draws no spectrum.

**2026-12-04 (instruments).** `[x]` every instrument's Solaris side in `apps/solaris/instrument/<name>/`; a
window names our device `<Name> by arstro — on <strip>` (R-UI-30); skills `arstro.instrument` + `arstro.instrument.<name>`
(pulsar, drumfactory, trueposition, prism) in those folders — keep each current with its instrument.

**2026-12-04 (Prism).** The user is remaking a song (Sugary Side) and asked for its effects one at a time, the EQ first.
`[x]` DSP `prism` (REQ-prism-1…7): 24 bands, mid / side, IIR or linear-phase FIR, the output's spectrum; offered by
"+ Effect" with the generated panel (R-FX-20). `[x]` Prism's own face (R-UI-29) — design D, picked from
`instrument/prism/design-options.html` (serve the folder and open it; the page is the reference for layout, colours and the
gestures), with the IIR / FIR switch, the spectrum behind the curve and the ±12 → ±24 dB scale. `[x]` `<strip>.level`
in formulas (R-AUTO-15): `dv_3.band1.gain==0-9*ch_1.level` ducks a band by the kick — the face draws a bound band where its
formula puts it. `[ ]` **NEXT: `ArstroPrism.vst3`** (the face needs a `PluginPrismAccess` in `plugins/InstrumentEditor`). `[ ]` then the
next effect for the Sugary Side remake (reverb, compressor, limiter, delay). `[!]` Prism not heard by the user, its window
not tried by hand. `[!]` `test_the_cpu_in_the_song_bar` is timing-dependent: it failed about half its runs while the
machine's load was over 20 (another session's work), and passes otherwise.

**2026-12-04 (True Position).** `[x]` the user's JUCE plugin ported: DSP `trueposition` (REQ-trueposition-1…7), in Solaris's
"+ Effect" with its own face (R-UI-28, R-INST-16 amended), and `ArstroTruePosition.vst3` with the same face. `[!]` not heard
by the user, not opened by hand in a live window or a third-party host.

**2026-12-04 (later).** `[x]` a clip's start trimmed from its left edge — audio, MIDI, automation (R-CLIP-12); `[x]` a range
exported — the loop region or a marker's section (R-EXPORT-2).

**2026-12-04.** `[x]` the dock's cards fit its height, the wheel sideways (R-MIX-21); `[x]` Settings › Audio: CPU limit and
engine threads (R-PERF-4); `[x]` a silent Pulsar costs nothing (DSP (A23)); `[x]` `build/` at -O2. `[ ]` OFFERED: a GPU
drawing back end for the window (Artboard has only Cairo and Canvas2D). `[!]` the live window not tried by hand.

**2026-12-03 (third list).** `[x]` a note edit while playing keeps what sounds (R-PLAY-4); `[x]` Shift once makes a drag a
copy, notes and clips (R-ROLL-12, R-CLIP-9 amended); `[x]` Duplicate Instrument, `strip duplicate` (R-LANE-7); `[x]` the
right button erases what it passes in the roll (R-ROLL-17); `[x]` the roll's play no longer loops unless its loop key is
lit (R-ROLL-6 amended). `[x]` the sound-design skill has `references/where-to-edit.md`. `[ ]` ASKED: whether "don't auto
loop the midi" also meant a clip dragged longer than its pattern repeating it (R-CLIP-2) — not changed. Nothing tried by hand.

**2026-12-03 (later), the user's second list.** `[x]` Drum Factory: 157 recipes in nine kinds, the list by kind (R-UI-27; DSP
REQ-drumfactory-7). `[x]` Pulsar: 181 presets in seven feature folders (Pulsar P-PRESET-2); its window short (672) and of
one size (R-UI-26); Delete Instrument on a track's menu (R-LANE-6). `[x]` Pulsar's compact layout — the user picked B without the piano; built
(Pulsar P-UI-10, `apps/solaris/instrument/pulsar/app/PulsarCompact.*`; standalone only). `[!]` unverified on a real touch screen. Nothing heard by ear.

**2026-12-03, only Pulsar and Drum Factory (R-INST-16; DSP REQ-device-14).** `[x]` The user, asked: delete every other
instrument fully, and the effects too. The DSP registry offers the two; Solaris's defaults, metronome, menus, grammar
(`strip duck`, `clip slice --kit` gone), templates, presets and tests follow; the demo songs and the Prelude are deleted.
Whole tree green (DISPLAY unset: `solaris_equivalence` skips — never run it on `:1`). Unverified: the metronome's new tick
by ear. Not done: the lab skills' scripts (`arstro.solaris.sound.design`, `.compose.melody`) still name removed types.

**2026-12-03, the user's list (same day).** `[x]` The roll edits a selection together, Ctrl+wheel on its lanes, length lines
on the stems, a delete is silent (R-ROLL-15, -16; R-ROLL-7 amended); a track's header opens its instrument (R-LANE-5); no
"Piano Roll" in the instrument window (R-ROLL-1 amended). `[x]` Pulsar's window in Solaris is the standalone's own code —
`PulsarDeck` (R-UI-25); Init / Save / Save As, Init never overwritten (R-PRESET-4; Pulsar P-UI-8). `[!]` Unverified by hand
in a live window; the held key in Solaris is a preview (one at a time, a fade at release) — a live note path is NEXT if
the user wants the keybed to play chords there. Drum Factory: no standalone app exists (plugin + Solaris share its face).

**2026-12-02, Drum Factory (R-INST-15, R-UI-24, R-VST-11; DSP REQ-drumfactory-1…6, REQ-vst-11).**
- `[x]` the engine, its twelve kicks (each on its root), the VST3 "Drum Factory by arstro", its face in the plugin and
  in Solaris's window, `device draw`; Pulsar renamed "Pulsar by arstro". Whole tree green; frames looked at.
- `[!]` UNVERIFIED: either plugin's editor in a real host window; Solaris's window by hand (drawing with a mouse has
  only been the tests' pointer); every sound by ear.
- `[ ]` Not built: Drum Factory as an application of its own (Pulsar has one); a kit of pads; loading an audio file
  into Drum Factory's face (Solaris's `set <dv>.sample=<file>` does load one — the face then shows and edits it).

**2026-12-02, only Pulsar is a plugin (R-VST-10; DSP REQ-vst-9, -10).** `[x]` Basic Synth and Drum Machine no longer
built or installed as VST3; hosting tests moved to Pulsar; the plugin reports its latency. Next plugin: **Drum
Factory** (`apps/drumfactory` — requirements and prototype designs first; nothing built).

**2026-12-02, Pulsar's sixth pass (Pulsar P-UI-6; R-PRESET-1 amended).** `[x]` a preset's `category` line is read
past here; sixty-two presets ship for `pulsar` in ten genre folders. `[ ]` Solaris's own Presets menu is still one
flat list a type — sixty-two rows for Pulsar: a submenu a category is the next step if the user wants it here too.

**2026-12-02, Pulsar's fifth pass (R-UI-23; DSP REQ-pulsar-10).**
- `[x]` **R-UI-23** the demo's face element by element (lamps, word keys, cyan movers, the preset and meter in the
  nameplate, no header strip, wheels and keybed); an LFO's curve drawn on its screen; a source's tab dragged. DR-UI-23.
- `[!]` "Exactly 100 % the demo" is NOT met in three named places (R-UI-23 (a)): more knobs than the drawing, Roboto
  not the drawing's typeface, minimal tabs by the user's own earlier word. The user has not yet seen this build.

**2026-12-02, Pulsar's fourth pass (R-UI-22; DSP REQ-pulsar-9).**
- `[x]` **R-UI-22** the designed Main page (the mock-up's), fixed whatever the window; Env 1…3 and LFO 1…3 as stacks;
  a source's badge dragged onto a knob; the knob's dot; minimal tabs. DR-UI-22.
- `[x]` **REQ-pulsar-9** three envelopes of the keys and a third LFO as sources; the matrix's LFOs renamed 1…3.
- `[ ]` Not built, said so: a macro is not draggable (assign it on the Matrix page); the envelopes are one for the
  whole instrument, not one a voice (Serum's are per voice) — a per-voice matrix is a DSP task in the analog voice.

**2026-12-02, Pulsar's second pass (R-UI-20, R-INST-14 amended; DSP REQ-pulsar-5…8, REQ-device-13).**
- `[x]` **R-UI-20** pages that fit, selectors, lamp keys, screens that take the spare height. DR-UI-20. D-31 found and
  closed. `solaris_plugin_editor` 8, `solaris_app_ui` 110, whole tree 82 of 82.
- `[x]` **R-INST-14 amended** thirteen slots, the wavetable layer, LFO 2 / 3, four macros, the matrix; twenty presets.
- `[x]` **The look — R-UI-21.** Shown five options (`apps/solaris/instrument/pulsar/app/docs/face-options.html`), the user chose festival
  neon; the Neon skin is Pulsar's, in Solaris, the plugin and the application. DR-UI-21. Thirty presets now.
- `[!]` Still unverified: every preset by ear; the window and the plugin's editor live.

**2026-12-02, Pulsar (R-INST-14, R-UI-19, R-VST-9; DSP REQ-pulsar-1…4, REQ-vst-8; the application in `apps/solaris/instrument/pulsar/app`).**
- `[x]` **R-INST-14** the DSP library's `pulsar` here with no Solaris code; rack off = the analog synth byte for byte;
  ten factory presets for future bass, dubstep, melodic dubstep and festival trap. DR-INST-14. `solaris_service` 131.
- `[x]` **R-UI-19** the Hardware skin of the generated face, for Pulsar. DR-UI-19. `solaris_app_ui` 110; shot
  `pulsar-window` looked at.
- `[x]` **R-VST-9** `ArstroPulsar.vst3` with its editor. DR-VST-9. `vst3_validate_pulsar`, `vst3_equivalence`,
  `solaris_plugin_editor` 8.
- `[!]` UNVERIFIED: the presets BY EAR (nothing here has been heard by the approver — the Sound Lab is the next step);
  the plugin's editor in a real host window and in a third-party DAW (L5); the Pulsar window live (its GTK host, sound
  through PulseAudio, a MIDI keyboard through ALSA were compiled and never run on a display).
- `[ ]` What Pulsar's voice does not have, said so nobody assumes it: a second LFO, a wavetable or FM oscillator, a
  modulation matrix, a bitcrusher or phaser slot, tempo-synced delay times. Each is a DSP-library task first.

**2026-11-18, Solaris inside Interstellar (R-HOST, for Interstellar R-SONG-2/7).**
- `[x]` **R-HOST-1** `SolarisService::compileVersion` — what `render --version` compiles, at the song's own rate,
  plugins as a render's; Interstellar's engines from it equal `render`'s WAV bit for bit. DR-HOST-1.
- `[x]` **R-HOST-2** `App::setOrigin` — the window drawn and read from a host's frame; (0, 0) unchanged. DR-HOST-1.
- `[!]` UNVERIFIED: Solaris's window by hand inside Interstellar's GTK window (L5).

**2026-11-17, the family standard (cosmo R-FAMILY-0, design rule §2.7) — Solaris's half (R-FAM, DR-FAM).** Runs
beside J4. NOT committed (the tree is shared with the cosmo and interstellar passes).
- `[x]` **R-FAM-1** Settings… in File (no button in the song bar); rows with the keymap's key in the shortcut column,
  rules, disabled rows; the keyboard walks an open menu. `test_the_menus_are_the_familys`; shots `menu-file-open`,
  `menus-vi` looked at. **Tests that addressed rows by position now use `rowOf(ms, menu, label)`** — do the same.
- `[!]` **R-FAM-2** closing the window asks. `App::requestQuit` is tested (a mutant that always quits fails);
  UNVERIFIED: the GTK `delete-event` → `gtk_widget_destroy` path in `linux_main.cpp` was compiled, never run live.
- `[x]` **R-FAM-3** `Save changes to "<name>"?` · Cancel · Don't save · Save, `DestructiveStyle::Auto`. Shot
  `confirm-unsaved` looked at.
- `[x]` **R-FAM-4** the toast is cosmo's `Toast`; its band is pixel-identical to the frames before in four toast shots.
- `[x]` **R-FAM-5** the browser's and the dock's tabs are accent-underlined words. `test_page_tabs_are_underlined` (seen
  red first); shots `browser-tab-mid`, `mixer-tab-mid` looked at.
- `[x]` **R-FAM-6** File › Export Mix as WAV…; context menus Title Case, buttons sentence case; the Rendering… card's
  3 px sweeping bar — **which stands still while the service renders: D-28** (needs the render worker).
- `[~]` **R-FAM-7** Home: the clock and count, the dashed New song card, the build's version — done
  (`test_home_is_the_familys`, shots looked at). **NOT DONE: the relative time on a card — D-29**: the service must
  publish a time in `recents[]` (core; this pass could not touch it).
- `[!]` **R-FAM-8** Ctrl+N / Ctrl+O / Ctrl+Shift+S in the keymap (API documents regenerated), the window title
  `*<song> — Solaris`. `App::windowTitle` and the keys through `App::key` are tested; UNVERIFIED: the GTK title bar and
  real key presses in the live window.
- `[ ]` The older DR entries still cite context-menu labels in their earlier capitals (DR-FAM-6 says so); sweep them
  when one is next edited.

**2026-11-17, the agent in Solaris (the founder: all three apps have an agent and MCP).** Not J4's
line; runs beside it.
- `[x]` **R-MCP-2** `solaris-cc mcp --attach <socket>`: the MCP tools on the song open in the
  window. `solaris_control` 4 of 4.
- `[x]` **R-AGENT-1/2** the conversation in the service: `assist start|send|stop|agents`, the
  model's `assist` block, the two events, the four settings (DR-AGENT-1). `solaris_service` 129.
- `[x]` **R-AGENT-3** the host: `host/AgentRunner` (Solaris's profile + cosmo's `ProcessAssistant`),
  installed by `linux_main.cpp`, the socket opened on demand (DR-AGENT-3). `solaris_control` 5 of 5.
  Unproven: a real Claude Code / ACP agent, and the live window.
- `[x]` **R-AGENT-4** the Agent panel docked on the right of the song, View › Show Agent
  (DR-AGENT-4). `solaris_app_ui` 105; shot `agent-panel` looked at. Unproven: typing in the field,
  the live window, a real agent.
- `[x]` **R-AGENT-5** both music skills have an "Inside Solaris" section.
- `[ ]` The agent cannot hear: a `solaris_analyze` tool (spectrum, onsets, pitch) beside
  `render --measure`.
- `[ ]` The melody and sound-design skills are written for a developer running the lab servers;
  each needs an "inside Solaris" section before an in-app agent is given them.

**► K34** — the user judges drops-011 (a straight eighth-note fade on the saw, a heavy chord-gated lead, a melody pluck, a saw-and-square bass) and dubstep-006 (five new dubstep songs) (melodic dubstep to their specification: hard snare, 8-bit arp, heavy bass and lead) and drops-007 (five clean, thick plucks) in the Sound Lab (http://127.0.0.1:8788/); fold their verdicts into the sound design skill's taste. Owed live checks: Alt+wheel in the GTK window (a desktop may keep Alt+wheel for itself), and the ones before. Owed live checks: N43's language switch in the GTK window (and a Vietnamese desktop's `auto`), N42's screen reader (Orca on an unlocked desktop), D-5, D-9, the resize cursor, N40's video window on a real file, N4's meters in the GTK window, N8's PipeWire playback on a PipeWire server, N16's recording through a real input, N28 against a real surface, N32 against a second real card. B13+ wait (ask).

---

## The build, in order

Each row is one commit (two where a submodule is involved: the submodule first, pushed, then the
umbrella's pointer — `arstro.rule` §7).

### S — specification
- [x] **S0** Second specification (`REQUIREMENTS.md`), `.slp` format, architecture, this ledger, the
      `arstro.solaris.implement` skill; the first specification archived in `docs/history/`.

### D — the sound, in the DSP library (R-DSP, R-INST, R-FX)
- [x] **D1** Primitives: `Biquad` (RBJ) + `ParametricEQ`; `StateVariableFilter` (TPT); `Noise`
      (seeded); `DecayEnvelope` (exponential). `## Math` in each README; unit + integration tests.
      — DSP `1256c64` (REQ-eq-1/2, REQ-svf-1/2, REQ-noise-1, REQ-decay-1); measured against
      formulas recomputed in Python: EQ 0.000 dB, SVF 0.042 dB, decay −298.5 dB/s vs −300.
- [x] **D2** Instruments: `BasicSynth` (2 OSC → SVF → amp ADSR, filter ADSR, unison, noise);
      `DrumMachine` (10 synthesized pads on GM notes, hat choke). — DSP `1fd677f` (REQ-inst-1,
      REQ-synth2-1…5, REQ-drum-1…5); equal temperament to 0.026 cents, kick settles on
      48·2^(tune/12) Hz, choke > 60 dB, every pad sounds and stops, renders byte-identical.
- [x] **D3** `Device` interface + `DeviceRegistry`: synth, drums, compressor, eq, reverb, delay,
      chorus, drive, filter — names, units, ranges, defaults, choices; one factory. — DSP `60a4090`
      (REQ-device-1…4); every parameter of every type at both ends renders finite; a name-written
      parameter matches the RBJ formula to 0.000 dB. DR-DSP-1, DR-INST-1/2, DR-FX-1 written.

### M/E — model and engine
- [x] **M1** `solaris_model`: the `.slp` (parse, serialize fixed point, validate, repair). — DR-FMT-1,
      DR-MIX-4; `solaris_model` 8 tests (fixed point over every node type + unknowns + comments;
      forward-only routing refused naming both ends; 24 structural refusals; 4 repairs counted).
      Device parameters are checked against the registry by the core (V1), not the model.
- [x] **E1** `solaris_engine`: `MixGraph` → devices, strips in mixer order, sends, ports, master;
      sample-accurate notes; pan/fade laws equal to Interstellar's; meters; deterministic.
      — DR-ENG-1, DR-MIX-11; `solaris_engine` 8 tests; its chunking test found a DSP bug (the
      synth's shared noise), fixed in DSP `a16e972`.

### V — the service (rung 1 → 4)
- [x] **V1** `SolarisService` + grammar table + events + `AppModel` + codec; `solaris-cc`; L2 tests.
- [x] **V2** `render` to WAV (master, stems, per port) through the host's writer; audio clips decoded
      through the host's decoder.
- [x] **V3** `api --json|--md` generated, `docs/api.json` + `docs/API.md` committed, drift test.
      — V1–V3 landed as one commit (render needs the host's codecs, the document needs the
      registry and the grammar): DR-SVC-1…3, DR-MIX-2/7/8/9/10, DR-CLIP-2/3, DR-RENDER-1, DR-API-1;
      `solaris_service` 11 L2 tests, `solaris_api_current`; rung 4. End to end with the real CLI:
      drums + synth bass + a sample + a reverb bus, rendered and measured.

### H/P — host and live sound
- [x] **H1** Host: FFmpeg decode, WAV writer (`host/AudioFiles.cpp`); settings + recents files,
      folder listing, device enumeration through PulseAudio (`host/Machine.cpp`). — DR-SET-1,
      DR-HOME-1, DR-BROWSE-1; `solaris_service` 12 tests; on this machine `devices list` finds 2
      outputs (analog, HDMI) and 2 inputs (Brio mic, analog).
- [x] **P1** Real-time playback on one device (the clock): transport, meters, param edits through
      lock-free queues, structural edits by graph swap. — DR-PLAY-1/2/3; live = offline sample for
      sample; edits heard; the audio path allocates nothing (counted); DSP `317bed2`. Plays on this
      machine through PulseAudio.
- [x] **P2** Several devices: followers through an adaptive resampler (a DSP module), latency
      compensation, per-device drift/xrun/latency in the model. — built as N32 (DR-DEV-1, DR-DEV-1a,
      DR-DEV-5) and N8 (xruns, DR-DEV-9); reconciled 2026-10-17.

### U — the UI (cosmo + interstellar family, teal accent)
- [x] **U1** Home + Settings (devices, rate, buffer, folders, port map). — DR-UI-1, DR-SET-2,
      DR-UI-6; `solaris_app_shots` (9 states × 2 sizes, looked at) and `solaris_app_ui` (5 tests,
      every transition caught mid-tween) over the REAL service; the window runs (`solaris`). The port
      map is a `settings set port.<name>=…` line today; its chips come with P2's several devices.
- [x] **U2** Project view: browser, lanes + clips, transport. — DR-UI-3, DR-BROWSE-2, DR-UI-7;
      `clip add --instrument` makes every drop one command (R-BROWSE-3); D-1 found and closed (a
      refused edit announced changes). `solaris_service` 17 tests, `solaris_app_ui` 9 (a tab's
      cross-fade, a clip arriving, moved and removed from a shell — each caught mid-tween; two
      mutants that snap fail it), `solaris_app_shots` 14 states × 2 sizes, looked at. The version
      chip waits for X1.
- [x] **U3** Mixer dock: a tab per mixer, strips (fader, pan, M/S, meter, rack chips, sends), the
      master, the Matrix tab; device panels generated from the registry. — DR-UI-8, DR-UI-5,
      DR-MIX-4 (`targetsOf`, `strips[].targets`); R-MIX-12 amended (groups start open). Cosmo's
      `ContextMenu` and `SliderRow` reused, `SliderRow` with an opt-in formatter. `solaris_service`
      17, `solaris_app_ui` 11 (a fader follows the pointer, a shell's gain travels — a 0 ms mutant
      fails it —, mute eases, the route menu is the service's list, tabs slide, a fold and the dock
      ease, + Effect, a generated panel, a matrix send), `solaris_app_shots` 21 × 2, looked at; the
      window runs. Waveforms and the meters' peak hold wait for U4/P2.
- [ ] **U4** Linked selection; Arrange by Channel; drag and drop onto the dock (an effect onto a
      rack, a sample onto a strip); the audit panel; waveforms (a peaks hook).
- [x] **U5** Note editing: piano roll for the synth, step grid for the drum machine (views of a
      pattern). — built as B6 and H (DR-ROLL-1, step mode); reconciled 2026-10-17.

### B — the 2026-10-09 brief (user: *"no need discussion, implement all needed features"*)
- [x] **B0** Requirements: R-AUTO, R-WIN, R-ROLL, R-VST, R-EDM written; R-INST-4, R-MIX-4 (sidechain),
      R-TIME-4, R-UI-3, R-UI-5, R-SET-3 amended; this phase.
- [x] **B1** Formulas + automation core. — DR-AUTO-1…4; `#aauto`/`#point`/`#abind`; the formula
      language; bindings ordered, loops refused, inert ones audited; evaluated every 64 samples at
      absolute positions; `auto create|add|delete|point …`, `bind clear`, `eval --explain`. Measured:
      a curve renders −5 / −15 dB at beats 2 / 6 within 0.1 dB; byte-identical at chunks 77/128/1000;
      no allocation. Mutants: no control split → chunking test red; no `checkBinding` → refusal test
      red. A silent refusal is now impossible (`dispatch` names it).
- [x] **B2** Undo / redo (R-EDM-1). — DR-EDM-1; byte-exact both ways; a dragged fader is one step
      (mutant: no merging → the depth assertion fails); Ctrl+Z / Ctrl+Shift+Z / Ctrl+Y.
- [x] **B3** The song bar: Settings beside Home, cosmo's menu strip (File / Edit / Song / View), the
      settings sheet's full sections (R-UI-3, R-SET-3). — DR-UI-9, DR-SET-3; new machine keys
      metronome, metronomeLevel, newBpm, newSig, reducedMotion; View folds the dock and the browser,
      eased; `solaris_app_ui` 12; shot menu-file-open, looked at.
- [x] **B4** Windows: the device window, its parameter list with the last change lit, the parameter
      menu — automation, formula, clear, reset (R-WIN-1…4). — DR-WIN-1, DR-UI-5 rewritten; the dock's
      popover panel replaced; `solaris_app_ui` 13 (the light caught mid-ease — a mutant that snaps
      fails it; a typed formula through cosmo's field); shot device-window-bound, looked at.
- [x] **B5** Automation on the timeline (R-AUTO-6). — DR-AUTO-5; `solaris_app_ui` 14 (a dragged
      point drawn under the pointer, one move on release, nothing jumps; a shell's edit eases — a
      mutant that snaps fails it); shot automation-rows, looked at.
- [x] **B6** The piano roll window: `note move`, velocity, snap, step mode, quantize + swing
      (R-ROLL-1…5, R-EDM-6). — DR-ROLL-1; DSP REQ-device-6 (the registry names a kit's keys);
      `solaris_service` 21 (move, resize, re-velocity, replace on landing, quantize + swing, refusals);
      `solaris_app_ui` 16 (a note fading in and out, a drag drawn under the pointer and one move, the
      modes cross-fading — mutants that snap the fade or the mode fail them); shots piano-roll,
      piano-roll-note-in, step-mode, looked at.
- [x] **B7** The mixer: "+ Line", relink — `strip relink`, "Play through" (R-MIX-13/14). — DR-MIX-13;
      `solaris_service` 22 (relink moves every clip, one undo; refused onto a bus, across kinds, onto
      itself, with nothing to move); `solaris_app_ui` 17 (the new card growing in and "+ Line" caught
      sliding — a mutant placing it from target widths fails it); shots mixer-add-line,
      clip-play-through, looked at. Every DR anchor re-checked with a script; 40-odd that had drifted
      since U1 re-pointed.
- [x] **B8** VST3: the SDK, Basic Synth + Drum Machine as plugins, the shared normalisation, validator,
      plugin = device sample for sample (R-VST-1…5). — DR-VST-1; DSP REQ-device-7, REQ-vst-1…5
      (`4ab11ad`); SDK v3.8.1 (MIT) at ~/sdk/vst3sdk, built with our CMake; validator 47/47 on both;
      `vst3_equivalence` 0 of 96 000 differ (a wrapper ignoring note offsets fails it); installed to
      ~/.vst3. Solaris's parameter text is now the DSP library's.
- [x] **B9** EDM sound: sidechain (DSP compressor + `send add --sidechain`), the limiter, the
      metronome (R-MIX-15, R-EDM-2/3/4). — DR-MIX-15, DR-EDM-2, DR-EDM-4; DSP REQ-fx-sidechain-1,
      REQ-fx-limiter-1 (`c31bc9f`: never above the ceiling BY CONSTRUCTION, the clamp idle — 3 mutants
      caught); `solaris_service` 24 (the pump measured 6–22.5 dB and back; soloed still pumps — a mutant
      found that a key dragged its source INTO a solo, fixed; the metronome on each beat's sample, never
      in a render); `solaris_app_ui` 18; shot mixer-sidechain.
- [x] **B10** The loop region on the ruler (R-EDM-7). — DR-EDM-7; `solaris_app_ui` 19 (the brace fades in
      and moves eased after a shell's loop — a mutant that snaps it fails; Shift-drag is the pointer's
      and one line; a click inside clears it, fading); shots loop-region, loop-dragging.
- [x] **B11** A sampler (R-EDM-8). — DR-EDM-8; DSP REQ-inst-sampler-1 (`1d944b6`: at the root the recording
      itself; an octave up 880 Hz in half the time; a fifth down within 2e-3 — a nearest-frame mutant
      fails it; the 220 Hz recording at ±semitones, measured); `solaris_service` 25 (the file through the
      whole chain, sample for sample — a mutant skipping `setSample` fails it); `solaris_app_ui` 20 (a
      sample dropped on the sampler's window: lit, eased, one line); shot sampler-window.
- [x] **B12** Audition in the browser (R-EDM-9). — DR-EDM-9; `solaris_service` 26 (the live stream IS the file at
      the audition level, sample for sample; it ends itself, said); `solaris_app_ui` 21 (the row's fill
      eases in and out — a mutant that snaps it fails); shot browser-audition; the UI rig now has a
      silent output device that keeps time, and pumps the service every frame as the window does.
- [x] **C1** The grid follows the zoom; the ruler seeks on it (R-UI-10, R-TIME-5). — DR-UI-10 (`780bde9`, a
      sub-agent): seven levels, bar → 1/32 beat, each fading in with its room from the EASED zoom; one
      `snap()` for ruler, clip drag, loop, automation points and browser drops; zoom 4.7–637 px/beat,
      the deepest unsnapped; `solaris_app_ui` 22 (3 mutants caught); the lines' strength raised at
      merge so the divisions read.
- [x] **C2** Bezier automation; the automation's window (R-AUTO-10/11). — DR-AUTO-6/7 (`b5a102a`, a sub-agent):
      `#point shape=bezier speedIn inflIn speedOut inflOut` — Interstellar's keyframes, its `Anim.h` included
      in the engine (allocation-free); smooth = AE's ease, equal to the old smoothstep to 1e-9; a bezier
      gain renders within 0.019 dB of the formula; cosmo's handles (Alt-pull, mirror, Alt-break); the
      `auto:<au>` window with the value at the playhead (`automations[].now`); 4 mutants caught.
      Merged over C1/C3: docs merged section by section, anchors followed by source text.
- [x] **C3** The mixer's numbers bound from the dock; IDs shown and copied (R-MIX-16, R-UI-11). — DR-MIX-16,
      DR-UI-11 (`76fb935`, a sub-agent): one `ParamMenu` for device rows and the dock's fader/pan/send/master;
      `bindings[].live` from the audio thread through pre-sized atomics (no allocation, counted); a
      `showIds` setting, ids eased in everywhere; Copy Address/Value/as Formula through the host's
      clipboard; 5 mutants caught; merged over C1 with its anchors followed by source text.
- [x] **C4a** Agent-sized composition: shell, scripts, ids, bulk notes, arrangement, readback, honest values (R-SVC-8).
      — DR-SVC-8 (`3055cea`, a sub-agent): `solaris-cc shell`, `line N:`, exit 4 on dropped edits;
      `made:` lines + announced nodes; `notes add` notation, pitch names and kit pads, `--chord`,
      `pattern steps|duplicate|clear|delete|transpose`, `clip duplicate --count`, lane reuse; `ls`, `show`,
      `pattern print`, compact JSON; out-of-range values refused; `docs/AGENTS.md`. An 8-bar song: 32
      commands (the audit's 16 bars took 110). 7 mutants caught.
- [x] **C4b** The faces: control channel + attach, equivalence test, web (NTWB) (R-SVC-5…7).
      — DR-SVC-5/7 (`596c04a`, a sub-agent): `solaris --control <socket>` over cosmo's `ControlChannel`
      compiled in place (`[out]`/`[ok]`/`[refused]` per line, `wait` holds the queue, never the GTK
      thread); `solaris-cc attach` prints what `solaris-cc` prints; `solaris_equivalence` runs one
      script headless and through a live window — same events, output, dump, `.slp`, WAV (skipped
      without a display); `solaris-cc ntwb serve|install|uninstall|api` and `apps/solaris/web/` (song bar,
      Home, lanes, mixer, console; tokens generated from Theme.h). Rung 5. 3 mutants caught. Open: the web
      re-derives the fader/meter maths (`MixerDock.cpp:89-90`) — the service should publish it. (The web
      ran inside a real Arstro Remote on 2026-10-26: installed, launched, called, drawn at desktop and
      phone width — DR-SVC-7.)
- [~] **C4c** The web face is the same app (R-SVC-7 amended 2026-10-26: "have to make it like cosmo, port
      full UI of solaris and interstellar to web"). Every widget of `app/` ported to `web/` as one module,
      cosmo's way (logical px, generated tokens and words, eased, the same command lines).
      **Built 2026-10-27 — the frame (DR-SVC-7):** the adapter gives the page what the window's host
      gives the window — `browse`, `video.frame`/`video.thumb`, and the state `live` (every value
      `pump()` moves with no revision: meters, cpu, tempo, launched progress, loudness, tuner, MIDI…,
      ≤ 25/s on change); install copies `web/BORROW`, `lang/*.strings`, writes `files.json`; tokens cover
      all of Theme.h; `shell.js` = App.cpp (scale root, scaled down to fit a phone, screens, keys, toast,
      cursors, layers), `vm/words.js` = the window's words, `project/screen.js` = ProjectScreen::layout
      (browser, lanes floor, dock height/fold, session cross-fade, browser→lanes drag, the window layer)
      with a slot per widget, each a placeholder in the native panel colours until its module lands.
      Checked: `solaris_ntwb` (4 cases: commands, live, browse, video, install), `_ntwb_api_current`,
      `_web_tokens_current`; with the native shots' own models (`solaris_app_shots --model-json`,
      `core/Ntwb/tools/fixture_host.mjs`) every slot box lines up with `lanes-pseudo`, `dock-folded`,
      `session-view`, `home-cards` at 1440×900 and 1024×640; keys, words (vi, pseudo), high contrast,
      the UI-scale tween, the refusal toast; 390×844 scaled to fit.
      Panels not yet ported show a quiet placeholder; the page is installed on the board (both slots).
  - **Widgets landed 2026-10-27** (ten parallel ports at the user's request, "use multi agent for fast
    implement"): [x] Home · [x] song bar + menus · [x] history (song versions) · [x] session view ·
    [~] timeline (ruler, lanes, clips, zoom, select / move / duplicate / length, seek, markers band,
    loop brace, the browser drop target, a double-click on a note clip opens its piano roll (2026-10-27, the user:
    "double click midi roll should show piano roll for that midi") — not yet automation, chords, tempo, takes, video lane, folding,
    box select, clip edit handles, context menus) · [~] mixer dock (strips, faders, pan, meters, M/S/R,
    sends, master, tabs — not yet the matrix page, VCA, freeze, sidechain labels, group headers, menus)
    · [x] loudness · [~] device panel + param menu (parameter rows, choice menu, presets — analog
    faces partial) · [x] browser · [x] float windows · [~] piano roll (notes, keys, scale, vel/chance,
    zoom — not yet steps, toolbar menus, box select, copy) · [ ] automation panel · [ ] video panel ·
    [x] settings · [x] export · [x] relink · [ ] conflicts sheet
  - [x] **The sound in the browser** (2026-10-27, R-SVC-7): Settings › Audio › Driver: This browser
    (`settings set driver=web`) — `cli/WebAudio.h`, `audio.listen` + the stream `audio`, `web/js/model/audio.js`,
    the "Listen in this browser" pill (DR-SVC-7).
- [x] **C5** A whole song made by an agent with `solaris-cc`, measured (R-SVC-9).
      — DR-SVC-9: `demo/canon/` — Pachelbel's Canon as 128 bpm EDM, 86 commands, 7 instruments, 2 buses,
      formula delay, kick-keyed sidechains, bezier filter automation, limiter; `solaris_demo_canon`
      regenerates the script, runs it and measures the render (kick within 1 sample on 64 beats, line A
      within 8.4 cents, peak −0.80 dBFS). 2 mutants caught. Found D-2, D-3.
- [x] **C6** The audit's fixes (R-MIX-17 latency, R-MIX-4 amended, strip order, matrix, recents, lanes, docs).
      — DR-MIX-17, DR-MIX-4, DR-LANE-1 (`ee7eb4c`, a sub-agent; DSP `b611e4a` REQ-device-8
      `Device::latency()`): the engine delays every path to meet the latest at each strip, bus, key and
      port, sized at build; the render trims `outputLatency()`; the player's position subtracts it.
      `feedsForward` = later in processing order for outputs, sends and keys (a new bus on Buses goes
      before Main and feeds it); `strip move --order` renumbers; `matrix.columns` published and drawn;
      recents absolute; `lane move`; Song › Quantize Clip; `render --out` required in the grammar;
      `--stems all`; docs made honest. 8 mutants caught. Merged over C2–C5: two tests updated to the
      amended rules (a new bus feeds Main; recents name their own folder). The canon re-rendered: the
      mix was 96 samples behind its kick stem, now 0.
- [x] **E1** The third brief's requirements (R-TIME-6, R-LANE-3, R-CLIP-6…8, R-BROWSE-4, R-VST-7/8; discussion Round 5).
- [x] **E2** The ruler dragged (R-TIME-6).
      — DR-TIME-6: a press waits for click-or-drag; a drag scrubs (the playhead the pointer's, a seek at each
      grid line, playing or not) or, from the brace's lower half, moves or resizes the loop with one
      `transport loop` on release. 3 mutants caught; shots `ruler-scrubbing`, `loop-brace-moving`.
- [x] **E3** Instrument tracks (R-LANE-3; R-LANE-1 amended).
      — DR-LANE-3: `#alane … track=<ch>` + header `tracks = on`; validated; a lane made for an instrument is its
      track, showing its name (D-2's lane half); `clip add --lane <track>` implies the strip; `clip move` onto a
      track re-routes in one edit and says so; audio refused there; `lane add --strip`, `<lane>.strip`; relink
      and delete carry tracks; older songs adopted on opening. The view: stripe in the strip's colour, the
      instrument named under it (fading), the lane header's Track of ▸ / Plain Lane / Copy ID; a browser drop
      onto a track → `--lane new`. 5 mutants caught (3 service, 2 UI).
- [x] **E4** MIDI clips made, looped and moved on the lanes; the song's MIDI list (R-CLIP-6…8, R-BROWSE-4).
      — DR-CLIP-6, DR-BROWSE-4: a double-click (or New MIDI Clip) on a track makes a one-bar clip there; a
      clip's right edge sets its length (one `set .length` on release; lengths now ease); the Song tab lists
      the MIDI first — New MIDI, each pattern's length, notes and players — double-click → its roll, a menu,
      dragged onto a track / a plain lane / below. Model: `patterns[].strips`, `.lastStrip`. 3 mutants caught;
      shots `midi-list`, `clip-end-dragging`.
- [x] **E5** The plugin editor in the Arstro look; Basic Synth's (R-VST-7/8).
      — DR-VST-7 (DSP `e53edb6` REQ-vst-6, the seam): the plugins' editor is Solaris's DevicePanel over a
      one-device model built by the shared `deviceModelOf` (the service uses it too), song controls off,
      the instrument titled with the arstro mark; its lines → beginEdit once / performEdit per step (the
      shared mapping) / endEdit at release; a host change springs in and is lit; an XEmbed X11 view on the
      host's run loop, resizable. Validator passes; L5 in the SDK's editor host (a drag moved Kick Decay
      450 → 29.9 ms). 4 mutants caught.
- [x] **E6** Drum Machine's editor with its pads (R-VST-7/8).
      — DR-VST-7 (DSP `9634166`: REQ-device-9 `notePrefixes`, REQ-vst-7 `playNote` → `arstro.note` → a lock-free
      queue in the processor): ten pads named by the registry in the panel's band; a press plays the pad
      through the processor (heard end to end in process: peak 0.358) and picks it, the panel scrolling its
      group to the top; pick and flash ease. 5 mutants caught (4 umbrella, 1 DSP). L5 in the editor host.
- [x] **G1** The analog face's requirement (R-UI-12; R-WIN-2, R-VST-7 amended).
- [x] **G2** The registry's group labels in the model (DSP REQ-device-10).
      — DSP `c8a15eb` `DeviceType::groupLabels` (every instrument group titled); `devices[].groups` (`prefix`,
      `label`) filled by the shared `deviceModelOf`, documented, API regenerated; L2 test (mutant: an untitled
      group, red in the DSP unit test). The DR text lands with the face (DR-UI-12, G3).
- [x] **G3** The analog face in Solaris's instrument windows and the plugins' editors (R-UI-12).
      — DR-UI-12: `AnalogFace` as an instrument's DevicePanel body — titled modules, 270° knobs (detents, bipolar
      arcs, lit caps), sliding-light switches with shape keys, screens (wave with unison, the filter's DSP prototype,
      ADSR) — generated from the registry; everything eased; one `set` per drag step, Shift fine, double-click
      default, the parameter menu, bound knobs inert; windows 820 wide, the plugin editor at its own size (980).
      Found and fixed D-4 (the synth's Resonance did nothing; DSP `66b5ecb`). 4 mutants caught.
- [ ] **B13+** R-EDM-10…20, one task each, in that order unless the user reorders.

### H — a song made in the window (user request, 2026-10-15; discussion round 6)
- [x] **H1** The brief's requirements: R-ROLL-6/7, R-INST-5, R-SVC-10/11; discussion round 6; this section.
- [x] **H2** Play from the roll: its ▶, `transport play --clip`, the clip's loop published, Space with a roll
      in front, the playhead in the roll (R-ROLL-6).
      — DR-ROLL-6: `transport play --clip <ac>` loops the clip's span in the song, follows its edits, gives the
      song's loop back (stop, a plain play, the clip deleted; a hand-set loop stays); `transport.loopClip`. The
      roll knows the clip it was opened from (else the pattern's first); ▶/■ in its toolbar, dimmed on no track;
      Space stops whatever plays and, stopped, is the front roll's ▶; the playhead fades in where the clip is
      heard and the grid pages after it. L2 hears the kick each loop; UI test; shot `piano-roll-playing`. 3
      mutants caught (a snapping playhead, stop keeping the clip's loop, a loop not following its clip).
- [x] **H3** A note heard when it is made: `note preview`, a preview stream through the track's chain; the
      roll sounds an added note, a pitch a drag enters, a pressed key (R-ROLL-7).
      — DR-ROLL-7: `note preview <ch> <pitch>` compiles the strip, its rack and one note into an engine of their own
      (the same compiler) — heard equal to the strip's render in the song to 1e-6; `NotePreview`, a stream kept
      open across a run of previews, the old voice faded under the new, voices handed over and back through
      atomics. The roll sounds a note added, pressed, dragged into a row, a key pressed or swept (lit), a Steps
      cell; never in undo. 3 mutants caught (a cut instead of a fade, the fader left out, a snapping key light).
- [x] **H4** The piano: the DSP library's physical piano as a library instrument and a registry entry
      (DSP first; R-INST-5).
      — DR-INST-5 (DSP `9d6ef27`, REQ-inst-piano-1): `PianoEngine` into `src/physical`, `Piano` and registry
      `piano` (voicing bank, pedals, drive, volume; titled groups), 16 voices stolen longest-released first,
      `silence()` making a seek's replay bit-identical — which found two engine defects: never-struck voices
      were undamped phantom strings ringing through the bridge (now seated: one voice 4× cheaper), and a stale
      `displacementAtStrike` met every stolen voice's strike. Bench 10.7× RT (Release), budget met. The
      umbrella's examples/piano plays the library's engine. Shot `piano-window`. Stealing mutant seen red.
- [x] **H5** The Prelude, attempt 1: its score table (`demo/prelude/score.py`, 549 notes, 140 beats), the driver
      that makes it through the window's gestures (`makePrelude.cpp`, `solaris_demo_prelude`), the UX audit
      (`docs/ux-audit.md`): two bars cost 50 gestures; U-1…U-6 found — five became the tasks below.
- [x] **H6** The song's tempo set in the song bar (U-1; R-UI-13).
      — DR-UI-13: the bpm readout is a control — dragged, the pointer's, one `set project.bpm` per step (Shift: a
      tenth); double-clicked, typed; set elsewhere, eased. UI test; a snapping tempo seen red.
- [x] **H7** A selection in the roll and what is done to it: `notes move`, `notes delete`, duplicate, copy and paste
      (U-2; R-ROLL-8).
      — DR-ROLL-8: `notes move` / `notes delete` (one edit, refused whole); the roll selects by click, Shift+click,
      a Ctrl box, Ctrl+A; the selection dragged, the arrows, Delete, Ctrl+D, Ctrl+C/V (a shared clipboard) — each
      one line; lit, eased; the keys go to the roll last pressed. L2 + UI tests; 2 mutants caught.
- [x] **H8** The pattern grows to hold its notes; a whole-pattern clip grows with it (U-3; R-ROLL-9).
      — DR-ROLL-9: every note-writing edit grows the pattern to the bar holding its last note's end, a clip that
      played it whole with it, in the same edit; said in the output; R-SVC-8's warning amended. L2; mutant caught.
- [x] **H9** The length a click makes, shown and chosen; a window resized by its corner (U-4, U-5; R-ROLL-10,
      R-WIN-5).
      — DR-ROLL-10: "Length 1/16* ▾" and its menu (the last length, or a note value). DR-WIN-5: a corner grip on
      every window, the pointer's, floored and kept in the layer, the content laid out anew. UI test; 2 mutants.
- [x] **H10a** D-5 (found starting H10, the UX audit's U-7): Shift+wheel and a sideways swipe never reached the app
      from the window — `App::wheel` carries Shift, the GTK host passes it and turns a sideways scroll into it. Guard
      `test_the_wheel_scrolls_sideways_with_shift` (mutant seen red); the host's half owed a live check (DEFECTS).
- [x] **H10b** D-6 (found in H10, the UX audit's U-8): a note dragged under the 5 px threshold was a click — the
      resize lost, a note added instead. `PianoRoll::track` runs at the release too; the Click after it is
      swallowed; a click still moves nothing. Guard `test_a_short_drag_lands_where_it_was_let_go` (mutant seen red).
- [x] **H10c** D-7 (found in H10, U-9): a note under 5 px wide was all resize edge — it could not be moved. The edge
      is the right 5 px or the right third of the note. Guard in `test_a_short_drag_lands_where_it_was_let_go`.
- [x] **H10d** U-10 (found in H10): a Ctrl+drag starting on a note grabbed the note (and the selection with it). Ctrl
      is selecting: a box wherever it starts, never a move (R-ROLL-8 amended). Guard in the selection test (mutant
      seen red).
- [x] **H10** The Prelude, made in the window with the fixes: every note, the tempo, measured against the score
      (R-SVC-10), rendered and delivered; the audit's attempt 2 — what the fixes saved.
      — DR-SVC-10/11: 549 of 549 notes, 35 of 35 bars the same samples as the score's own render, 376 gestures
      (0.68 a note, from 1.6); four more findings fixed on the way (H10a–d). ctest `prelude_made_in_the_window`
      (label `long`). Delivered to ~/Music/Solaris/ (prelude-in-c.slp/.wav/.mp3).

### I — an EDM track, as a test (user request, 2026-10-15; discussion round 7)
- [x] **I1** The brief's requirements: R-INST-1/2 amended (stereo unison; crash and ride), R-SVC-12; round 7.
- [x] **I2** Stereo unison in the Basic Synth: a width per oscillator, spread starting phases (DSP first; R-INST-1).
      — DSP `94d259f` (REQ-synth2-6): width 20 → L/R correlation 0.44; attack 0.9× sustained (aligned: 7.8×, seen red).
      Solaris: pointer, API regenerated, the face's test scrolls its Volume knob into view (the face grew).
- [x] **I3** Crash and ride in the Drum Machine (DSP first; R-INST-2).
      — DSP `79648e7` (REQ-drum-6): crash 49 (1750 ms, 71 % above 3 kHz), ride 51 (1200 ms, a bell over its wash; the
      first bell missed its band — retuned). Solaris: pointer, API, two tests that pinned ten pads.
- [x] **I4a** D-8 (found making the track): a synth's volume / a sampler's level, automated or set while a note
      sounded, moved nothing until the next note — the riser could not swell. DSP `0707803`: applied per block,
      ramped. Guard `Volume_and_level_move_a_sounding_note` (a stepped volume seen red).
- [x] **I4** The track: `demo/edm` — its script written by a generator, rendered, measured as a production
      (`measure.py`), a ctest; anything it finds missing becomes I5…; delivered (R-SVC-12).
      — DR-SVC-12: *Perihelion*, 126 bpm, A minor, 2:17. −10.3 LUFS, −1.03 dBTP, drops 4.8 LU over the breakdown,
      builds +3.1 LU landing under their drops, mono lows / wide highs, a 10 dB pump, the kick within 0.19 ms, 98 % in
      key. Seven mixes to get there (the measure's first key test was fooled by drum noise — rewritten to peaks).
      ctest `edm_track_measured` (label `long`). Delivered to ~/Music/Solaris/perihelion.*.

### J — the time bar remembered, hotkeys as settings (user request, 2026-10-16)
- [x] **J1** The requirements: R-TIME-7 (stop back to the cue), R-TIME-8 (stop here), R-SET-4 (hotkeys).
- [x] **J2** The cue: `transport stop --return`, `transport.cue`, Space returns and Ctrl+Space stays, the Stop button
      returns, the cue marked on the ruler while playing (R-TIME-7/8).
      — DR-TIME-7: the cue set by a seek or where play begins; Space / Stop / a roll's ■ return, Ctrl+Space stays; an
      outlined mark on the ruler while playing. L2 + UI tests, shot `ruler-cue`; 2 mutants seen red.
- [x] **J3** The keymap: the actions and their defaults (the service's table), `settings set key.<action>`,
      `settings.keys` in the model, the App resolving every key through it, the host passing more keys (R-SET-4).
      — DR-SET-4: 21 actions in four areas (two keyboards); combos spelt one way (`KeyCombo.h`); refusals name the
      action holding a key; the API's Keyboard section generated. The host now names the key (unshifted keysym:
      F-keys, Tab, Home/End, PageUp/Down, punctuation) and sends what it types — D-9 found and closed here.
      L2 + UI tests; 2 mutants seen red.
- [x] **J4** The sheet's Keyboard section: the keys drawn, a click listening for the next, add, remove, Reset (R-SET-4).
      — DR-SET-4 (the sheet): per area, an action a line; listening eased (accent, "Press a key…" cross-faded);
      Backspace removes, Escape cancels; a refusal toasted; chips keyed by combo, growing in and shrinking out;
      Reset as one line. UI test, 2 shots; 2 mutants seen red. The 2026-10-16 request is done (J1–J4).
- [x] **J5** The user's follow-up: Ctrl+Space's place is temporary — a plain play no longer moves the cue, so
      Space's stop after a Ctrl+Space goes back to where the time bar was put (R-TIME-7/8 AMENDED; DR-TIME-7).
      L2 + UI tests extended; mutant (every play moves the cue) seen red in both.

### K — settings in pages, combo boxes, the history tree (user request, 2026-10-16)
*"setting need to have section, don't put all in 1 page / for option need to have combo box / need to have tree
history like cosmo".* Requirements: R-SET-5, R-SET-6 (R-SET-1, R-SET-3 amended); R-HIST-1…4 (R-EDM-1 amended).
- [x] **K1** The requirements, conflict-checked; R-HIST-4 (keep the tree in the song?) asked of the user.
- [x] **K2** The sheet in pages: a rail of sections, one page cross-faded in, the rail's highlight sliding; choices
      as Artboard's `ComboBox` in cosmo's tokens, on/off as a toggle (R-SET-5, R-SET-6).
      — DR-SET-5: `SettingCombo` / `SettingToggle` (Artboard's controls, fields drawn here — a value from the model
      cross-fades / slides); pages clipped, input-transparent, their own scroll. 2 UI tests (one new), 4 shots;
      3 mutants seen red. Found on the way: `clipToBounds` clips a segment's children, not its own paint.
- [x] **K3** The history tree in the service: nodes, branching, `history`, `history jump <n>`, `history[]` +
      `historyCurrent` in the model (R-HIST-1, R-HIST-2).
      — DR-HIST-1: `mHist` (ids never reused), undo → parent, redo → newest branch, a jump no node, 200 nodes pruned
      oldest-off-path first. L2 `test_history_is_a_tree`; 3 mutants seen red.
- [x] **K4** Edit ▸ Show History Tree…: cosmo's `HistoryView` over the model's tree, a click one `history jump`
      (R-HIST-3).
      — DR-HIST-2: cosmo's view reused; two OPT-IN additions to it (`easeCurrent`: the highlight travels; `hint`:
      a host's own keys) — cosmo's own tests green. Edit's menu hints follow the keymap. UI test, 2 shots; mutant
      seen red. The 2026-10-16 request is done (K1–K4).
- [x] **K5** R-HIST-4 answered (2026-10-16): the tree lives only while the song is open — never saved. Already how
      it is built; guarded by `test_history_is_a_tree` (a song saved and opened again is one root, "Opened").

### L — copying clips (user request, 2026-10-16)
*"when hold shift drag and drop, dupplicate the sample/midi clip, same with ctrl C and V".* R-CLIP-9, R-CLIP-10.
- [x] **L1** `clip duplicate --lane`; Shift-drag duplicates (the original stays, a "+" on the copy, eased); Ctrl+C /
      Ctrl+V as keymap actions `lanes.copy` / `lanes.paste`, pasting at the time bar, end to end; Edit menu items.
      — DR-CLIP-9. L2 + UI tests, shot; 4 mutants seen red. A roll with the keys keeps its own Ctrl+C / Ctrl+V.
- [x] **L2** The resize cursor (R-UI-14, user request 2026-10-16): `App::cursor()` from each widget's grip zones and
      the drag in hand; the GTK host sets the window's cursor when it changes.
      — DR-UI-14. UI test; 3 mutants seen red. The GTK half is compiled, not driven live (as D-5): owed.

### M — the wordmark, looping automation, a professional-DAW analysis (user request, 2026-10-16)
- [x] **M1** No Home button: the `solaris.` wordmark is Home, as cosmo's and Interstellar's (R-UI-3 amended).
- [x] **M2a** A looping automation in the service and the engine: `<au>.loop/.at/.length`, `#aauto` keys, the curve's
      cycle compiled; `auto create --pump` (R-AUTO-12, R-AUTO-13). Measured: a render's level at known beats, `eval`.
      — DR-AUTO-8. L2 test measured (render = eval within 0.15 dB, the dip > 15 dB); 2 mutants seen red.
- [x] **M2b** Seen and made in the window: the row's span (cycles, seams, ends dragged), the window's Loop combo,
      ParamMenu › Create Pump (R-AUTO-12, R-AUTO-13).
      — DR-AUTO-8 (in the window). UI test, shot; 2 mutants seen red.
      **M2a and M2b are WITHDRAWN (2026-10-19)** — the user wanted automation clips copied like MIDI clips, not a loop
      setting and a pump preset: replaced by O (R-AUTO-14, Round 23).
- [x] **M3** A full analysis — what a professional DAW needs that Solaris lacks — in `docs/pro-daw-analysis.md`.
      — P0 blockers (autosave, a MIDI keyboard, recording, low-latency audio, other makers' plugins, warp and tempo,
      MIDI files, mastering meters + a true-peak limiter, export formats), P1, P2, and a five-phase order.

### N — a professional DAW: "implement all" of the analysis (user request, 2026-10-16; discussion round 8; R-PRO)
One task a commit, in this order. A DSP half is its own commit in the submodule first.
**Phase 1 — finish a track safely and deliver it**
- [x] **N1** Autosave and recovery (R-SAFE-1/2).
      — DR-SAFE-1. L2 + UI tests; 2 mutants seen red.
- [x] **N2** MIDI files: import, export, a `.mid` dropped (R-MIDI-1).
      — DR-MIDI-1. L2 + UI tests; 2 mutants seen red (the velocity-0 one survived a first test: the test grew a note).
      Found on the way: the live-playback test read the HEARD position the instant 96000 frames were taken — a latency
      short at times (as J5's); it waits a tenth of a second more.
- [x] **N3** DSP: loudness (BS.1770 gated), true peak, correlation, spectrum meters (R-METER-1's DSP half).
      — DSP `926a2b4` (REQ-meter-1…4, `src/meter/`): integrated loudness equal to BS.1770-4 computed independently
      (−8.053 vs −8.053 LUFS), true peak within 0.06 dB; 3 mutants seen red.
- [x] **N4** The master's loudness meters in the model and the window; strip meters RMS / held peak / clip latch
      (R-METER-1, R-METER-2).
      — DR-METER-1/2. The engine taps its master into the player's buffers; the player runs the DSP meters and the
      ballistics per block (in samples) and publishes atomics; the service keeps the clip latch, `meters clear` (a
      Live message, so it lands after the edit before it), `render --measure` (one line). Window: RMS core, held line,
      clip light on every meter; the master's LUFS chip opens the Loudness window. L2 (a −6 dBFS sine reads −6.02
      LUFS / dBTP, correlation 1, its band; holds fall; no allocation on a clear) + UI + 2 shots. 9 mutants red; the
      pending-clear guard's race not reproduced by its mutant (kept — the message ordering is the main fix, found by
      a mutant run that tripped on it).
- [x] **N5** DSP: the Limiter's true-peak mode (R-EDM-4a).
      — DSP `aa56ae2` (REQ-fx-limiter-2, README (L6)): the meters' interpolator made its own type and taken at 8×
      on the samples; each frame's gain meets ±8 neighbours' needs; latency L + 16. DR-EDM-4a: an L2 render reads
      −1.0000 dBTP (sample-peak mode −0.52). 2 mutants red. Found: a 4×-only detector held the meter's grid but
      read 0.19 dB over on the quarter grid — the requirement's "4×" amended to 8×, with why.
- [x] **N6** Delivery formats: FLAC / MP3 / OGG / Opus, rate, bits, dither, normalise to LUFS; File › Export…
      (R-EXPORT-1).
      — DSP `c23768c` + `d97a6cd` (REQ-out-dither-1: TPDF from two Noise uniforms; an exact zero kept silent). DR-EXPORT-1:
      the host's FFmpeg encoders behind `writeAudio`; `--rate` renders the song AT the rate (no resampler); normalise
      held under a true-peak ceiling; integer depths dithered, seeded per file. File › Export… is `ExportSheet`. L2 + L3
      (ffprobe, ebur128) + UI + a shot; 5 Solaris mutants and 2 DSP mutants red. Found: a default render's silence
      turned to dither hiss — fixed in the library ((D0)), not by the caller.
- [x] **N7** `strip duck --under`: a side-chain in one gesture (R-MIX-18).
      — DR-MIX-18: `device add` + `set` + `send add --pre --sidechain` in one edit; R = 30/(30 − amount) at −30 dB,
      1 ms, half a beat. L2 (the duck measured on the stem: 7.3 dB after a kick, back within 2) + UI (Duck Under ▸);
      3 mutants red. Found: measuring the duck on the master hides it (the kick is in the mix) — the stem.
**Phase 2 — play it in**
- [x] **N8** The PipeWire driver, xruns counted (R-DEV-9).
      — DR-DEV-9: `AudioOutPipewire` (pw_stream, `node.latency` from the buffer) over an SPSC `AudioRing` (xruns counted
      once primed); `openOutput` for every stream, PulseAudio the fallback, said once; `transport.driver` / `.xruns`;
      Settings › Audio › Driver. Ring tests + L2 + UI; live failure path checked with no device reached; 2 mutants red.
      Owed: playback on a PipeWire server (this machine's server is PulseAudio).
- [x] **N9** A MIDI keyboard: devices, arm, play live, record into a clip, count-in, input quantize (R-MIDI-2).
      — part 1 (DR-MIDI-2): ALSA input (live-tested through Midi Through), the service's lock-free queue drained by the
      audio thread that runs, the sustain pedal, `strip arm` (the session's), the input monitor while stopped, the arm
      ring on a track's header, Settings › MIDI input. Part 2: `transport record` (a count-in pre-roll, notes where
      heard, the take landed at the stop as one undo — new clip or overdub), input quantize, the Record button.
- [x] **N10** DSP: pitch bend and mod wheel in the instruments; glide / legato in the Basic Synth (R-MIDI-3's DSP
      half, R-INST-6).
      — DSP `9d99565` (REQ-inst-expr-1, REQ-synth2-7, -8: an absolute control grid, glide linear in semitones, legato,
      the wheels; 7 unit tests, `glide_and_bend`; 2 mutants red). DR-INST-6: Solaris has them with no code — the
      face grew to eight modules. Found: two face tests assumed every module was wide (the small Voice and Vibrato
      share a row when narrow) and one read a parameter by its face index (now by name).
- [x] **N11** Expression lanes: pitch bend and CC on a note clip, in the roll, recorded (R-MIDI-3).
      — part 1 (DR-MIDI-3): `#expr` lanes on a pattern, `expr add/delete/clear`, compiled to control events (ramps on the
      64-sample grid, at rest after a clip, restored on seek), the keyboard's wheels live and recorded, MIDI files both
      ways. Part 2: the roll's lower lane on Vel | Bend | Mod — a click adds a point, a drag sets it, a double-click
      removes it, each one `expr` line; eased; a shot.
- [x] **N12** Note tools: humanise, probability, grooves, scale lock, chord stamps, legato, arpeggiate (R-ROLL-11).
      Part 1 (2026-10-16): the grammar — `pattern scale` (placed notes to the nearest, a tie down; moved on the way they
      went), `Note::chance` rolled per clip and pass by a hash (the render and the song's MIDI file agree), `notes set`,
      `pattern humanise` / `legato` / `arpeggiate`, `pattern quantize --groove --strength --notes` (nine templates);
      chord stamps were already `note add --chord`. Part 2: the roll's toolbar in two rows — Scale ▾ (Change key…; the
      rows off it dim, eased), Chord ▾ (a click stamps it), Tools ▾ (on the selection), the grooves in Quantize…; a
      Chance lane; velocity and chance changed elsewhere ease; the vocabularies published (`chords`, `scales`,
      `grooves`); the roll's window 720 × 520; menu carets drawn (the font has no ▾).
- [x] **N13** Markers and sections (R-ARR-1).
      Part 1 (2026-10-16): Interstellar's marker in beats — `#amarker` (`length` a section), `marker add|rename|move|delete`,
      `markers[]` with each section's `end`, `transport seek|loop <mk>`. Part 2: the ruler's top band (`kRulerH` 35.75) —
      flags, sections, click seeks, double-click loops, drag moves, right-click renames/deletes/adds; eased, keyed.
- [x] **N14** Time insert / delete across the song (R-ARR-2).
      2026-10-16: `time insert|delete` — clips, automation points (a looping span), markers, the loop; what crosses an edge
      decided first (insert: stays, named; delete: a repeating clip shortened, any other refused); the ruler's menu.
- [x] **N15** Lane groups (R-ARR-3).
      Part 1 (2026-10-16): `#alanegroup` + a lane's `group=`, side by side (`gatherLaneGroups`, also on open), `lane
      group|ungroup`, `lane move <lg>`, a lane joining/leaving by where it lands, `set lg.folded`, `clips move --by`.
      D-10, D-11 (test defects) closed. Part 2: `set <ln>.group`; the timeline — an open group's bar and chevron, a
      folded group ONE row (each lane's clips in its band, eased), its clips dragged together, the menus.
**Phase 3 — work with audio**
- [x] **N16** Record audio: arm, monitor, record, punch, loop takes (R-REC-1).
      Part 1 (2026-10-16): the core — `IAudioIn`, a strip's `input`/`monitor`, `port add`, arming an audio line, monitoring
      (auto/on/off), the player reading input each cycle (heard through the strip; a take through a ring a recorder
      thread drains), the take landed sample-aligned (out + in latency), `transport punch`; a loopback fake proves it to
      the sample. Part 2 (same day): the host's capture — `AudioInPulse` (a read thread), `AudioInPipewire` (the realtime
      callback), `AudioRing::push` (never waits; overflow counted), the driver setting with PulseAudio the fallback.
      Part 3 (same day): the window — M | S | R on audio and instrument strips (R lit red, eased; no input: the input
      ports offered), Input… and Monitor… in an audio line's menu, the ruler's Punch the loop's span (a red line, eased).
      Loop takes: N17. Live check owed: a recording through this machine's real input.
- [x] **N17** Takes and comping (R-REC-2).
      Part 1 (2026-10-16): a looped recording → a take per pass (each heard as heard: the turn's tail the pass before's),
      `#take`/`#comp`, `clip comp`, the compile playing the comp with 5 ms crossfades; D-12 (a take's path) closed.
      Part 2 (same day): `clips[].plays` (the comp resolved, in the model); the window — "N takes", Show takes (a row per
      take under the lane, lit where it plays, cross-faded), a drag across a take is one `clip comp`, a double-click the
      whole clip.
- [x] **N18** Audio editing on the lanes: split, fades and gain drawn, crossfades, reverse, consolidate, slice
      (R-EDIT-1).
      Part 1 (2026-10-16): DSP `485785f` — the Sampler's `slices` mode (REQ-inst-sampler-2) and `detectOnsets`
      (REQ-onset-1); Solaris — `set <ac>.reverse`, overlapping clips on a lane crossfaded (`clips[].fadeInHeard/
      fadeOutHeard`), `clip split`, `clip consolidate` (a raw render to `Bounces/`), `clip slice --every|--transients`
      and `--every --kit` (a Sampler that plays the same, to the sample). Part 2 (same day): the window — a clip's fade
      handles and gain line (one `set` when let go), its crossfade drawn as heard, Split at the time bar · Reverse ·
      Consolidate N clips · Slice ▸ in its menu, Ctrl+E (`lanes.split`).
- [x] **N19** DSP: a time-stretcher and pitch shifter (phase vocoder, transients) (R-WARP-1's DSP half).
      2026-10-16, DSP `267a112`: `src/spectral/` — `FFT` (REQ-fft-1), `timeStretch` (REQ-stretch-1…3: identity phase
      locking; a time map rigid around each onset, so an attack lands at ratio·onset whole — nothing of it ahead, where a
      plain vocoder smears it 20 ms early) and `resample` (REQ-resample-1, Kaiser sinc). 440 Hz kept to the millihertz at
      ×1.5 and ×0.6; a fifth up 659.255 Hz; deterministic.
- [x] **N20** Warp and pitch on audio clips, BPM detected (R-WARP-1).
      Part 1 (2026-10-16): DSP `c526f8d` — `estimateTempo` (REQ-tempo-1); Solaris — `warp`/`bpm`/`pitch` on an audio
      clip (`set`, `clip add --warp` heard on import), its own beats when warped, its span stretched once per key by the
      DSP library (`stretchKey`), model fields. Part 2 (same day): the window — Warp / Unwarp, Tempo… typed, Pitch ▸ in a
      clip's menu; its tag "60 bpm · +7 st" cross-faded.
- [x] **N21** A tempo map (R-TEMPO-1).
      Part 1 (2026-10-16): DSP `6f2df21` — a stretch following a time map (REQ-stretch-4), for warped clips under a
      changing tempo; D-14 (the tempo estimate's (B4) left disabled by a cut-off mutant run) closed.
      Part 2 (same day): `#atempo` and `tempo add|move|delete`; `engine/Tempo.h` (closed-form constant and gliding
      segments) in the clock; the compile, transport, loop, count-in, metronome, recording, formulas, warped clips and
      the MIDI file through it; a song of one tempo renders the bytes it did. `project.bpm` as a formula target refused
      (the map is its automation — R-TEMPO-1 amended).
      Part 3 (same day): the window — flags on the ruler's band (dragged, retyped, glided, deleted), Tempo change here…,
      the song bar at the time bar's tempo setting the change in effect there.
**Phase 4 — open the ecosystem**
- [x] **N22** Device presets and the browser's Presets tab (R-PRESET-1).
      Part 1 (2026-10-16): `.slpreset` files in the user's folder and the factory's (five shipped); `preset
      save|load|list|delete`, `--preset` on `device add` and `clip add --instrument`; `presets[]` in the model.
      Part 2 (2026-10-17): the browser's Presets tab (tabs as wide as their names, the highlight easing its width), an
      instrument's preset dropped in one line, a device window's Presets (load, Save as…).
- [x] **N23** Song templates (R-PRESET-2).
      Part 1 (2026-10-17): the user's and the factory's templates folders (two shipped, made by `solaris-cc`); `template
      save|list|delete`; `project new --template` (its own id and name, the template's tempo unless told);
      `templates[]` in the model.
      Part 2 (same day): Home's From template…, File › New from Template… and Save as Template….
- [x] **N24** A sample library: tags, favourites, search (R-PRESET-3).
      Part 1 (2026-10-17): the machine's library file; `sample tag|untag|favourite`; `browse --search` (names through
      the folders, tags, the library's own) and `--favourites`; `library[]`, `browser.search` in the model.
      Part 2 (same day): the Samples tab — Search samples…, Favourites, a star and tags on every sound, Tag… / Remove tag.
- [x] **N25** VST3 hosting: scan, an out-of-process host, process, latency, parameters (R-VST-6).
      Design round 2026-10-17 (discussion.md Round 9). Part 1 (same day): `solaris-plughost --scan`, the host's scan (a
      bundle per process — a crashing module loses only itself), `plugins scan|list`, the machine's list, `plugins[]`.
      Part 2 (same day): `solaris-plughost --serve` (one instance; blocks through shared memory and two eventfds, state
      over its socket); the host's `loadPlugin` (a budget; dead, frozen or refusing → offline for good, the helper
      killed); the core's `IPluginInstance` seam and `PluginDevice`; the engine's made devices (never warmed); `vst3`
      devices in the `.slp` (class, name, kind, bundle, `p<id>`, state); `strip add|clip add|device add --plugin`,
      `device reload`, `plugin.offline`, `devices[].plugin/offline/why`; a render's own instances. Basic Synth as a
      plugin renders what the native synth renders, to the bit.
- [x] **N26** VST3 hosting: a plugin's own editor window; its offline state and Reload in the device panel (crash and
      overrun → offline is N25's) (R-VST-6).
      Part 1 (2026-10-17): the helper's two threads (blocks never wait on an editor); `editor-open|close` — the plugin's
      view in a window of its own, the plug frame and run loop served by the helper; its edits back as lines; `device
      editor <dv> [--close]`, `devices[].editor`, `plugin.editor`; an editor's values land as `set <dv>.p<id>` (one undo
      step, never echoed back). Live: Basic Synth's own editor through the helper, a knob dragged came back as edits.
      Part 2 (same day): the device window — a plugin's list (no face; values as percentages), Editor in the Presets
      place (lit while open), offline a band sliding open with why and Reload.
- [x] **N27** MIDI learn (R-CTRL-1).
      Part 1 (2026-10-17): `map add|remove|list|learn` (the machine's settings, never the song's); controllers moving
      their numbers (a gain by the fader law — moved to `FaderLaw.h`, one copy — a parameter by its taper), landing as
      `set` lines; MIDI Machine Control (play, stop, record, a bar on / back) parsed by the ALSA host; inert mappings
      said by `audit`; `settings.mappings[]`, `mapLearning`.
      Part 2 (same day): Learn MIDI CC / Forget CC <n> in every number's menu; the song bar's pill while a learn waits
      (a click cancels); Settings › MIDI — the mappings, × forgets one; each eased.
- [x] **N28** Control surfaces: Mackie Control / HUI (R-CTRL-2).
      Design round 2026-10-17 (discussion.md Round 10). Part 1 (same day): `core/Surface` — Mackie Control and HUI as
      pure codecs of one surface model; the MIDI output seam and ALSA's; `settings surface|surfacePort`, the keyboard
      deaf to that port; `ServiceSurface` — its moves as lines, what it shows as a diff, a touched fader left to the
      hand, banks; `surface.changed`; `surface` in the model. Not yet checked against a real surface.
      Part 2 (same day): Settings › MIDI — Control surface and Surface port combos, the note saying connected or why.
- [x] **N29** A CPU meter (R-PERF-1).
      2026-10-17: the player times each block (all but the device's wait) over its duration — smoothed, its worst
      held; the engine adds up each strip's time when asked (never in a render); `transport.cpu|cpuPeak`,
      `strips[].cpu`; the song bar's readout, catching up.
- [x] **N30** A multi-core engine, byte-identical (R-PERF-2).
      2026-10-17: the strips nothing feeds do their own work on a pool first, then everything else in processing
      order (each sum in one thread's order); `WorkerPool`; `settings threads`; live and render both. A TSan build
      found D-16 (closed).
- [x] **N31** Freeze and bounce (R-PERF-3).
      2026-10-17, part 1: `strip freeze|unfreeze|bounce` — a strip's own sound rendered by an engine of its own (to
      the song's end and its tail), frozen beside the song and played instead (its rack not built), or bounced onto a
      new strip; `strips[].frozen`; `frozen=` on `#atrack`; the audit. Part 2: the mixer strip's menu (Freeze /
      Unfreeze / Bounce to a new strip, offered by `fromStrips`) and a frozen rack receding under FROZEN, eased.
- [x] **N32** Several audio devices, drift-corrected (R-DEV-1/2/4).
      2026-10-17: the design round (discussion Round 11). Part 1, the DSP library (f3d6683): `AdaptiveResampler`
      (REQ-resample-2) and `FillController` (REQ-resample-3), REQ-resample-1's kernel shared as `SincKernel`. Next:
      part 2, the followers in the core (rings, threads, alignment, `transport.devices[]`); part 3, an input on another
      device; part 4, Settings › Audio.
      Part 2: `Follower` (core) — a ring per follower device, time-stamped pushes, a continuous fill steering the DSP
      pieces, primed to its target; the Player feeds them and delays the clock to the slowest path; the service maps
      ports to devices, aligns the paths, remembers each device's drift, says a device that will not open;
      `transport.devices[]`. Measured in real time: an impulse heard on two devices 0.02–0.12 ms apart. D-17 filed (the
      test fakes race under TSan; the product is clean).
      Part 3: `DriftIn` — an input on any device but the default or Settings' input, held to the clock (the input
      seam's `held` + `CaptureStamp`, marked by both host captures); its latency its device's and its target's; role
      `input` in `transport.devices[]`. Part 4: Settings › Audio's PORTS — each song port on its device (a field whose
      menu is one `settings set port.` line), its line saying where it plays, and while playing how its device is.
**Phase 5 — grow the sound and the craft**
- [x] **N33** DSP instruments: wavetable, FM, multi-sample (SFZ), granular, 808 (R-INST-7…11) — a commit each.
      2026-10-17: the wavetable (DSP ad3f2a3: `Wavetable`, `Oscillator::Table`, BasicSynth's table oscillators, the
      registry's "wavetable") — here with no code of its own. The FM synth (DSP 3cb818d: `FMSynth`, eight algorithms,
      the registry's "fm"); every instrument now held by one test (dropped, sounding). The multi-sample (DSP 2cf1457:
      `parseSfz`, `MultiSampler`, a device's definition and named sounds) — its .sfz read here, its sounds decoded beside
      it. The granular sampler (DSP eb1d014: `GranularSampler`, the registry's "granular"). The 808 (DSP 190ce5f:
      `Bass808` — a composition of Phasor, DecayEnvelope, Noise and Biquad's design).
- [x] **N34** DSP effects: multiband, gate, transient, de-esser, saturator, phaser, flanger, imager, convolution,
      pitch shifter, vocoder, tuner (R-FX-6…17) — a commit each.
      2026-10-17: the multiband (DSP 122d264); every effect held by one L2 test. The gate / expander (DSP f0cb867).
      The transient shaper (DSP bb091f1). The de-esser (DSP ed63bbd).
      The saturator and the bitcrusher (DSP cfe7808). The phaser (DSP 3569086); D-18 filed (the library's delay
      line extrapolates — the flanger needs it right); D-18 closed (DSP 2148541). The flanger (DSP 0b08063).
      The imager (DSP 04ddda6). The convolution reverb (DSP ac7aa74; `device add --sample`). The pitch shifter
      (DSP 8ceaa31). The vocoder (DSP 051007a; the audit hears a switchless key). The tuner, part 1 (Round 12;
      DSP 6c07198: YIN and a device's readings). Part 2: the readings carried up — engine, Player ring, model, `get`
      (DR-FX-17). Part 3: its window — the note, an eased needle, shots. N34 DONE (twelve effects; D-18, D-19, D-20 on
      the way).
- [x] **N35** Group / VCA faders (R-MIX-19). Round 13 (e580437).
      Part 1: a strip of kind vca; membership; the compile (its dB added, its mute and solo its members', a bound
      member's offset); the grammar and the refusals; a member's live fader now carries its VCA's dB (DR-MIX-19).
      Part 2: a VCA's fader, mute and solo live with no rebuild (a formula member: one); a VCA-muted member keys
      nothing; strips[].vca / vcaGain / members; transport.swaps. Part 3: the dock — a VCA's card, a member's eased
      tag, "+ Line" › VCA, a strip's VCA ▸, shot mixer-vca. N35 DONE.
- [x] **N36** Phase invert, width, mono check, solo-safe (R-MIX-20). Round 14 (139db7d).
      Part 1: a strip's phase and width in the engine (after its rack, before its fader; untouched at defaults);
      solo-safe buses; the mono check at the Player (DR-MIX-20). Part 2: width and phase live with no rebuild (ramped;
      a flip crosses through silence), the model's fields. Part 3: the dock — a strip's Invert Phase, Width ▸ and a
      bus's Solo-safe; the card's Ø and width tag, the safe ring, the master's Mono pill, all eased; shot mixer-tools.
      N36 DONE. (On the way: DR-MIX-4's and the dock's anchors had drifted unseen — re-pointed by symbol.)
- [x] **N37** Versions of a song (R-VER-1…4). Round 15 (the design): deltas nested in `#aversion`, worked out after
      every edit on an open version; one freeze lever; Interstellar's verbs. Part 1: the model — `#aversion` read and
      written after the song, a resolution (drops, sets, unsets, bodies, orders, its own nodes), the deltas worked out
      from the song an edit left, dangling kept until rebase, freeze/thaw/rebase/revert, ids never reused (DR-VER-1).
      Part 2: the service — Interstellar's verbs (`version new|list|open|diff|freeze|thaw|rebase|delete`, `revert`,
      `render --version`), one hook in `dispatch` recording an edit on an open version, a frozen one refusing edits,
      opening a history step but not unsaved, `versions[]`/`version`. D-22 filed (bare anchors on the wrong file).
      Part 3: the song bar — the version chip after the menus (the name follows it), its menu the tree, New Version…
      (ONE line, opened), Freeze/Thaw, Rebase, Rename…, Delete; label, ring and width eased; shots song-versions(-mid).
      N37 DONE. (On the way: DR-UI-1/9/13's App and SongBar anchors re-pointed by symbol.)
- [x] **N38** Collect and save; relink (R-COLLECT-1). Round 16 (the design): what a song uses — in every version, an
      `.sfz`'s sounds too; collect into `Samples/` as ONE edit; relink a file or a folder across the song. Part 1: the
      service — `project files|collect|relink`, `clip relink`, `missing[]`; D-23 found and fixed (a dry run was an edit).
      Part 2: File › Collect and Save (one line), File › Relink… (asks first, then the window: Locate…, Search a
      Folder…, rows keyed and eased), a toast on open; shots relink-window, relink-found-mid. N38 DONE.
- [x] **N39** A clip launcher (R-LAUNCH-1). Round 17 (the design): scenes × strips, slots as their own nodes; launching
      live (quantized, the same graph, messages); recording lands the spans and cuts the arrangement under them. Part 1:
      the grid — `#ascene`/`#aslot`, `launchQuantize`, `scene add|delete|move`, `slot add|delete`, the fields. Part 2:
      launching, heard — slots in the graph, `launch`/`launch stop`/`launch back` quantized ahead of the render, live
      messages, a swap carrying the session, `transport.launched[]`. Part 3: recorded — `transport record` takes the
      session (with nothing armed, only it); spans land as clips, the arrangement under them cut, a note clip's `offset=`;
      the song renders exactly what was heard. Part 4: View › Session — the grid in the lanes' place, every gesture
      one line, fills and pulses eased; shots session-view(-mid), launch-recorded. N39 DONE.
- [x] **N40** A video lane (R-VIDEO-1). Round 18 (the design): one picture a song with an offset; the host probes,
      decodes, muxes; `video.time` in the model; `render --video` copies the stream beside the mix. Part 1: the service
      and the host — `#avideo`, `video set|remove`, `set vd_1.offset`, the probe kept per file, `video` in the model
      (`time` through the tempo map, moved by the pump), `VideoReader` (a frame at a time, fitted, forward with no
      seek), `render --video` and `muxVideo` (the stream copied, a keyframe cut, the end in decode order, the mix
      interleaved); L2 with a fake host, L3 `solaris_video` against the real FFmpeg and ffprobe. Part 2 (the plan's
      part 2 cut in two — the window, then the lane and the export): View › Show Video — `VideoPanel` in a window, the
      frame at `video.time` from the host's decoder (`App::onVideoFrame`), asked only on a change; the picture fading
      over the words, a jump dissolving; `video.path`/`at`/`end` in the model; shots video-window(-mid). Part 3: the
      picture's row between the ruler and the lanes (`top()` the lanes' LIVE top) — thumbnails at the model's
      `video.thumbs` points from a second host decoder, a few a frame, kept, faded in; dragged → ONE `set <vd>.at=<beat>`;
      the Export sheet's "With the video" (MP4 / MKV, `--video`); shots video-lane(-dragging), export-with-video. Found
      on the way: stale anchors in DR-AUTO-5, DR-CLIP-6 and DR-UI-10's step/zoom paragraphs re-pointed by symbol (D-22).
      N40 DONE (a live look at the GTK window's decoder owed).
- [x] **N41** Sharing through a folder: merge by node (R-COLLAB-1). Round 19 (the design): the base is what this window
      last read or wrote; an atomic save; the file looked at once a second; nothing unsaved → reload, else a three-way
      merge node by node (the versions' node table), the same new id renumbered on mine, conflicts asked (`project sync
      --take`), a save refused while one is pending. Part 1: the merge in the model — the versions' node table moved to
      `model/NodeTable` and shared; `mergeSongs` (three ways, node by node; conflicts kept as mine and listed; the same
      new id on both sides renumbered on mine with every reference; orders follow the side that changed them),
      `takeTheirs`, `tidyOrders`. Part 2: the service — the base (the text last read/written, its canonical song), the
      atomic save, `pump` looking once a second, `project sync [--take theirs|mine [<node>]]` (an edit only when it
      changes the song; reload when nothing is unsaved), the model's `sync`, the save guard (a file that is not a song
      written whole); L2 with two services on one file. Part 3: the window — a toast each time the song follows its
      file; the Conflicts sheet (opened on its own when a sync asks, and from File › Conflicts…): rows keyed by node,
      what tells the sides apart (the fields that differ), Keep Mine / Take Theirs and both for all, ONE line each; shots
      conflicts-sheet(-answered-mid). N41 DONE.
- [x] **N42** Accessibility: UI scale, high contrast, AT-SPI names, keyboard reach (R-ACCESS-1). Round 20 (the
      design): cosmo's eased UI scale; high contrast as one eased amount on cosmo's tokens; the accessible list
      (every widget's controls: role, name, value, bounds, actions) walked by Tab / Enter / the arrows, and given to
      AT-SPI by the host through ATK. Part 1: `settings set uiScale=` (cosmo's steps; another refused) and
      `highContrast=on|off` (a toggle beside Reduced motion — the design's `contrast=` became it); the App eases both —
      laid out, drawn and hit-tested at the drawn scale; cosmo's palette gained `setContrast` (its 41 shots
      byte-identical). Part 2: `A11yNode` (app/A11y.h) — the song bar, Home, the browser, the lanes' headers, the
      dock, device windows and the modals list their controls; `App::accessibles` in reading order, a modal's alone;
      activation the click a node stands for (a second recogniser on its own clock); Tab / Shift+Tab, Enter / Space,
      arrows (Shift a tenth), Escape; the ring travelling and fading. Part 3: the host's ATK bridge
      (host/Accessibility.h — plain ATK, read back with no display): the list's controls as AT-SPI objects (role, name,
      value, extents at the drawn scale, states, click / increment / decrement back to the App), kept by key, the focus
      said; the window's drawing area hangs it under its accessible, read when a screen reader asks and every 200 ms.
      Read live once through libatspi on a private bus. N42 DONE.
- [x] **N43** Localisation (R-ACCESS-2). Round 21 (the design): the window's own words only, English the key
      (`tr` / `trc` / `trn`, `{1}` placeholders), `lang/<code>.strings` compiled in; English, Vietnamese and the
      pseudo-language `en-XA`; `settings set language=auto|en|vi|en-XA`; a switch dissolves the window; proved by the
      strings drawn in `en-XA` and a scan of the code's keys. Parts: (1) the table and the setting; (2) the shell;
      (3) the song view. Part 1: `solaris_strings` (strings/ — tr / trc / trn / fill, plural rules, the pseudo-language,
      `auto` from the OS; tables parsed with refusals by line and compiled in by embed_strings.cmake), `lang/vi.strings`
      begun, `settings set language=` (refused naming the nearest), `settings.language` / `settings.languages[]`.
      Part 2: the shell — `app/Words.h` (tr at paint; `say` / `sayn` for words a widget stores, `shown` each pass, data
      never translated; `N_`); the App resolves the language (the OS's for auto) and DISSOLVES a switch (the old language
      painted, the new over it in a layer, 180 ms linear, a switch back turning round); each pass relabels what cosmo's
      widgets store (opt-in `relabel` setters on MenuStrip, ContextMenu, ConfirmDialog; HistoryView `title`, ContextMenu
      `renameTitle`); Home, the song bar and its menus, Settings (Interface › Language), Export, Relink, Conflicts, the
      dialogs, the toasts, their accessible names; `vi.strings` 248 lines; UI tests: the dissolve caught, en-XA's every
      string the table's, the source scan; shots home-vi, menus-vi, settings-vi, home-pseudo, settings-pseudo,
      language-dissolve-mid. D-24 filed (en-XA's song bar at 1024 px).
      Part 3a (part 3 in two commits): the lanes' side — the browser (tabs, rows' words, a pattern's counted note), the
      lanes (Snap and its step's name as words, takes, badges, groups' bands, empty hints, new names in the user's
      words), the ruler, markers, tempo, the session grid, every menu they open; `vi.strings` 356 lines; the en-XA test
      for this side; shots lanes-vi, lanes-pseudo.
      Part 3b: the dock and the windows — the dock's cards, counted lines, menus, tabs, labelOf's words, accessible
      names; ParamMenu; window titles kept as words; the roll's toolbar and lanes; the automation window's rows and Loop
      choices (re-shown in its advance); a device window's buttons and lines; the face's "Main"; the loudness and video
      windows; vi.strings 499 lines — the window's every word; the en-XA test for this side; shots dock-vi, dock-pseudo.
      N43 DONE.
- [x] **N44** Analysis tools: separation, audio-to-MIDI, chords (R-ASSIST-1). Round 22 (the design): the analysis in
      the DSP library (an exact STFT; median-filter separation, soft masks; YIN tracking split at onsets; chroma, the 24
      triads, Viterbi); `clip separate`, `clip to-midi`, `chords detect` / `chords clear`, each one edit; `#achord`; a
      ruler band. Parts: (1) DSP; (2) the service; (3) the window.
      Part 1 (DSP f0d6fc1): `src/analysis/` — Stft (exact inverse), Separate (median filters, Wiener masks), Transcribe
      (the tuner's YIN lifted into `meter/Yin`, onsets), Chords (chroma, 24 triads, Viterbi); REQ-analysis-1…4; 294 unit
      tests, 63 integration checks through the Basic Synth; the pointer bumped.
      Part 2 (the service, `ServiceAnalysis.cpp`): `clip separate` (two files in Separated/, two clips on new lanes
      under its own, each its own strip), `clip to-midi [--instrument]` (a pattern "<name> notes" on a new track, its
      notes in beats through the tempo map), `chords detect [<ac>]` (a clip's raw render or the song's mix; the span's
      chords replaced, one across an edge cut) and `chords clear`; consolidate's raw render lifted out as
      `renderClipsRaw`; `#achord`; the model's `songChords[]` (`chords` was taken by `--chord`'s vocabulary — Round 22
      amended); `chords.detected`; the time edits move chords as sections. L2 three tests, model one; six mutants red.
      Part 3 (the window, `TimelineChords.cpp`): a chords' band at the ruler's foot, eased in and out, the picture's row
      and the lanes sliding under it; each chord keyed, fading and easing, named, an accessible; a clip's menu —
      Separate harmonic / percussive, To MIDI, Detect chords; the ruler's (the band too) — Detect chords, Clear chords;
      the rig plays back sounds a test made; UI `test_the_chords_band`, en-XA covers the band; shots chords-band,
      chords-band-growing, chords-menu; vi.strings; nine mutants red. DR-UI-10's stale anchors re-pointed. N44 DONE.

### O — automation clips (user request, 2026-10-19; discussion round 23; R-AUTO-14)
*"it is not create pump — it should be create a clip for automation and user can copy just like a midi track"*. The
user chose: Create Pump removed; automation clips on lanes like MIDI clips; copies linked (Make unique forks); the loop
setting replaced by clips that repeat, old songs converted.
- [x] **O1** The model, the engine, the service: an automation's points in its own beats with a `length` and a `rest`;
      `#aclip auto=`, `#alane auto=`, `#aauto of=` (Make unique); `autoclips = on` and the adoption of older songs; the
      engine's spans; `auto create` makes the track and a clip, `auto add --length --rest`, `clip add --auto`, `set
      <au>.length|rest`, the clip verbs on automation clips, `--pump` and `<au>.loop|at` gone; time edits; the model's
      fields; L2 + model + engine tests measured; the API. The window's span grips, Loop combo and Create Pump go with
      their tests (the AUTOMATION rows stay until O2).
      — DR-AUTO-9 (DR-AUTO-8 withdrawn). L2 two tests (measured: eval every beat, a render within 0.15 dB, the dip >
      15 dB; an older song plays as before), model one, engine one, UI one; shot automation-length; 10 mutants red, one
      equivalent (the overlap cut — the engine reads the span that began last) deleted as dead code. The EDM and canon
      demos pass unchanged. Found: a stale object after a header change made a test fail twice — a clean rebuild of the
      touched targets cleared it (noted for the gotchas).
- [x] **O2** The window: automation tracks among the lanes, the AUTOMATION section gone; clips drawing their curve and
      its repeats; points edited in a clip; moved, copied (Shift-drag, Ctrl+C/V) and resized by the clip; the clip's
      menu (Make unique, Length ▸, Open automation, Copy ID, Delete); the window's Length combo, rest and clips; shots.
      — DR-AUTO-9 part O2 (DR-AUTO-5 rewritten). UI two tests new (the clip: edits, repeats, menus, its track; copies by
      Shift-drag and Ctrl+V, its end, two clips easing together), bezier/IDs/en-XA aimed at the clip; shots
      automation-clips, automation-clips-easing; 6 mutants red (one survivor made `autoPointAt` report what is drawn).
      R-AUTO-14 DONE.

### P — selecting several clips (user request, 2026-10-19)
*"user should be able to drag and drop to select multiple object"*. R-CLIP-11.
- [x] **P1** `clips duplicate` / `clips delete` beside `clips move`; the timeline's selection a set, each clip's ring eased;
      the box (a drag from empty space, Ctrl+drag anywhere; Shift adds), Shift/Ctrl+click; a selected clip dragged carries
      the selection (`clips move --by`, Shift: `clips duplicate --by`, the copies selected); Delete, Ctrl+D, Ctrl+C / Ctrl+V
      on the selection; Duplicate selects its copies (one clip too).
      — DR-CLIP-11. L2 one, UI one (and the ruler test's Ctrl+D then Delete now takes the selected copy); shots
      clips-box-select, clips-selection-dragging; 16 mutants red. Found on the way: DR-CLIP-9's anchors were stale
      before this (re-pointed), and DR-PERF-2's `ownWorkOf` pointed into the wrong file.

### Q — the piano roll: copy by Shift-drag, Alt+wheel, a new note like the last (user request, 2026-10-20)
*"piano roll note should be able to copy too — when you shift, copy note too — when alt scroll, lower the selected param
of note (vel, bend, mod, ..) — when create new note, use the same atribute as last selected note"*. R-ROLL-12…14; the
copy by Ctrl+C / Ctrl+V was already R-ROLL-8's.
- [x] **Q1** Shift-drag copies a note or the selection (ONE `notes add`, the copy look eased, the copies selected); the
      roll's model note — a click makes a note of the last selected note's length, velocity and chance (R-ROLL-12, 14).
      — DR-ROLL-12, DR-ROLL-14. UI one; shot piano-roll-copy-dragging; 11 mutants red (one survivor — a moved note
      losing the model — made the test follow a moved note and a moved selection). No new grammar.
- [x] **Q2** Alt+wheel raises or lowers the lane shown for the selection: `notes set --vel-by | --chance-by`, `expr set`
      (R-ROLL-13).
      — DR-ROLL-13. L2 one, UI one; shot piano-roll-alt-wheel; 12 mutants red. R-ROLL-13's Bend/Mod rule detailed while
      building it (points at a note's edges keep the lane outside it as it was). The GTK host passes Alt with the wheel:
      not yet driven live — owed with the other live checks.

### W — notes pasted from one clip to another (user report, 2026-10-21)
*"should be ctrl c and ctrl v the midi from one to another midi clip not just in 1 midi clip"*. R-ROLL-8 already
promised it; D-25.
- [x] **W1** A roll just opened (from its clip, anywhere) takes the keys; a press anywhere in a roll's window — its title
      bar too — gives it the keys, judged once the press is routed. — D-25 closed; DR-ROLL-8 (its stale anchors
      re-pointed). UI one; 3 mutants red.

### Y — the rack and the play key (user request, 2026-10-21)
*"should be able to drag and drop order of effect — in source, the signal generator should be in seperate section, so
that user know that is where the sound is generate, the other section is filter — when selected none (click to
nothing on timeline) that mean play section is belong to timeline selected not midi clip"*. R-FX-5a, R-FX-5b, R-ROLL-6
amended.
- [x] **Y1** Space plays the front roll's clip only while that roll has the keys; a click on the lanes gives it back to
      the song (R-ROLL-6 amended). — DR-ROLL-6 (its two stale anchors re-pointed). UI the roll-play test extended; 1
      mutant red.
- [x] **Y2** A card's rack in two labelled sections — Generator (or Input) and Effects — its chips keyed and eased, so a
      rack changed anywhere slides and fades (R-FX-5b). — DR-FX-5b. UI one; shot mixer-rack-sliding (and every mixer
      shot shows the sections); 5 mutants red. Found: a rack changed from a shell used to swap its chips' labels in one
      frame — now they slide.
- [x] **Y3** An effect's chip dragged to its place: ONE `device move --to` (R-FX-5a). — DR-FX-5a. UI one; shot
      mixer-effect-dragging; 6 mutants red (one survivor — the generator taken — made the test check mid-drag).

### Z — a trap / EDM track (user request, 2026-10-21)
*"make me a track that is trap/edm with really dope drop"*. R-SVC-13.
- [x] **Z1** `demo/trap`: an original trap track written by `make_script.py` as a `solaris-cc` script, rendered, and
      measured by `measure.py` (ctest `trap_track_measured`, label long); delivered to ~/Music/Solaris.
      — DR-SVC-13. *Magnetar*, 2:08, all 23 checks pass; 2 musical mutants red. Found and fixed: D-26 (the audit called a
      wavetable silent). The first balance had the 808 carrying the drop (the snare −21 LU, the hats −31 under the mix):
      measured per stem, rebalanced; the limiter's true-peak mode for the louder transients. Delivered
      ~/Music/Solaris/magnetar.*.

### A — a progressive house track (user request, 2026-10-21)
*"make me a progressive house song that have really emotional melody"*. R-SVC-14.
- [x] **A1** `demo/progressive`: an original progressive house track written by `make_script.py` as a `solaris-cc` script,
      rendered, and measured by `measure.py` — the melody's pitch read from the lead and the piano (ctest
      `progressive_track_measured`, label long); delivered to ~/Music/Solaris.
      — DR-SVC-14. *Afterglow*, 3:18, all 29 checks pass; 2 musical mutants red. The first take was flat (the verse within
      a decibel of the drop, the builds starting as loud as they ended): the sub to the drops, a softer verse groove, the
      pluck out of each build's first half, the lead swelling through the builds. Delivered ~/Music/Solaris/afterglow.*.

### F — a Trap Nation–style track and an NCS-style track (user request, 2026-10-21)
*"make me a song in trap nation style and a song in NCS style, feel free to develope more vst3, instrument, effect to
complete the goal"*. Both tracks original — the styles' sound, nobody's song. R-FX-18, R-FX-19, R-SVC-15, R-SVC-16.
- [x] **F1** The shaper (DSP `0176d08`, REQ-fx-shaper-1) and the transport (REQ-device-12): the engine tells every device
      where the song is before each piece; the pointer bumped; L2 (R-FX-18).
      — DR-FX-18. DSP: 7 unit tests, 1 integration check, 6 mutants red. Solaris: L2 one (a render from beat 2.25 the
      same as the start's), the engine's call as a mutant seen red; the effect count updated; API regenerated.
- [x] **F2** A vowel filter (DSP `65fbebf`, REQ-fx-vowel-1) — vocal-chop-like leads with no recording (R-FX-19).
      — DR-FX-19. DSP: 6 unit tests, 1 integration check (the formants where the table puts them), 6 mutants red.
      Solaris: the pointer bumped; L2 one (an automated vowel moving a saw's formants A → I), the registry's setter as
      a mutant seen red; the effect count 23; API regenerated.
- [x] **F3** An original Trap Nation–style track — future bass chords wobbling on the shaper, vowel chops, 808s, a
      half-time drop — measured, delivered (R-SVC-15).
      — DR-SVC-15. `demo/futurebass`: *Halation*, 2:17, C♯ minor at 140 half time; all 30 checks pass (ctest
      `futurebass_track_measured`, label long); 4 musical mutants red (the chop off the grid, the vowel bypassed, the
      wobble's rate, the 808's glide). Found on the way: a shaper's rate is a choice and not automatable (six shapers,
      each switched by its depth); a detuned unison beats harmonics through the formants (one voice); the vowel's line
      A E I O U makes a slow "oh" → "ah" say "ee" (an 8 ms cut); the 808 carried the drop (rebalanced per strip).
      Delivered ~/Music/Solaris/halation.*.
- [x] **F4** An original NCS-style track — bright electro / future house at 128 bpm, a bouncy FM bass, a hook — measured,
      delivered (R-SVC-16).
      — DR-SVC-16. `demo/futurehouse`: *Starward*, 2:30, G major at 128; all 26 checks pass (ctest
      `futurehouse_track_measured`, label long); 4 musical mutants red (no pump, the pump off the grid, the bass on the
      beat, the lead a semitone off). The pump is the shaper's alone — no compressor, no key. The first take's builds
      ended louder than their drops and the verse sat within 1.5 LU of the drop; the kick set every peak and the bass sat
      7 LU under the chords — rebalanced per strip, the limiter's release halved. Delivered ~/Music/Solaris/starward.*.

### G — a future bass track that tells a story (user request, 2026-10-21)
*"make me another future bass banger, that sound good, apply style from san holo, illenium and use advance music theory
for better melody, translate a real emotional, story into a music"*. Original — the styles, nobody's song. R-INST-12,
R-SVC-17.
- [x] **G1** A guitar (DSP, REQ-guitar-1/2): the piano's modal string plucked — released from rest, the pick's release
      rounding the highs — under a body; a palm mute, a fret release, eight strings, the bend (R-INST-12).
      — DR-INST-12. DSP 83b0d60: `StringPartialBank::pluck` an initial condition (physical/README §14), `Guitar`
      (instrument/README (GT1)–(GT8)); 10 unit tests, 1 integration check, 8 mutants red (a 9th survived and showed a
      bend grid bought nothing — removed). Solaris: the pointer, L2 one (the wheel not forwarded as a mutant, red), the
      instrument list in the refusal test, API regenerated.
- [x] **G2** The track: a story in eight scenes, its leitmotif transformed, borrowed chords, a deceptive cadence, a
      modulation up a major third, a minor plagal ending — measured, delivered (R-SVC-17).
      — DR-SVC-17. `demo/storytrack`: *Porch Light*, 2:34; all 40 checks pass (ctest `story_track_measured`, label
      long); 6 musical mutants red. Found: a melody inside chords cannot be read (the photograph's right hand on its own
      piano); an all-bin chroma hears a detuned unison's skirts (peaks only) and a saw's overtones are not wrong notes; a
      growl must alternate open and shut to talk; the first balance buried the guitar 17 LU under the chords. Delivered
      ~/Music/Solaris/porchlight.*.

### H — a melody skill, approved by ear (user request, 2026-10-22)
*"now you have to learn and create skill for making melody / the melody skill is base for everything / i will be the
approver / apply music theory to make a list of melody for me show it in local host / i will judge and tell you which
melody sound good / the goal is you build a skill arstro.solaris.compose.melody skill that understand how to make a
good melody"*. Tooling, not product: the skill lives in `.claude/skills/arstro.solaris.compose.melody/`.
- [x] **H1** The skill: the method (SKILL.md), the theory (references/theory.md), the engine (scripts/melody.py: a
      motif developed through a form, adapted to each chord — a tonal sequence — fitted, a graded rubric), the
      renderer through solaris-cc (render.py), the Melody Lab on 127.0.0.1:8787 (serve.py + assets/audition.html:
      piano roll, playhead, five verdicts and a note → data/judgments.jsonl), taste.py (verdicts → data/weights.json),
      the taste ledger (taste.md). batch-001: 16 melodies, 8 styles, in ~/Music/Solaris/melody-lab/batch-001.
- [x] **H2** The user's verdicts on batch-001 → taste.md's first lessons, weights, rule changes; batch-002.
      — Nothing above okay (7 okay, 8 weak, 1 no): "too random", "no emotional", "the rest is not in natural place".
      Engine 2: two-bar phrases returning exactly, held phrase ends, leaning notes capped, rests measured. Then, on the
      user's request to learn from professionals (references/research.md): Ableton, Gary Ewer, NI, Lost Stories, PML;
      Narmour / Schellenberg / Pearce & Wiggins (expectation is learned); the earworm study; other composing skills
      (toolkits, no craft); and scripts/corpus.py measuring 880 POP909 melodies (MIT) → data/corpus_stats.json.
      batch-001 measured 3.38 bits of surprise an interval against real pop's 2.94 — "random" in numbers. Engine 3:
      real phrase rhythms, corpus-shaped motion (repeats allowed, reversal after leaps), expectedness scored, targets
      recalibrated. batch-002: 2.98 bits, 10 of 16 exact returns, no rest mid-phrase.
- [x] **H3** The user's verdicts on batch-002 (engine 3) → taste.md; is "random" gone, which styles are good.
      — 4 good, 6 okay, 6 weak, 0 no (mean 2.88 from 2.38). Lessons: call and response over the hook loop; dwell more,
      surprise less; (hint) simpler lines. The taste learner tempered (it would have let four verdicts outvote the
      theory). batch-003: call/period, 3.0 bits, 14 of 16 inside real pop's middle half.
- [x] **H4** The user's verdicts on batch-003 → taste.md.
      — 1 love (the first), 5 good, 8 okay, 2 weak, 0 no (mean 3.31). The user's words: "the melody is not luxury"
      (choppy articulation copied from the corpus's MIDI → legato; the lush styles on 7th / maj7 / add9 chords) and
      "the ending is not good" (→ a V7 → I cadence, the tonic on bar 8's downbeat held, no lean into it, the home chord
      after it). Surprise made a gate (3.25 bits). batch-004: 2.99 bits, all 16 ending home on the downbeat.
- [x] **H5** The user's verdicts on batch-004 → taste.md.
      — Judged in part (01, future bass, good), then the user's words: "these melody quality are still too far to be a
      song … need a break through". batch-004 superseded by H6.
- [x] **H6** The breakthrough: songs written as songs. references/songwriting.md (prosody — the lyric's stresses on
      the beats; the verse / pre-chorus / chorus jobs; melodic math — lines in mirrored pairs; the title as the hook;
      the money note; the cadence home; the arrangement by section; sources: Ewer, Conniff, Lost Stories, Hit Songs
      Deconstructed, top40theory / Max Martin; and a corpus check that did NOT confirm "the chorus is higher" in POP909,
      said so). scripts/songbook.py: three original songs by hand (verse 8 + pre-chorus 4 + chorus 8 bars, words) —
      Paper Lanterns (future bass), Slow Sunday (lo-fi), Run With Me (progressive house) — and song_metrics (stresses
      on the beat, misstress, rests, section register, climax, hook return, cadence). scripts/song.py: each song
      arranged by section through solaris-cc, the lead sung (mono synth → the vowel filter, the vowel automated per
      syllable) and on a piano; `--measure` per-section stem loudness (the lead 3–6 LU over the loudest other part)
      and the sung lead YIN-checked within 50 cents. The lab shows songs (sections, chords, a karaoke line, the lyric,
      sung / piano). Found: the lab's piano roll never drew (an `<svg>` made with createElement) — fixed.
      ~/Music/Solaris/melody-lab/songs-001.
- [x] **H7** The user's verdicts on songs-001 → taste.md.
      — All three good (Run With Me rated love twice, then good): mean 4.0, against the 8-bar lines' best of 3.31.
      Lesson 9 holds; hint 10 (the catchiest hook is short, repeated at once, with one unusual leap — the earworm
      study's finding too). The user's words: "it's better now, but need to improve more".
- [x] **H8** songs-002: the whole song and a voice that sings. songbook.py: songs are PARTS (verse, pre, chorus,
      bridge, tag) and a FORM (an intro teasing the hook, verse, pre, chorus, a drop on the hook, verse 2 with new
      words on the verse's notes, chorus 2 with a harmony, a bridge that turns the story, the last chorus ending on vi,
      a tag landing home) — three bridges, three verse-2 lyrics, three tags written; a held note into the next line
      leaves a breath. song.py: the arrangement by section kind; the voice with a late vibrato (the mod lane — found:
      the synth's vibrato sounds only with the wheel up, so songs-001 and the 8-bar lead had none), a scoop into each
      phrase (the bend lane), consonants (noise through a key-tracked high-pass), doubles and a harmony; found: the
      voice's detuned second oscillator made the vowel filter ring 5.5 LU louder — in tune now. The lab: the roll
      scrolls with the playhead for a whole song, a click plays from there, the hook drawn in outline.
- [x] **H9** The user's verdicts on songs-002 → taste.md.
      — 01 Paper Lanterns good, 03 Run With Me good, 02 unrated; then the user turned to the sound itself:
      "now come to the sound design" (→ section J).

### J — future bass sound design, approved by ear (user request, 2026-10-22)
*"now come to the sound design / I need you to focus on future bass only / give me verse, build up, drop separately i
will judge the sound design / all will be write in skill arstro.solaris.sound.design / … for verse need to have reese
bass, airy bell and main synth / for drop need super saw, bass, kick and bassline sync, a lot of percusion to fill
between / learn from professional from trap nation first"*. Tooling, not product: the skill lives in
`.claude/skills/arstro.solaris.sound.design/`.
- [x] **J1** The skill (research first) and the three sections — verse, build-up, drop — for the Sound Lab.
      — references/research.md: NI, EDMProd, Loopmasters, PML, Feelyoursound, Unison; reese (Attack, NI, Soundbridge),
      the FM bell (Splice), build-ups (Soundbridge, MusicRadar) — and, said plainly, no production material from Trap
      Nation itself (a channel, not a producer). references/future-bass.md: every element's recipe in Solaris's own
      parameters and why. scripts/futurebass.py: fb-001 from Paper Lanterns at 150 bpm half time — the verse (reese,
      airy FM bell, the main synth as pluck + saw lead), the build (quickening filtered stabs, kick and snare rolls, the
      snare up an octave, noise and pitch risers, the breath, a clap, the landing), the drop (the supersaw carrying the
      melody with a pitch rise and a 1/16 tremolo, a sub and a mid bass struck with every kick and ducked by it, snare +
      clap on 3, hats, rolls, snaps, toms, a shaker, a ride, crashes). Each element its own strip with its space in its
      rack, rendered alone; every element's loudness measured. Found: the duck's default half-beat release held the sub
      down ~600 ms behind the kick's tail (2.6 dB) — a 70 ms release: 9.4 dB, back within 200 ms. scripts/lab.py: the
      Sound Lab (127.0.0.1:8788) — the melody lab's server with a data folder and a title of its own; the page shows a
      sound section (a timeline, the element solos, the recipes, the levels). The implement skill points here.
- [x] **J2** fb-002: "make me 4 verse, 4 build up + drop all in future bass, i will judge, don't continue on current
      melody" (fb-001 left unjudged). futurebass.py rebuilt around TRACKS — four original tracks, each its own music
      (melodies written in order, checked: 79–88 % chord tones on strong notes, 3.10–3.27 bits) and its own design:
      Afterlight (bright, Illenium), Glass Garden (dreamy, San Holo: a vocal-chop main synth, a glassy bell, scooped
      chords swaying at 1/8), Embers (dark, Said The Sky: a driven reese, a celesta bell, a folded mid bass, trap
      percussion), Neon Tide (quirky, Flume: a metallic bell, a square pluck, gated stabs dropping into each note, swung
      percussion). The build runs into its drop in one clip. Each kick tuned into its key. Levels measured and set;
      the kick ducks the sub 9.0–11.1 dB.
- [x] **J3** The user's verdicts on fb-002 → taste.md; fb-003 changes what they named.
      — good 1 (verse 2 Glass Garden: the softest), okay 6, weak 1 (verse 1). Their words: the reese "not deep
      enough, need more ambient"; the bell "high cut a little bit and more depth"; "synth is too rough, need more soft
      synth"; the drop "need some rest note and counter melody"; "kick is not punchy enough, need some hard bass";
      "super saw need to be more sharp" (twice). Standing lessons 1–6 → every named recipe changed (the reese an octave
      lower, louder sine, chorus, a room; the bell high-cut 6.5 kHz, a 6.5 s room; the main synth softer; the supersaw
      open to 14 kHz with presence and air EQ; a click layer, +70 % transient and tube density on the kick; the mid bass
      driven 18 dB; the drops' melodies with rests and a vocal-chop counter-melody). Measured, with measures that track
      the words: the supersaw's centre 1.9–2.1 → 2.7–2.9 kHz; the kick's hit 3–6 → 7–10 dB over the mix (a peak-vs-tail
      measure had not tracked the verdict — replaced). fb-003: the same four tracks, the lessons applied.
- [x] **J4** The user's verdicts on fb-003 → taste.md.
      — 2 of 8 judged: verse 2 good, verse 1 okay, both "bell is not good"; the drops never judged. Lessons 7 (the vocal
      chop is liked) and 8 (the bell).
- [x] **J5** (2026-11-27) "give me 5 future bass song … clean sound and energy drop … also fix the skill" — five songs
      written and a first one rendered on the Basic Synth (a levelling pass, lower registers, a harmonic bell). The
      user heard it and stopped the batch: *"the synth you use is scrap and the sound design quality is nowhere near
      acceptable"* → section K. Not committed; superseded.

### K — an analog synth, and the sound skill remade on it (user request, 2026-11-27)
*"remove the skill, remake the skill for me / i'm starting to think the problem is the synth, the synth limited you so
you can not make good music / … create me a synth that replicate an analog synth, learn future bass online and make me
a song that is good, energetic. feel free to make new instrument if needed / any new instrument you make need to have
good UI UX, physical base (math base) and follow music industrial standard / learn from serum, massive"*.
- [x] **K1** The analog synth (R-INST-13, DR-INST-13; DSP REQ-analog-1…6, commits 388e059, 06ec9da): alias-free
      oscillators at 2× (a saw's strongest alias 85.9 dB under its fundamental), the JP-8000's seven-voice unison by
      Szabo's measurements, a four-pole zero-delay-feedback ladder with drive, capacitor envelopes, a pitch envelope,
      an LFO on the beat; registry `analog`, 59 parameters. Here with no engine or service code: its latency
      compensated, its LFO on the song's beat (L2 test; mutant seen red). Its face draws the unison, the pulse and
      the ladder's response (shot `analog-window`).
- [x] **K2** The sound design skill removed and remade on the analog synth; a future bass song, good and energetic.
      — `.claude/skills/arstro.solaris.sound.design/` rewritten whole: SKILL.md (the method; "if three honest tries
      at a patch fail, the instrument is the limit"), references/analog-patches.md (the synth's controls in a sound
      designer's terms, every patch and why, the level targets), references/research.md (Szabo, Zavalishin, band-limited
      steps, Serum/Massive practice, future bass guides — and what was not found), taste.md (the user's verdicts kept as
      eight lessons), scripts/futurebass.py (whole songs — intro, verse, build, drop, break, build, bigger drop, outro —
      every synth part an `analog` patch; `--check`; a levelling pass to per-element targets; measures per section),
      scripts/lab.py. songs-002 in the Sound Lab: Hold the Sky (E minor, 150) and Wildfire Hearts (D major, 140).
      Measured on Hold the Sky: the drop 5.3 LU over the verse, the kick's hit 7.1 dB over the mix, the kick ducking
      the sub 8.2 dB, peak −0.7 dBFS. The lab's timeline names a song's sections.
- [x] **K3** The user's verdicts on songs-002 → taste.md.
      — "still not good, your bass design is worst … currently the kick is not punchy enough"; and the drop's shape,
      set by the user: a trap kick (their own sample pack) and snare, a straight saw with no glide that strikes with
      the kick and stops at the snare, five options to judge the bass and the saw. Lessons 10, 11.
- [x] **K4** drops-001: scripts/drops.py — the bare drop (the Sampler playing the user's `kick_trap`, a tight snare
      and clap, one saw bus, one bass; Em · C · G · D), five saw × bass designs, levelled; the kick's hit 8.3–8.5 dB
      over the mix, the saw and bass stopped at the snare (measured). The lab lists batches newest last.
- [x] **K5** The user's verdicts on drops-001 → taste.md.
      — Drop 2 (808) love, "love the bass of this"; 1 and 3 okay; 4 weak; 5 no. Then: fewer kicks (1, 4, 6; snare 3, 7)
      and "more advanced chord that bring mood". Lessons 12, 13.
- [x] **K6** drops-002: `drops.py --moods` — the loved design on the sparser pattern, five chord sets (Bittersweet,
      Longing, Dreamy, Lifted, Falling).
- [x] **K7** The user's verdicts on drops-002 → taste.md.
      — love 2 (Longing, Falling), good 3: mean 4.4, the best batch yet. "you are getting somewhere, try adding
      melody, i really love the progress". Lesson 14.
- [x] **K8** drops-003: `drops.py --melody` — a straight saw lead over Longing, Falling and Dreamy, answering and
      soaring; fit 82–97 %, 2.89–3.23 bits.
- [x] **K9** The user's verdict on drops-003 → taste.md: "for the lead it need portamento and try different melody
      that is more emotion" (lesson 15).
- [x] **K10** drops-004: the lead legato with an 80 ms glide and a late vibrato (the slide measured in the stem); five
      new melodies — the cry, sighs, tears, the reach, the ache.
- [x] **K11** The user's verdict on drops-004 (chat) → taste.md lesson 16: "the lead is too simple, future bass need
      some unique lead, learn online".
- [x] **K12** drops-005: `drops.py --leads` — five lead sounds learned from published lead breakdowns (research.md
      ## The lead), layers on a Lead bus, levelled to −14.5 LUFS; one melody and mood so only the sound differs.
- [x] **K13** The user's verdict on drops-005 → taste.md lesson 17: Lead 1 (Glass stack) loved; "now make it more
      advance, a call and response using pluck and lead".
- [x] **K14** drops-006: `drops.py --calls` — an analog pluck (`PLUCKS`) and five call-and-response writings (`CALLS`)
      with the Glass stack; both lines checked against the chords, levelled (lead −14.5, pluck −17 LUFS).
- [x] **K15** The user's verdict on drops-006 (chat) → taste.md lesson 18: "not this kind of pluck, should be clean
      and thick pluck". The five writings remain unjudged.
- [x] **K16** drops-007: `drops.py --plucks` — five clean, thick plucks (`THICK`) on one call and response, levelled.
- [ ] **K17** The user's verdicts on drops-007 → taste.md (still open; the user moved on to "try melodic dubstep").
- [x] **K18** dubstep-001: `dubstep.py` — the melodic dubstep drop on the approved parts, with held pumping chords, a
      big snare, hats and a growl bass (four kinds); five drops; the wobble rates measured in the stems.
- [x] **K19** The user's verdict on dubstep-001 (chat) → taste.md lesson 19: the genre's shape in their words; no
      wobble bass.
- [x] **K20** dubstep-002: `dubstep.py` rewritten to it — hard snare, saw to the snare, an 8-bit arp, a heavy bass with
      no LFO, a heavy lead; five melodies, one counted fast to settle the count.
- [x] **K21** The user's verdicts on dubstep-002/003 (chat) → taste.md: "arp stop when snare" (done, dubstep-003);
      "please make more simple melody, you are not ready for advanced melody" → lesson 20.
- [x] **K22** dubstep-004: `dubstep.py` `SIMPLE` — five melodies of two or three long chord notes in one repeated rhythm.
- [x] **K23** The user's verdict on dubstep-004 (chat) → taste.md lesson 21: "make the end of each loop more advanced
      so it got good ending".
- [x] **K24** dubstep-005: every eight bars end — a lead run, a snare fill, one more stab; a held final chord.
- [x] **K25** The user's verdict on dubstep-005 (chat) → taste.md lesson 22: new songs; the ending run over the last bar.
- [x] **K26** dubstep-006: `dubstep.py` `SONGS` — five keys, tempos, progressions, arps and simple melodies; per-song bpm.
- [x] **K27** drops-008: `drops.py --lfo` — the future bass drop (kick 1, 4, 6) with five beat-locked LFO treatments of
      the supersaw; rates measured in the stems (5.0, 7.5, 10, 2.5, 5.0 Hz).
- [x] **K28** The user's verdict on drops-008 (chat) → taste.md lesson 23: eighth-note rate right, the LFO must peak
      first and fade; bass heavier; saw more electronic. (dubstep-006 still unjudged.)
- [x] **K29** drops-009: the falling `saw` LFO on cutoff and level (shape measured in the stem), `HEAVY` bass layer,
      three "electronic" saw variants.
- [x] **K30** The user's verdict on drops-009 (chat) → taste.md lesson 24: the Digital saw has potential; the lead on
      the LFO too; a heavier bass; a different melody and chord per option.
- [x] **K31** drops-010: `SAW_LFOS` five strengths of the Digital saw, `LEAD_LFO`, the bass heavier (−12.5 LUFS),
      `LFO_SONGS` five moods with simple melodies.
- [x] **K32** The user's verdict on drops-010 (chat) → taste.md lesson 25.
- [x] **K33** drops-011: the saw's LFO on level only (the fade measured), `WEIGHT` under the lead and the lead gated to
      the chords, the thick pluck on the melody, the bass a clipped saw and square over the 808.
- [ ] **K34** The user's verdicts on drops-011 (and dubstep-006) → taste.md. (Offered, not started: the analog synth as a VST3 plugin.)

### T — tasks found on the way
- [ ] **T1** Promote Interstellar's `TextFit`, `EasedScroll`, `Glyphs`, `AnimatedRows`, `FadePage` into Artboard (via
      `arstro.artboard.implement`); both apps include them from there.
- [ ] **T2** The service publishes a fader's position law and a meter's scale in `AppModel`, so the web
      face stops re-deriving `MixerDock.cpp:89-90` (law 13; found merging C4b).
- [ ] **T3** D-2 (a renamed strip's lane and pattern keep the old name) and D-3 (a kit's pad names are
      not its parameter names) — found making the canon (C5).

### X — later (specified, not scheduled)
- [ ] **X1** Versions (R-VER) · [ ] **X2** Recording (R-REC) · [ ] **X3** Automation (R-AUTO)
- [ ] **X4** Equivalence test + control socket (rung 5)

---

## Decisions log (newest first)

- **2026-12-02 — Pulsar, decided without a round (the user asked for it built, in one message):** (a) Pulsar is a
  COMPOSITION in the registry, not a new voice — the analog synth's voice was judged and kept (taste.md lesson 1), so a
  second engine would have been a second sound to approve; what a "professional synth for most cases" lacked was the
  rack, so the rack is what was added. (b) The rack's distortion is `drive`, not `saturator`: the saturator is
  oversampled and latent, and Pulsar's latency must stay the voice's. (c) The 2.5D look is a SKIN of the generated
  face, not a hand-laid panel: every parameter the DSP library adds still appears with no UI code (law 2), and every
  test of the face's behaviour covers it. (d) The skin is Pulsar's only — the other instruments keep the flat face
  until the user asks. (e) The old `apps/solaris/instrument/pulsar/app` (a UI mock-up with no sound, 2 563 lines) was removed, not migrated:
  nothing in it was the registry's. (f) The VST3 wrapper now warms the device on activation and forwards the host's
  tempo (DSP REQ-vst-8) — both needed by an instrument with effects inside.

- **2026-11-17 — the family standard in Solaris (R-FAM), decided without a round (the standard was the founder's):**
  (a) a menu's key is drawn as its character (`Ctrl+,`), though the keymap and Settings › Keyboard spell it
  `Ctrl+Comma` — the family's menus say `Ctrl+,`; (b) Show History Tree… stays in the undo group (row 2), Show Agent
  stays the last row of View behind a rule; (c) Don't save at the window's close sends `project close` before quitting,
  as Home's does, so a declined autosave is not offered back; (d) "Render Stems…" keeps its name — only "Render…" sat
  beside "Export…"; (e) EVERY context-menu label became Title Case and five buttons sentence case, the Vietnamese
  table's keys with them; (f) the dashed New song card keeps its slot while it fades out, so the last song forgotten
  does not send it travelling; (g) `demo/prelude/makePrelude.cpp` clicks File's row 9 now (Export Mix as WAV…).

- **2026-11-17 — the accent is orange `#DD5A0C`, the logo is Synth sun, and there is an opening
  splash** (R-UI-2 amended on the founder's word, against its own earlier reason; R-BRAND-1..4,
  DR-BRAND-1). Solo stays amber and record red: orange now sits between them, knowingly. Home shows
  the logo; `linux_main.cpp` plays cosmo's splash in Solaris's brand (skipped with any argument or
  `SOLARIS_NO_SPLASH`). `[!]` UNVERIFIED: the splash window was not run live (L5), and nobody has
  yet looked at a full mixer in orange next to amber solo buttons — do that before calling the
  colour settled.

- **2026-10-30 — `solaris-cc mcp` (R-MCP-1, DR-MCP-1):** the user asked for MCP on solaris, interstellar
  and cosmo. One shared protocol library (`core/Mcp`, `mcp_tests`), three thin front ends; Solaris's is
  one song session with undo, exactly `shell`. `.mcp.json` at the repo root registers it via
  `core/Mcp/serve.sh`.

- **2026-10-20 — the roll's copy, wheel and model note (R-ROLL-12…14), decided without a round:** Ctrl+C / Ctrl+V on
  notes already existed (R-ROLL-8), so "copy" is built as Shift-drag (as clips have it); the model note is the note
  last PRESSED (a click, a drag, a resize, its stem), its velocity, chance and length; Alt+wheel works on the selection
  or else the note under the pointer, in the lane shown — on Bend and Mod the points under the notes, a note with
  none getting one at its start (a point holds until the next, as R-MIDI-3's lanes play).

- **2026-10-19 — selecting several clips (R-CLIP-11), decided without a round (the request was one gesture):** the
  objects are the lanes' clips of every kind (audio, MIDI, automation); the box starts on empty space (Ctrl: anywhere,
  as the piano roll's), Shift adds; a selection of several moves in time only — one clip still changes lanes; a
  Shift-drop copies the selection; Delete, Duplicate, Copy and Paste take the selection, each ONE line (`clips
  duplicate` and `clips delete` are new, beside R-ARR-3's `clips move`); copies are selected, Duplicate's too; Split
  and Quantize act on the clip clicked last.

- **2026-10-19 — automation clips (Round 23), asked and answered:** Create Pump removed; automation clips live on lanes
  like MIDI clips, each automation its own track, the AUTOMATION section gone; a copy is linked (Make unique forks); the
  loop setting is replaced by clips that repeat, old songs converted on read. Decided with them: a unique copy is an
  automation `of` the first (formulas still read the first); before an automation's first clip it reads its `rest`
  (the property's value when made), between clips the value the one before ended on; an automation's track is
  `#alane auto=` (not `track=`, which stays an instrument's).

- **2026-10-09 — the second brief, decided without a round (the user asked to build):**
  - bezier automation stores Interstellar's keyframe model (speed + influence per side) — one curve
    model in the suite — and is EDITED with cosmo's handles (Alt-drag pulls them, Alt breaks symmetry);
  - a double-click on a point still deletes it (R-AUTO-6); on the row's header or empty curve it opens
    the automation's window;
  - the zoom's grid IS the snap step on the lanes, and the deepest zoom does not snap;
  - "copy" goes through a host clipboard hook — the core has no clipboard;
  - "web" is NTWB through Arstro Remote, as cosmo's, not a web server of Solaris's own;
  - the song an agent makes is a public-domain tune, so it can be shared.

- **2026-10-09 — a solo-silenced strip still keys; a muted one does not; a key brings nothing into a
  solo.** A soloed bass must keep its pump (the EDM reason to sidechain at all) without the kick
  becoming audible; a mute is the user saying "this is off". The metronome lives in the Player, after
  the engine — the one place that is heard and never rendered.

- **2026-10-09 — the VST3 SDK is built from its sources by our CMake**, not through its own: v3.8.1 (the
  first MIT release) needs CMake 3.25 and this machine has 3.22; an older SDK would build but is not MIT.
  The source lists are the SDK's own, so an SDK update is a list check, not a rewrite. No warm-up block
  in the plugin: a mutant without it still matched, because the instruments have no parameter ramp —
  so it was dead code claiming a job; the reference keeps Solaris's warm-up and would catch a ramp.

- **2026-10-09 — the piano roll's Steps mode zooms to fit.** A sixteenth at the Notes zoom is 12 px —
  a cell nobody hits. Steps fits the pattern to the window (64–160 px a beat), eased, and Notes keeps
  its own zoom; Ctrl+wheel does nothing in Steps. A melodic pattern's Steps rows are the pitches it
  uses plus middle C (a kit's are its pads).

- **2026-10-09 — the brief is built without a discussion round**, on the user's word. Its open
  choices were taken as written in R-AUTO/R-WIN/R-ROLL/R-VST/R-EDM: a binding is a formula (a link is a
  formula naming an address); automations are ids `au_n` (the user's `=automation1` is `=au_1`); windows
  float INSIDE the song view as FL Studio's do; our plugins come before hosting; a sidechain key may
  come from an earlier strip on the same mixer.

- **2026-10-08 — the fader law is gain ∝ position², +6 dB at the top** (0 dB at 70 %, −24 dB at
  a quarter): the usual console taper, so the useful range takes most of the travel. A value set
  above +6 from a shell sits at the top.
- **2026-10-08 — a fold group starts open** (R-MIX-12 amended): a new song's few strips must not
  hide behind a click; the fold is for many one-shots, and it is the view's, like zoom.
- **2026-10-08 — cosmo's `SliderRow` grew an opt-in formatter**, rather than Solaris forking a
  slider: one more hook on the shared widget, cosmo's rows unchanged (its tests pass).

- **2026-10-08 — a strip's default colour comes from its id, not its place** (R-UI-7): by place,
  deleting one strip recoloured every later one's clips in one frame; and the mixer (U3) must agree
  with the lanes, so the service resolves it.
- **2026-10-08 — the browser's tabs are Samples · Instruments · Song** (R-BROWSE-1 amended): named
  for what is in them. Presets join the Instruments tab when a preset store exists.
- **2026-10-08 — an instrument drop is `clip add --instrument`**, not `strip add` then `clip add`:
  R-BROWSE-3 says every drop is one command, and two lines can half-land.

- **2026-10-08 — the accent is `#159387`, not `#5AEDDE`** (R-UI-2 amended): the hue-rotation recipe
  keeps HSL lightness, and teal at cosmo's lightness is three times as luminous — white on it is
  1.4:1. Matched to cosmo blue's luminance instead (white on it 3.8:1).

- **2026-10-08 — `render --out` is the MASTER BUS** (after its rack and gain), not "whatever reaches
  the Main port": a strip routed straight to a port (a headphone cue) is not part of the mixdown.
  `--ports` writes what each port receives.
- **2026-10-08 — a new clip with no `--lane` gets a new lane** (audio and notes alike), the CLI form
  of "dropped into empty space" (R-BROWSE-3). `--lane` puts it on an existing one.
- **2026-10-08 — a new source strip feeds the first bus on a LATER mixer** (that is "Main" in a new
  song); with none, the master. No header field names the default — renaming Main keeps it working.
- **2026-10-08 — Solaris has its own small `Json`**, the same shape as Interstellar's: that one lives
  in `interstellar_core`, which hosts all of Cosmo; a shared utility library is an Interstellar
  refactor, out of a Solaris task's scope.

- **2026-10-08 — the engine warms every device with a block of silence.** The DSP library smooths
  each parameter write over a block (`SignalProcessor`), so a freshly built device ramps from its
  default to the project's value over the first 128 samples of every render. Warming finishes the
  ramp before time zero. The alternative — a "snap" API in the library — would have touched every
  `SignalProcessor`; this touches none.
- **2026-10-08 — a muted strip sends nothing, pre-fader sends included.** Simplest rule a user can
  predict; revisit if a cue-mix workflow needs pre-fader sends to survive mute.

- **2026-10-08 — the open questions of the discussion, closed with the recommended defaults** when
  the user said "implement": one clip → one strip (Q-MIX-1); dragging in Arrange-by-Channel
  re-routes (Q-MIX-2); the mixer docks under the timeline (Q-MIX-3); a sample file gets its own
  strip (Q-MIX-4, the user's); routing is forward-only (Q-MIX-5); a new strip feeds "Main" on Mixer 2
  (Q-MIX-6); PulseAudio API first, Solaris's own drift correction (Q-DEV-1 — this machine runs real
  PulseAudio, not PipeWire, so PipeWire's adaptive followers cannot be relied on); versions are
  Interstellar's R-VER (§3); accent teal `#5AEDDE` (Q-LOOK-1); the touch brief is retired. Each is
  one line to change if the user disagrees.
- **2026-10-08 — parameters in engineering units, not 0..1** (R-DSP-3, changes SR-PARAM-2).
- **2026-10-08 — media by relative path, content hash deferred** (R-FMT-3, changes SR-FMT-3).
