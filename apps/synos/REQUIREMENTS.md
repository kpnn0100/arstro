# synos — requirements (intent tier)

*(Named arstro-shell until 2026-12-28; R-SYNOS-11 gives the names. Text quoted from the founder and
the* Withdrawn *section keep the names of their day.)*

What was asked for, why, and what happened to it. Normative: *shall / must / may not*. Ids are
stable, never renumbered, never reused. What the code does today is in
[`docs/requirements.md`](docs/requirements.md) (`DR-` entries); status is in
[`docs/PROGRESS.md`](docs/PROGRESS.md) and nowhere else.

**The brief, in the founder's words (2026-11-27):**

> "I want to make touch screen UI for linux that will be set as default UI replicate from android UI
> using Artboard … i'm building whole new stack for arstro application, like i'm making package pack
> similar to android so my orange pi/raspberry pi/computer and all other linux device or later
> windows can have touch screen launcher, setting app, application on that stack, and application is
> touch friendly too, performance is still needed" · "gesture too" · "only arstro app, target is
> 5 inch to 10 inch, this will replace gnome/plasma version" · "the UI need to be clean, minimalism"
> · "the UI must be full of clean animation"

---

## R-SCOPE — What this is, and what it replaces

- **R-SCOPE-1** The touch stack is a shell that **owns the screen**, an **SDK** that Arstro apps are
  written against, a **package format**, and the **apps**. It is not a theme for another desktop.
  **It replaces the GNOME/Plasma `android-shell`** (`apps/launcher/android-shell`, plan
  `apps/launcher/docs/android-theme-plan.md`), whose requirement to be a guest on two desktops is
  withdrawn — see *Withdrawn* at the end.
- **R-SCOPE-2** Only Arstro apps run on it. The shell is therefore **not** a Wayland or X11
  compositor and must not grow into one: an app speaks the app protocol (R-APP) or it does not run.
  *Why:* this is what removes wlroots, libinput, GTK and a display server from a small board, and
  what lets the same shell run on Windows later.
- **R-SCOPE-3** Target screens are **5 to 10 inches**, landscape or portrait, from 800×480 upward.
  Every surface must be usable at 480 dp on the short side.
- **R-SCOPE-4** Target machines are Orange Pi / Raspberry Pi class boards, any Linux computer, and
  later Windows. Nothing above the two platform seams (R-HOST-2, R-APP-6) may name a platform.

## R-CORE — The service is the product

- **R-CORE-1** One `ShellService`: commands in, a plain-data `Model` and an `Event` stream out. It
  decides everything a second front end would otherwise decide again — which task is in front,
  what a gesture means, when a task is paused, whether a setting is legal. It draws nothing, opens
  no file and starts no process; when a process must start it says so with an event.
- **R-CORE-2** One text grammar, generated from one table, for every command. **An input the
  service does not understand is rejected by name** — never accepted quietly — and the rejection
  is both an `error` event and `lastError` in the model. A `set` line with several pairs applies
  all of them or none.
- **R-CORE-3** Every change is observable as an event line whose shape is an interface: fields are
  added at the end, never reordered or renamed.
- **R-CORE-4** `synos-cc api [--json]` prints the API document from the same tables the
  parser uses; `docs/API.md` and `docs/api.json` are committed and a test fails when they drift.
- **R-CORE-5** The whole shell is drivable with no display: `synos-cc run` (service only),
  `synos-shell --headless --script` (the real host, real app processes, PNG frames), and a control
  socket on a running shell that takes the same lines.
- **R-CORE-6** A stable state dump: two dumps of the same state are identical. It leaves out only
  what is a property of *when* it was taken — the revision counter and a gesture in flight.

## R-GEST — System gestures

- **R-GEST-1** Gestures are decided in the service, in dp, from thresholds that are named once and
  published in the API document.
- **R-GEST-2** A press in an edge zone is only a *candidate*: it is still delivered to the app.
  The system **claims** the touch only after it has travelled past the slop in the gesture's own
  direction, with that direction dominant; the app is then sent a cancel. A tap on the edge, and a
  sideways drag along the bottom edge, stay the app's. **AMENDED (R-SYNOS-6, 2026-12-28):** except where a touch can only
  mean the system: the bottom bar in Live mode (R-LIVE-2) and the lock screen (R-LOCK-2) are claimed at
  the press, and under a dialog no edge is a gesture (R-DIALOG-2).
- **R-GEST-3** **Bottom edge, up:** a fast flick goes Home; a drag that is held and released goes
  to Recents; a drag past 45% of the height goes Home at any speed; a short nudge is cancelled.
  From Home it opens Recents; from Recents it goes Home. **AMENDED (R-SYNOS-6, 2026-12-28):** not inside an app in Live
  mode, where only the hold of R-LIVE-2 leaves.
- **R-GEST-4** **Side edge, inward, inside an app:** Back. The app is offered Back first; if it
  does not use it the shell goes Home. On Home the side edges are not a gesture. **AMENDED (R-SYNOS-6, 2026-12-28):** in
  Live mode an app that does not use Back stays in front, and the hint of R-LIVE-2 is shown.
