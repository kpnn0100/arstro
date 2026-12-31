# Settings — requirements (intent tier)

The settings of the machine, on one screen: bundle `synos.settings`, program `synos-app-settings`.
Normative: *shall / must / may not*. Ids are stable, never renumbered, never reused. R-SET-1…3 are in the
shell's [`../../REQUIREMENTS.md`](../../REQUIREMENTS.md) and stay in force; this file goes on at 4. What the
code does today: [`docs/requirements.md`](docs/requirements.md). Status: `../../docs/PROGRESS.md` (S2.1).

Serves R-SYNOS-6 (the accepted design), R-SYNOS-9 (a reason for what is missing), R-SYNOS-10 (one shape).

## The shape

- **R-SET-4** The layout, the wording and the motion are those of the Settings mock in
  [`../../docs/synos/design.html`](../../docs/synos/design.html): a rail with the ten pages **Audio, Video, Live and
  real time, MIDI and control, Display, Network, Storage, Apps, Agent, System** in that order, and the page beside it.
  The clock is a group of *MIDI and control*, as in the mock. The rail narrows with the screen; on a screen too
  narrow for both, it keeps its icons and gives its words away.
- **R-SET-5** `app.page` opens that page, whether the app starts with it or runs already. The pages answer to
  their own names and to the plain ones (`clock`, `performance`, `about`, …). An unknown name changes nothing and says so.

## Every row

- **R-SET-6** **The value shown is the service's**, never the finger's memory of it. Where a service tells what was
  asked from what is in force (audio's rate and buffer), both are to be read.
- **R-SET-7** A change is sent as one command line of the service's own grammar, the line a person could type.
- **R-SET-8** A row that was changed shows that it waits until the service confirms it. `ok` from a service that only
  means *asked* is not a confirmation. A refusal, a failure or silence is shown **in the row, in the service's own
  words**, and the row goes back to the service's value. Nothing fails silently.
- **R-SET-9** The legal values come from the running service's own `api --json` (or its lists), so a list here cannot drift.
- **R-SET-10** A row with nothing behind it is shown disabled **with the reason**. It is never a control that seems to work.
- **R-SET-11** A service that is not running leaves a calm page that says so. The page fills by itself when the service
  appears, and empties when it goes. No page fails because another service is absent.
- **R-SET-12** A value changed elsewhere is followed. A control the finger holds is not moved (R-SET-2).
- **R-SET-13** Nothing changes in one frame: pages, rows that come and go, words, highlights (`arstro.rule.animation`).

## What the pages must hold

- **R-SET-14** **Audio**: rate, buffer, the resulting delay, load, drop-outs with a mark to count from, main output and
  input, how each card is used, volume. Settings never makes a sound by itself.
- **R-SET-15** **Video**: source and its format, the coder, the lossless copy (which, when, whether the raw goes), the look.
- **R-SET-16** **Live and real time**: Live mode; the processor's speed; whether real time is granted, and if not **why and
  how to mend it**; the temperature; the doctor's report as a list; what the last switch to Live mode could not do.
- **R-SET-17** **MIDI and control**: ports, connections, who gets the clock, whose clock is taken; tempo, signature, source.
- **R-SET-18** **Agent**: how many agents are attached, what they may do in Live mode, what they did last, and how to connect one.
- **R-SET-19** **Display, Network, Storage, Apps, System** show what is known today and offer only what works.

## How it is built and proven

- **R-SET-20** What a page says is worked out by functions with no window, no socket and no clock: state in, rows out;
  a row and a new value in, a command line out. They are tested against recorded dumps of the real services.
- **R-SET-21** What the app shows can be read from outside without a picture: which page, which rows, their values, whether
  they wait or were refused, and where they are.

- **R-SET-22** A text (the device name, the folder of the takes) is typed in the shell's text dialog, with the keyboard. It
  is a change like any other: it waits, and a refusal is shown in its row.
- **R-SET-23** Settings looks at the services without drawing, and draws when the page says something else or something moves.

- **R-SET-24** Display has a group "Screen": which screen synos covers, chosen from what the shell
  tells (`displays`) and sent by the screen's name (`set display=`), with a line saying so when the
  chosen screen is not connected; and "Start when I log in" (`set autostart=`). (Added 2026-12-28,
  shell R-HOST-9, R-HOST-10.)
- **R-SET-25** (added 2026-12-29, the founder: *"setting app right now need full feature for connecting wifi, bluetooth"*) **Network**
  shows Wi-Fi and Bluetooth of `synos-net`: a switch for each, the networks with strength and lock, the paired and the found devices. A tap
  connects; a password is asked for with the keyboard, hidden; a hidden network can be joined; a pairing code is shown and confirmed. What is
  known can be forgotten. A refusal is shown in its row in the service's words. It looks again while the page is open, and not in Live mode.
- **R-SET-26** (added 2026-12-29, the founder: *"should have page for manage midi device, see all the value of control and see which note is
  press"*) **MIDI devices** lists every port with its connections. An opened one shows a keyboard with the notes that sound, and every controller that has
  moved with its name and value, as they change. It listens only while the page is open.