- **R-GEST-5** **Top edge, down:** the shade. With the shade open, a drag up from the bottom of the
  screen closes it, and nothing under it can be reached or claimed. **AMENDED (R-SYNOS-6, 2026-12-28):** the shade ends
  where its content ends (R-SHADE-1), so a drag up from its own lower end closes it too, and so does a
  tap beside it.
- **R-GEST-6** While a gesture is in flight the model carries its live travel, its progress and
  **what releasing now would do**, so a view can show the outcome before the finger lifts.
- **R-GEST-7** An app that asks for it gets the first TWO fingers as they are (`App::finger`), and makes of them what
  it needs; the system's own gestures, Home and the panels stay one finger's. (2026-12-30, for Solaris: a timeline
  needs scrolling and a zoom.) *(Open: more than two; pinch and rotate as Artboard gestures.)*

## R-NAV — Tasks, recents, lifecycle

- **R-NAV-1** Launching an app that is already running brings its task to the front; it does not
  start a second one.
- **R-NAV-2** A task is **running** only while it is the focused task and the screen is showing
  it; otherwise it is **paused** and must stop drawing. Its last frame is kept and is what recents
  and transitions show. **AMENDED (R-SYNOS-6, 2026-12-28):** the lock screen pauses it too.
- **R-NAV-3** Recents lists tasks most recently used first; a card can be tapped to the front or
  flicked up to close.
- **R-NAV-4** Back closes the shade first, then leaves recents, then is offered to the front app.
  **AMENDED (R-SYNOS-6, 2026-12-28):** an open dialog comes before all of them (Back is *not now*), and on the lock
  screen Back does nothing. **AMENDED (R-KEYB-6, 2026-12-28):** while the keyboard is up, and no shade lies
  over it, Back only takes the keyboard away, before a dialog and before the app.
- **R-NAV-5** An app that exits, hangs up, or cannot start is removed from recents; one that could
  not start says so in a notification.
- **R-NAV-7** (added 2026-12-29, the founder: *"the transistion is too weird, it run from the left to right if i
  just open that app recently"*) Opening an app from home always opens it out of its icon. Tasks slide past each
  other sideways only when the finger, or recents, moves between them.
- **R-NAV-8** (2027-01-01, the user: *"why i click solaris, the app freeze, it should go back to home"*) An app in front that
  does not answer for five seconds is left for Home, and a line says which one and what to do. It is not closed: it may
  come to itself, and its work may be unsaved. Opened while it still does not answer, it is left sooner. One that is
  busy (an export) is not taken for stuck. In Live mode nothing is left by itself.
- **R-NAV-6** *(open)* Under memory pressure the shell stops the least recently used paused task
  and restarts it from its saved state when it is brought back.

## R-ANIM — Motion

Bound by `arstro.rule.design` §1 and `arstro.rule.animation`. Restated only where the shell adds to
them.

- **R-ANIM-1** Nothing a user can see changes in one frame: a change of front, a setting, a
  notification arriving or leaving, the display scale, an icon appearing.
- **R-ANIM-2** A transition a finger can interrupt is a spring, re-aimed from where it is. While a
  gesture is in flight the finger **is** the animation: the value follows it exactly, with no
  easing; on release it carries on from that value.
- **R-ANIM-3** An app's window is a container that changes size; the app's picture inside it is
  only ever scaled uniformly and cropped. A card in the recents row always has the screen's
  proportions.
- **R-ANIM-4** A leaving card fades **while** it travels and is gone exactly when it arrives; it is
  never removed at partial opacity, and its opacity never changes by more than 0.06 in 8 ms.
- **R-ANIM-5** An app opens out of its icon and goes home into it.
- **R-ANIM-6** The reduce-motion setting is reachable by the user (the shade and Settings) and
  reaches every app.
- **R-ANIM-7** A transition must not cost a redraw of the surfaces it moves (see R-PERF-1).

## R-HOME · R-BAR · R-SHADE — The shell's own surfaces

- **R-HOME-1** Home is a clock, the date and the installed apps. Nothing else. **AMENDED (R-SYNOS-6, 2026-12-28):** and
  the three live cards of R-HOME-5.
- **R-HOME-2** The grid is whole cells, centred, with as many columns as the width allows; a
  resize re-flows it with every icon travelling to its new cell. **AMENDED (R-SYNOS-6, 2026-12-28):** not centred: the
  apps stand in the groups of R-HOME-6, from the left. What does not fit scrolls.
- **R-HOME-3** An app without artwork still looks deliberate: a tinted tile with its initial.
- **R-HOME-4** With nothing installed, Home says so and says how to install.
- **R-HOME-5** Three **live cards** stand beside the clock. *Audio:* the main output, sample rate,
  buffer, delay, drop-outs. *Video:* the source, its format, ready or recording and for how long.
  *Clock:* tempo, position, the beat as it falls, and play or stop. A service that is absent is said
  calmly on its card ("Not running"); one that runs and lacks its device gives its reason. The shell
  waits for no service and none costs it a frame. A tap on a card opens the app that shows it if it is
  installed (Patchbay, Camera), else that page of Settings.
- **R-HOME-6** Apps stand in three groups, **Sound**, **Picture** and **System**, by the manifest key
  `category` (R-PKG-1). A group with no app is not drawn.
- **R-HOME-7** Home is laid out for each of the three panels (1280×800, 1024×600, 800×480): what a small
  one cannot hold (a card's small line, the beat row) is left out whole, never cut or squeezed.
- **R-BAR-1** The status bar shows the time and what is switched on; an indicator makes room as it
  fades in, so its neighbours slide instead of jumping.
- **R-BAR-2** It also shows, only while true: **LIVE**; **AGENT** (R-AGENT-1); a red dot with the
  recording's length; the sample rate, buffer and delay; the tempo while the clock plays; and drop-outs,
  in the warning colour. A narrow screen drops the delay and the tempo first.
- **R-BAR-3** **The battery** (added 2026-12-29, the founder: *"show battery (using standard linux interface) on
  status bar"*). When the machine has one: its level as a picture and in per cent, a bolt while it charges, the
  warning colour when it is low. A machine with none shows nothing. The source is the kernel's
  `/sys/class/power_supply`; the battery of a mouse or a headset is not the machine's.
- **R-SHADE-1** The shade holds quick settings (Wi-Fi, Bluetooth, do not disturb, reduce motion),
  brightness and volume, and notifications, on one sheet, in one scrolling column. **AMENDED (R-SYNOS-6, 2026-12-28):** it
  is the **quick panel**: at most 600 dp wide, as high as its content; six tiles (Live mode and Lock are
  the two new ones); beside the volume, the name of the main output, which opens where it is chosen; in
  Live mode, one line saying how many notifications are held.
- **R-SHADE-2** A slider moves by how far the finger travels, never by where it landed, and
  follows the finger exactly; only a value set from outside glides.
- **R-SHADE-3** A notification fades in, the others slide into a gap, and one fades out — none
  appears or vanishes. With none, the sheet says "No notifications".
- **R-SHADE-4** The volume slider is the volume of the main output of `synos-audio` when that runs. A
  drag sends the newest value and skips the ones between; it never queues them. The volume remembered
  from the last session is not sent at start: something may already be playing.

## R-LIVE — Live mode

For a person on a stage: nothing on the screen may happen by accident, and nothing may interrupt.

- **R-LIVE-1** The shell owns Live mode (`live` in its model). It is switched in the quick panel or by
  command, every change is an event, and it is off when the shell starts.
- **R-LIVE-2** While it is on, an app is left only by **resting a finger on the bottom bar for 0.6 s**
  without moving away. The bar fills while the finger rests, and it is done at 0.6 s, not at the lift. A
  tap, a swipe, or a Back the app does not use stays in the app and shows "Live mode is on. Hold the
  bottom bar to leave."
- **R-LIVE-3** Notifications and toasts are held and delivered, in their order, when it ends. The
  shell's own words about Live mode are the exception. A dialog is not held: the app in front asked, and
  it waits for the answer.
- **R-LIVE-4** The status bar says LIVE for as long as it is on.
- **R-LIVE-5** The shell tells `synos-guard`, at once and again whenever the guard starts. With no guard
  Live mode works the same, without the machine's side.
- **R-LIVE-6** **An agent changes nothing in Live mode.** A line from an agent carries a mark of its own;
  a marked line that is not a query is refused by name with the reason `live`. That includes `live off`.
  The mark is the caller's word, not a defence against a hostile program: every program that can open
  the control socket is already the user.

## R-LOCK — The lock screen

- **R-LOCK-1** It covers everything: a large clock and the date. It is reached from the quick panel and by
  command; it closes the panel, and pauses the app in front.
- **R-LOCK-2** A swipe up or a tap opens it. The screen follows the finger, and the touch that opened it
  reaches nothing underneath. It keeps off accidental touches; it is not a password. *(open: a PIN.)*
- **R-LOCK-3** Only the system may lock or unlock: an app without the `system` permission has no way to.

## R-TOAST — A short message

- **R-TOAST-1** One line at the top for 3.2 s, one at a time; when another waits it goes sooner. It takes
  no touch. A warning or an error is marked at its left edge; the accent never is.
- **R-TOAST-2** Any app may show one **while it is in front**; from behind, an app posts a notification.
  Each app has at most one waiting: a newer one takes its place. Behind the lock screen toasts wait.

## R-PLUG — Something was connected (added 2026-12-29)

The founder: *"when audio/midi/video device is connected, show notification"*.

- **R-PLUG-1** A sound, MIDI or video device that is connected gives one notification with its name and kind; a
  device that shows itself in several ways gives one. It is shown as a short message too.
- **R-PLUG-2** What was there when the shell started is not news. Nor is a virtual device.
- **R-PLUG-3** A signal that arrives at the HDMI input, and a Bluetooth device that connects, are told the same way.
- **R-PLUG-4** The kernel's own lists are the source, so it works when the services do not run. In Live mode it is held
  like every notification.

## R-DIALOG — A question

- **R-DIALOG-1** The shell draws it, over the asking app: a title, a text and two buttons, or two to six
  choices and Cancel. The button that destroys something is red. **AMENDED (R-TEXT-7, 2026-12-28):** or
  one text field and two buttons.
- **R-DIALOG-2** It is modal: until it is answered nothing under it can be touched and no edge is a
  gesture. Back or a tap beside it means Cancel.
- **R-DIALOG-3** Any app may ask **while it is in front**, one question at a time, and is always
  answered: `ok`, `cancel`, the number of the choice, or `refused` if the question was not shown. An app
  that leaves the front has been answered `cancel`. **AMENDED (R-TEXT-7, 2026-12-28):** with `ok` a text
  question also returns the text, to the app that asked.
- **R-DIALOG-4** Only the person at the screen answers. An agent may not, in any mode, nor touch the
  screen while one is open.

## R-TEXT — Text input

Added 2026-12-28 (S2.4). One field on the whole device has the focus, or none.

- **R-TEXT-1** The kit has **one text field**, used by apps and by the shell's own dialog: caret,
  selection by drag, placeholder, a clear button, a longest length, and the kinds *plain*, *password*
  (dots), *number*, *email* and *url*. Text wider than the field scrolls so the caret is always seen.
- **R-TEXT-2** The app owns the text of its field. It tells the shell that a field has the focus, with its
  kind, the word for its enter key and its rectangle; the shell tells the app what was typed. An app that
  is not in front, or that lies under a dialog, cannot take the focus. The shell can take it away.
- **R-TEXT-3** Text is UTF-8 from end to end. The caret moves over a whole letter **with** the combining
  marks that follow it, and backspace removes the same; a field never holds half a character, a control
  character or a line break. A character its kind cannot hold (a letter in a number, a space in an
  address) is not taken.
- **R-TEXT-4** **What is typed into a password field is told to nobody but that field.** No event, model
  line, error or dump carries it, only its length; an app's SDK does not even send it to the shell.
- **R-TEXT-5** Every change is an event: `text.focus`, `text.blur`, `text.changed`. The model says which task
  or dialog has the focus, its kind and its length.
- **R-TEXT-6** **A hardware keyboard feeds the same path** as the keys on the screen. While one is being typed on the
  keyboard on the screen stays away, until the screen is touched again.
- **R-TEXT-7** A shell dialog can ask for a text (`style=text`), for example a Wi-Fi password. Enter is OK. Its
  answer goes to the app that asked; for a password the event says only how long it is.
- **R-TEXT-8** An agent may type into an app's field, not into a shell dialog (R-DIALOG-4), and in Live mode
  into neither (R-LIVE-6).
- **R-TEXT-10** (added 2026-12-29) A field may be a **terminal**: it holds no text, and is told letters and **every named
  key** (arrows, Tab, Esc, Ctrl and Alt with a letter), which it answers itself. A shell dialog may not be one. Keys of the
  system (home, recents, shade) stay the system's. R-TEXT-4 holds for it: what is typed is told to nobody else.
- **R-TEXT-9** *(open)* Copy and paste; selecting a word; input methods for scripts that compose (Chinese,
  Japanese, Korean); right-to-left text.

## R-KEYB — The keyboard on the screen

Added 2026-12-28 (S2.4). The look is the accepted page's (`docs/synos/design.html`): four rows, keys 48 dp
high (42 on a screen of 520 dp or less) and at most 84 dp wide, on a sheet that rises from below.

- **R-KEYB-1** The shell draws it and decides everything about it; an app can neither draw nor read it. It comes when a
  field takes the focus and goes when the field loses it.
- **R-KEYB-2** Its layers: letters, two of symbols, and a number pad for a number field. It has shift (once, or
  locked by a second quick tap), space, backspace, a hide key, and an enter key that says what the
  field asked for: Done, Next, Search or Go. An address field gets the characters addresses need.
  (The page's drawing has no layer, layout or hide key; they stand in its bottom row.)
- **R-KEYB-3** Every key answers in the frame the finger lands, and a letter also shows above the finger. A letter is
  typed at the lift, so the finger may slide to the right one first; there is no dead gap between keys.
  Backspace works at the press and repeats, faster the longer it is held, up to a limit.
- **R-KEYB-4** **A layout is data**: rows of keys and, for a key, its other letters. Holding a key opens them and sliding
  chooses. English and **Vietnamese** ship; in Vietnamese each row is a letter's shape and each column a tone.
  The choice is a setting and survives a restart.
- **R-KEYB-5** It fits and can be used at 1280×800, 1024×600, 800×480 and portrait 480×800. What a narrow
  screen cannot hold is left out whole, never squeezed.
- **R-KEYB-6** It leaves on Back, on its hide key, when the front changes, when the bottom-edge gesture begins, on the lock
  screen, and when the field loses the focus. After Back or the hide key the field keeps the focus; a tap on it brings the
  keyboard again. In Live mode it works the same.
- **R-KEYB-7** **It never covers the field being typed in.** The app is told how much of its screen is covered and the kit's
  scroller brings the field into what is left, by itself; a dialog moves up above the keyboard, though its keys lie over
  the dialog's shade.
- **R-KEYB-8** It moves as one picture: it rises slowing down and leaves speeding up, fading while it moves; a change of
  mind on the way goes on from where it is. Layers and labels dissolve into each other.
- **R-KEYB-9** All of it can be driven and asserted without a finger: show, hide, a key by name, a text, a layout; its state,
  layer and layout are model keys, and `keyboard.shown` / `keyboard.hidden` are events.
- **R-KEYB-11** **It is laid out as any keyboard is.** (Added 2027-01-01; the founder: *"synos keyboard is missing comma and layout is weird fix
  it"*. AMENDS the accepted page's rows, which filled the sheet each by itself and had `-` and `_` beside the space bar.) Every key that writes
  has one width, so the rows line up: the second row stands half a key in, and the keys at the ends of the third and fourth take the
  rest. The **comma stands left of the space bar and the full stop right of it**, on the letters and on both layers of symbols. A web
  address has `/`, a space bar and `.com` there, because the same field takes words to search for; a mail address has `@` and `.com`.
- **R-KEYB-10** *(open)* Two fingers at once (typing with overlapping presses) waits on R-GEST-7. Word suggestions, a
  one-handed or split keyboard, key sounds: not asked for.

## R-AGENT — Agents at work

- **R-AGENT-1** The model counts the agents attached to the device (`agent`), and the status bar shows
  AGENT while there is one. An agent that goes away without saying so stops being counted.

## R-SVCLINK — The shell and the services

- **R-SVCLINK-1** The shell is a client of `synos-audio`, `-video`, `-clock`, `-guard` and `-net` over their own
  sockets, and reads only the contract keys (`docs/DEVELOPING.md`). Each may be absent, start later or
  restart; what a stopped service last said is not shown any more.
- **R-SVCLINK-2** What the shell sends a service is an event of its own service first, so a test sees it
  with no socket. A service's refusal is shown as a toast.
- **R-SVCLINK-3** The shell answers on its socket the words every service does: `ping`, `version`,
  `api [--json]`, `state [--full]`, `get <key>`, `watch`.

## R-APP — What an app is, and how it reaches the screen

- **R-APP-1** An app is a separate process. It never opens a window, reads an input device, or
  knows what draws it.
- **R-APP-2** An app draws into a shared pixel buffer and commits; the shell copies it and answers
  when the frame is on screen. The buffer has one owner at a time, and an app cannot draw faster
  than the screen shows.
- **R-APP-3** The shell tells an app its size in pixels, its density, the insets the shell draws
  over, the accent and reduced motion — first, and again whenever any of them changes.
- **R-APP-4** Only a process the shell started for a task may attach to that task.
- **R-APP-5** An app with the `system` permission may send service commands and hears the event
  stream; no other app may. **AMENDED (R-SYNOS-6, 2026-12-28):** any app may ask for a toast or a dialog (R-TOAST-2,
  R-DIALOG-3), through two messages of their own and never as a command line, and hears two things: the
  answer to its own dialog, and which page it was opened at. **AMENDED (R-TEXT-2, 2026-12-28):** any app may
  also say that one of its text fields has the focus, and then hears what is typed into it.
- **R-APP-6** The transport (a local socket, shared memory, descriptor passing) is one file. A
  Windows port replaces that file and nothing above it.

## R-SDK — Writing an app

- **R-SDK-1** An app is an Artboard `Segment` tree and five moments: create, layout, back, paused,
  resumed. `arstro::app::run` does everything else.
- **R-SDK-2** Every size an app sees is dp.
- **R-SDK-3** An idle app draws nothing: it is drawn on input, for a short tail after, when it
  asks, or continuously while it says an animation is running.
- **R-SDK-4** The shell's tokens, typeface, icons and touch controls are one kit shared by the
  shell and every app, so an app cannot look like a guest.
- **R-SDK-7** (added 2026-12-29, the founder: *"all app … when scroll, need to have velocity so i put my finger away,
  the scroll will continue a little bit"*) **Everything that scrolls runs on after the finger has left**, with the finger's
  speed, and slows down to a stop. A finger that rested before it left starts nothing; a touch stops it, and that touch is not a
  tap. It holds at any depth in the tree, and is the same at every frame rate. Everything uses the kit's one implementation.
- **R-SDK-5** *(open)* An app started without a shell opens its own window, for development.
- **R-SDK-6** (added 2026-12-28) An app may be woken on a beat it names, or when a descriptor it names can be read,
  **and nothing is drawn for that**: it asks for a frame only when what it shows has changed. While it is not in front it
  is woken at most once a second.

## R-PKG — Packages

- **R-PKG-1** A bundle is a directory with `manifest.synos` — `key = value` lines: `id`, `name`,
  `exec` required; `version`, `icon`, `accent`, `permissions` optional. An unknown key is an error.
  **AMENDED (R-SYNOS-6, 2026-12-28):** also `category`, optional: `sound`, `picture` or `system` (R-HOME-6). Another word
  counts as `system`, so an app made for a later shell still installs.
- **R-PKG-2** The shell lists the bundles under the per-user directory, then the system one; the
  first wins. `$SYNOS_APPS` overrides both. **AMENDED (R-SYNOS-12, 2026-12-28):** the system
  directories are two, in this order: the one installed beside the shell, then `/opt/synos/apps`.
- **R-PKG-3** A package (`.synos`) is a gzip-compressed tar of a bundle. `synos-pm` packs,
  installs, removes, lists and inspects.
- **R-PKG-4** An install is all-or-nothing: unpacked beside its destination, checked, moved into
  place with one rename.
- **R-PKG-5** A manifest may not point the program or the icon outside its bundle.
- **R-PKG-6** *(open)* Packages are signed and the shell refuses an unsigned one outside
  developer mode; apps are confined (bubblewrap on Linux).

## R-UI — Look

- **R-UI-1** Colour, typeface and the motion vocabulary are the family's, **aliased** from cosmo's
  token namespaces, never copied. What a touch screen changes is metrics: an 8 dp grid, a 48 dp
  minimum touch target, larger type, larger radii.
- **R-UI-2** One accent. It appears at rest only where something is on, and as one faint bloom on
  the wallpaper.
- **R-UI-3** Every tappable answers in the frame the finger lands, with an eased press.
- **R-UI-4** The typeface is compiled into every binary; no font file or font database is needed
  on the device.

## R-HOST — The front end that owns the screen

- **R-HOST-1** The host is a client of the service like any other.
- **R-HOST-2** SDL3 is the only thing that knows the platform's window, GPU and input.
- **R-HOST-3** Density: the display's own, times the user's `scale` setting. With no DPI to read,
  the short side of the screen is at most 540 dp. **AMENDED (R-SYNOS-6, 2026-12-28):** a screen whose short side is 800
  pixels or less is shown at one pixel to the dp, because the accepted design is drawn for those panels
  that way; a larger one keeps the rule above.
- **R-HOST-4** Settings persist across restarts; a write is never half a file.
- **R-HOST-5** Scripted fingers (`tap`, `swipe`) enter where real ones do.
- **R-HOST-6** `scene` exposes the live eased values, so a test can tell a tween from a snap.
- **R-HOST-7** Headless frames are composited by the same scene, views and poses as a screen's.
- **R-HOST-8** A mouse stands in for one finger.
- **R-HOST-9** **The shell covers the display it is told** (added 2026-12-28, the founder: *"a setting to
  make it run at full screen mode on boot to take up a specify display"*). The setting `display` is
  `auto` (the first), a number (0 is the first) or a display's name; the shell moves to it at once
  and starts there next time; `--display N` wins for that run. A display that is not there falls
  back to the first, said on stderr, and the shell returns to the named one when it is plugged in.
  The shell tells what displays it found in `displays` (`index:name widthxheight|…`), which can be
  read like a setting and cannot be set.
- **R-HOST-10** **synos can start by itself when its user logs in** (same date, same words). The
  setting `autostart` writes or removes the desktop's own start-at-login entry in the user's folder
  (`$XDG_CONFIG_HOME/autostart/synos.desktop`), running `synos-session` (full screen). It needs no
  root and acts only when the setting changes: a shell that merely starts writes nothing. On a board
  with no desktop the same wish is `synos-setup kiosk` (R-PKGS), which the setting does not replace.
- **R-HOST-11** **No mouse pointer on the full screen** (added 2026-12-29, the founder: *"hide the mouse
  when in synos"*). A mouse still works as one finger (R-HOST-8). In a window the pointer stays: there it
  belongs to the desktop.

## R-PERF — Performance

- **R-PERF-1** The shell's surfaces are drawn into textures only when they change; every frame the
  GPU composites textures at the scene's poses. A full-screen transition draws nothing with the CPU.
- **R-PERF-2** A hidden surface is not redrawn.
- **R-PERF-3** *(open)* 60 fps on a Raspberry Pi 4 at its panel's native size, **measured on the
  board**. Until that measurement exists this is a goal, not a claim.
- **R-PERF-4** *(open)* The shell presents only when something changed.
- **R-PERF-5** *(open)* An app's own drawing is on the GPU (an Artboard GLES render target).

## R-SET — Settings

- **R-SET-1** Every setting has a type, a default and, for a number, a range; all are in the API
  document. An illegal value is rejected and nothing changes. A setting may also be one of a few named
  choices, which are in the document too (R-KEYB-4).
- **R-SET-2** The Settings app is an ordinary app with the `system` permission. It follows a change
  made elsewhere and never fights a control the finger is holding.
- **R-SET-3** *(open)* Brightness, volume, Wi-Fi and Bluetooth drive the hardware (backlight,
  PipeWire, NetworkManager, BlueZ) behind one interface. Today brightness is a dim drawn over the
  screen and the others are stored and shown only — and Settings says so.

## R-SYNOS — The stack becomes synos, a multimedia stack — 📝 PROPOSED (2026-12-28), nothing built

The founder, 2026-12-28: *"a software stack for linux that like android but focus on multi media for
touch screen · the name is synos by arstro · audio device manager, audio processing · video encoding,
decoding, video capturing · music live performance, graphic live performance · design UI UX for me a
launcher, setting, all basic component … that still follow base of linux for embedded device like
orange pi · also design the layers for me to review · the goal is real time, high speed"*.

- **R-SYNOS-1** The proposal is one working page, [`docs/synos/design.html`](docs/synos/design.html)
  (served locally; `?do=open:settings,page:video` opens it in a given state): the seven layers with
  the three fast paths, a working mock of the launcher, quick panel, recents, lock, keyboard,
  Settings, Patchbay, Capture, Monitor and Visuals at 1280×800, 1024×600 and 800×480, the component
  kit, the real-time budgets and thread table, and the nine decisions the founder is asked to make.
- **R-SYNOS-2** **Nothing in it is in force until the founder chooses.** Each accepted part gets its
  own `R-` entries before any code. Where the page departs from a requirement above, that
  requirement still stands until then: the three live cards on Home depart from **R-HOME-1**; running
  other Linux programs would depart from **R-SCOPE-2** (the page recommends keeping R-SCOPE-2).
- **R-SYNOS-3** Every time and load figure on the page is a target or an example, never a
  measurement (R-PERF-3 still governs: a number is a claim only once measured on the board).

- **R-SYNOS-4** *(proposed, 2026-12-28 — the founder: "make sure it have mcp server built in as if there
  will be agent doing it all")* The page proposes **synos-mcp**: one MCP server for the whole device,
  holding no behaviour, every tool call being the same command line a surface sends; tools for the
  API, running lines, the model, events, the screen and a camera frame as images, and measurements;
  on the device always, over the network only after pairing, asking on screen before a destructive
  action, read-only in Live mode by default, and an AGENT mark in the status bar. The console under
  the mock runs that grammar against the mock (an unknown key is refused by name). This is
  `arstro.rule` §5's MCP front end, which this unit owes at rung 4 and does not have yet.
- **R-SYNOS-5** *(proposed, 2026-12-28 — the founder: "learn from … OrangePi5PlusController, there are
  encoder and decoder for raw … propose me camera app on the same page" and "camera app should have
  lut and basic correction too")* The page proposes **Camera**, replacing the first version's
  "Capture": Photo / Video / Raw from camera, HDMI in, USB or a test pattern; a Look tab (a LUT and
  exposure, white balance, contrast, saturation; on the viewfinder only or recorded in; a raw is
  never changed, its look is saved beside it); a gallery of takes with their versions and jobs. It
  adopts from that project the `.arh` raw container, the zero-copy capture into the hardware coders
  with their known traps, one capture with many branches, the write buffer, the byte-for-byte
  checked FFV1 copy before a raw is deleted, the GPU-or-processor choice, the helper process and the
  disk guards. (**AMENDED (the founder: "i remember to move to magicyuv as default for faster encoding
  and decoding, why in the demo it still ffv1", 2026-12-28):** the first version was written from a
  local checkout of that project 38+ commits behind its remote and showed FFV1 as the lossless copy.
  Read again at its `origin/main` (dbacf8b, server 2.8.0): the lossless copy is **MagicYUV by
  default**, made while recording, FFV1 the alternative; and the page takes the on-set monitoring
  that version has (frame guides, false colour, histogram, tally, focus loupe, a LUT for log footage)
  and lists what is not drawn yet (zebras, waveform, timecode, slate, markers, GPIO).) The page's decision 2 changed accordingly (GStreamer with the Rockchip elements plus
  FFmpeg, as proven there).

- **R-SYNOS-6** **ACCEPTED (2026-12-28).** The founder: *"implement it, right now it don't have user
  app solaris pulsar, drum .... i will add later, only core system component, make it like it will be
  a package to install so that i can install it on other computer easily"*. The page's eleven
  recommendations are taken as chosen, since the founder gave no other answer: PipeWire with a
  synos-audio manager; the controller's proven video pipeline; only synos apps (R-SCOPE-2 kept);
  a Debian-family base first; three live cards on Home (**R-HOME-1 is AMENDED by this**: Home is a
  clock, the date, the three live cards and the installed apps); the synos names; one accent plus
  three signal colours; no logo; one MCP server for the device; Camera with MagicYUV as its lossless
  copy.
- **R-SYNOS-7** **Scope of this build: the core system only.** The shell and its surfaces; the
  services synos-audio, synos-video, synos-clock, synos-control, synos-guard; `synos-cc` with its MCP
  server; the system apps Settings, Patchbay, Camera, Monitor and Clock. No user app (solaris,
  pulsar, drum factory, aether, cosmo, interstellar, Visuals) is part of it; Files and Terminal come
  after. Each unit writes its own `R-` entries in its own folder before its code.
- **R-SYNOS-8** **It installs as one package.** One command on the build machine makes a
  `synos_<version>_<arch>.deb` (and a tarball with `install.sh` for a machine without `dpkg`) holding
  every binary, the system apps, the systemd user units and a session entry; installing it on
  another computer needs nothing from this repository. Removing it leaves the machine as it was.
- **R-SYNOS-9** **Every service runs on any Linux machine** (the controller's ARC-08): only standard
  interfaces, and what a feature needs but the machine lacks switches that feature off **with a
  reason in the model**, never by failing the service. No service needs root at run time; what
  needs a privilege (real-time priority, cpusets, the governor) is granted once by the package and
  reported as missing when it is not there.
- **R-SYNOS-10** **One shape for every service** (`arstro.rule` §1, §5): a process with commands in,
  a model and events out, one text codec, a control socket `<runtime>/synos/<name>.sock`, a
  generated and drift-tested API document. `synos-cc` reaches all of them; so does the MCP server.

- **R-SYNOS-11** **One name everywhere** (R-SYNOS-6: "the synos names"; the table is in
  [`docs/DEVELOPING.md`](docs/DEVELOPING.md), *Units and conventions*). Programs, libraries, tests,
  bundle ids, the manifest file, the package extension, environment variables, and every directory
  and socket the stack makes are named synos. No old name is still accepted: nothing was ever
  shipped under one, and two spellings of a path are two places to look. C++ namespaces stay
  `arstro::`. A system app's program is `synos-app-<name>`, because `synos-<name>` is a service's
  (`synos-clock` is the tempo service, not the Clock app).
- **R-SYNOS-12** **An installed tree works from any prefix with no environment variable** (R-SYNOS-8).
  `synos-shell`, `synos-cc` and `synos-pm` find the system apps in `<prefix>/lib/synos/apps`, where
  `<prefix>` is worked out from where the running program itself is. An app of the same id in the
  per-user directory still wins. A program that ships with the stack is found beside the shell: an
  app the shell starts finds `synos-cc` and the others by name, whatever the prefix. `synos-pm`
  lists the system apps too, and never writes to a system directory unless told to with `--root`.
- **R-SYNOS-13** **Run time and settings directories.** Sockets are in `$SYNOS_RUNTIME_DIR`, else
  `$XDG_RUNTIME_DIR/synos`, else `/tmp/synos-<uid>`; the directory is private to the user, and one
  that belongs to somebody else is refused. A shell with a screen listens for control lines on
  `shell.sock` there without being asked (R-SYNOS-10); a second shell must not take the socket from
  one that is still answering. A headless run opens a control socket only when told to. Settings
  are in `$XDG_CONFIG_HOME/synos/shell.conf`, a user's own apps in `$XDG_DATA_HOME/synos/apps`.

- **R-SYNOS-14** **One log, never over 512 MB** (added 2026-12-29, the founder: *"make sure synos have log running
  (circular buffer) upto 512MB of log"*). In detail:
  **R-LOG-1** the shell, the session, every service and every app write into one log; the oldest goes when the limit is reached.
  **R-LOG-2** The limit holds for all of it together, whoever writes. **R-LOG-3** A line has its time, its source and its text, and is
  never mixed with another. **R-LOG-4** Writing may never stop or fail a program, also on a full disk. **R-LOG-5** It is read with
  `synos-cc log`. **R-LOG-6** Passwords, typed text and what a terminal shows are never in it.

## Open areas with no requirement written yet

Power (sleep, shutdown, battery) · rotation ·
keyboard and controller navigation · the Windows port · accessibility beyond reduced motion. Each
gets its `R-` entries **before** any code (`arstro.rule` §2).

---

## Withdrawn

<details>
<summary><b>The GNOME/Plasma Android theme (plan M0–M9) — ❌ WITHDRAWN (2026-11-27)</b></summary>

**Trigger.** The founder: *"this will replace gnome/plasma version"* and *"only arstro app"*.

**What was tried, so nobody tries it again.** A touch shell as a *guest*: a GTK3 + gtk-layer-shell
client on KWin (driven by a KWin script over D-Bus) and on GNOME (by a companion shell extension).
All ten milestones were coded; none past M0 was ever verified on a screen, because every level
above a unit test needed a nested compositor, a layer-shell library or a VM that the development
machine did not have. As a guest it also could not own system gestures — a client never sees a
touch that lands on another client's window — so every gesture went through a per-desktop bridge.

**What the withdrawal must not break.** The six Artboard primitives from its M0 (path clip, opacity
layers, motion tokens, shadows, touch velocity and long-press, kinetic scrolling) are in Artboard
and are used here. Its icon generator and icon sources were copied into `kit/`. The
`android-shell` directory still builds behind `ARSTRO_BUILD_ANDROID_SHELL`; removing it is a
separate decision for the founder.

**Requirements withdrawn.** Parity on GNOME and Plasma; layer-shell surfaces; the KWin script and
GNOME extension bridges; a freedesktop notification daemon; `.deb`/`.rpm` session packaging; the
Android 17 pixel metrics as the specification. **None of them is in force.**
</details>
