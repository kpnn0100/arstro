# synos — progress ledger

**The only authority on status.** Read **NEXT** first; update this file in the same commit as the
work. Legend: `[ ]` not started · `[~]` in progress · `[x]` done and verified · `[!]` done but
UNVERIFIED (the note says exactly what is unverified and why).

Conformance rung (`arstro.rule` §5): **4** — generated API document, committed, drift-tested; a
control socket exists. Rung 5 (the equivalence test: one script through the headless service and
through a live window, dumps compared) is task T2.1.

## ► NEXT

**T1.1 — install the package on a real board with a real touch panel** (Orange Pi 5 first):
`packaging/docs/INSTALL.md`, then `synos-setup check`, a session on KMSDRM, a sound card under
PipeWire, a camera, MIDI hardware, and the measurements (frame times, wake-up jitter with real-time
priority granted, MagicYUV speed, the Rockchip coders). Milestone S (the core system and its package)
is BUILT and every item is `[!]`: proven headless on this x86 desktop and in clean containers, run on
no board, no touch panel, no real sound card or camera. An arm64 package has never been built.

**The Camera is full screen (2026-12-28, R-CAM-23 accepted as option A · Glass):** built and proven
headless at 800×480 and 1024×600; no finger, panel or camera has touched it. See S2.3.

**Open inside what is built** (each in its unit's requirements): nothing links a new app to the main
output (audio); no unit obeys `background.hold`, units have not adopted `arstro::rt` thread names
(guard); agent asks-on-screen and pairing (S1.6a); focus loupe (video);
OSC, controller mapping, Link (control, clock); app tiles are letters; the SDK cannot draw one frame
only; the idle headless shell used about a third of a core in one measurement; Files and
Visuals are not built; no user app is part of this.

Last updated: 2027-01-02 · 0.1.11: each input of an EVO 4 a mono input (R-AUDIO-25). 0.1.10: PipeWire without root, `synos-sound-engine` (R-AUDIO-24). 0.1.9: sound on a machine with PulseAudio (R-AUDIO-23). 0.1.8: a browser (R-WEB), and the keyboard laid out as any other, with its comma (R-KEYB-11). 0.1.7: an app in front that does not answer is left for Home (R-NAV-8). 0.1.6: the fast cores follow what is done — playing, filming, both — and one is always the screen's (R-GUARD-20 … 23). 0.1.5: a second finger reaches an app that asks (R-GEST-7), for Solaris, the first user app (`apps/solaris/synos`, installed with `synos-pm`, not part of the package). 0.1.4: a take is played in the Camera (raw, MagicYUV, FFV1, H.264, H.265) with its sound; an HDMI input that went silent is opened again. All uncommitted.

## Milestones

### S — synos, the core system (R-SYNOS-6…10) — IN PROGRESS, started 2026-12-28
Built by parallel agents, one unit each; conventions in `DEVELOPING.md` › *Units and conventions*.
- [x] S0.1 The stack moved to `apps/synos`, per-unit build hook; 5 suites green after the move
- [x] S0.2 The synos names: programs, libraries, bundles, `manifest.synos`, `.synos`, tests; run-time directories, and an installed tree that works from any prefix (R-SYNOS-11…13) — `synos_shell_relocate` and the five suites
- [x] S0.3 `svc/` — the shape every service shares (`synos_svc`: spec tables → codec, API document, control socket, client, settings file; 8 suites, also under address/undefined and thread sanitizers; guide `svc/README.md`)
- [!] S1.1 `clock/` + `control/` (R-CLOCK-1…15, R-CONTROL-1…13) — 10 suites. UNVERIFIED: a board, a real-time kernel, MIDI hardware, `rt_granted=true`. Not built: OSC, controller mapping, Ableton Link
- [!] S1.2 `audio/` (R-AUDIO-1…22) — 6 suites on the fake back end; the real back end only against a private PipeWire with null sinks (`audio/tests/private-pipewire.sh`). UNVERIFIED: any real sound card, a real session manager. OPEN: nothing links a new app to the main output
- [!] S1.3 `video/` (R-VIDEO, DR-VIDEO-1…22) — 8 suites; `.arh` reads the same both ways against the controller's `arh.py`. UNVERIFIED: Rockchip coders (command text only), real V4L2 streaming / HDMI in, real sound capture, GPIO, a board. Gaps in `video/REQUIREMENTS.md` (focus loupe, playing a take, Live mode holding jobs)
- [!] S1.4 `guard/` (R-GUARD-1…19) — 6 suites on fake trees. UNVERIFIED: a board, an RT kernel, a granted FIFO, a real governor write. OPEN: nobody obeys `background.hold`; units must adopt `arstro::rt` thread names; interrupt threads need a system unit
- [!] S1.5 Shell: Live mode, lock, home cards and groups, status indicators, quick panel, toast and dialog — built; 7 `synos_shell_*` suites green, every surface looked at headless at 1280×800, 1024×600 and 800×480. UNVERIFIED: no touch panel, no GPU window, no board; the guard side only against a stand-in; Settings does not act on `app.page` until S2.1
- [!] S1.6 `synos-cc` over every service, and its MCP server (R-MCP-1…16): services discovered, merged api/state/watch, eight tools, Live mode read-only, `--read-only`, rate limit, agent log — 4 suites. UNVERIFIED: a real MCP client session, ssh, the real audio/guard/control
- [ ] S1.6a Agent: ask on screen before delete/install/shut down; pairing for network access
- [!] S2.1 Settings: ten pages wired to audio, video, clock, control, guard and the shell (R-SET-4…23, DR-SET-1…11) — 9 `synos_settings_*` green, looked at headless at 1280x800 and 800x480; not run on a real screen or real back ends. Gap: the rail does not scroll to a page opened from outside
- [!] S2.2 Patchbay and Monitor — `synos.patchbay` (audio, video and MIDI matrix; pending, refused with the service's words, away; R-PATCH-1…14) and `synos.monitor` (sound, drop-outs, cores, clock, real time, threads, check; R-MON-1…14); 6 suites green headless on fake back ends. UNVERIFIED: real PipeWire, MIDI, camera choice, throttling, granted RT, a touch panel, a board. Open: synos-audio `ports` rows carry no node id; no per-node level meters; Monitor costs about 13 % of a core software-rendered
- [!] S2.3 Camera (`apps/camera`, `synos.camera`) — photo, video and raw, Settings / Look / Monitor and the gallery on `synos-video` (R-CAM-1…18, DR-CAM-1…19); `synos_camera_frame` waits for a starting source and gives the service's reason (DR-MCP-7); 8 suites, 2.2–2.7 ms a frame at 1280x800. FULL SCREEN since 2026-12-28 (R-CAM-23 option A Glass, R-CAM-24…28, DR-CAM-20…25): the live picture covers the screen, the controls float on it, a tap on the picture hides them, Look / Monitor / Settings / Gallery are see-through sheets, Raw shows the whole frame; drawn for 800×480 and 1024×600 with nothing to press under 56 dp; 1.4–1.7 ms a frame at 800×480, 1.5–2.2 at 1024×600 on the desktop. Open: R-CAM-19…22 (focus loupe, playing a take, choosing files by touch, remembered monitoring). UNVERIFIED: a real camera, a board, a touch panel. Gaps outside it: `synos-video` sends no event for `lut add` / `jobs hold` / a queued job; the SDK cannot draw a single frame (`invalidate()` starts 700 ms of drawing); the kit cannot draw BGRA memory; an app cannot hide the shell's clock strip and home bar, so they lie over the picture; the kit has no blur (the glass is a dark see-through fill instead); the shell's dialog buttons are 48 dp and a toast can cover the Camera's top strip
- [!] S2.4 On-screen keyboard and text input (R-TEXT, R-KEYB; also R-SDK-6, waking without drawing) — `synos_shell_keyboard`, `synos_shell_typing`; looked at headless at 1280×800, 1024×600, 800×480 and 480×800. UNVERIFIED: a finger on a panel, a real hardware keyboard. OPEN: two fingers at once, copy and paste, input methods for other scripts
- [!] S3.1 The package (R-PKGS-1…14, DR-PKGS-1…12): `packaging/build-package.sh` makes `synos_<version>_<arch>.deb` and a tarball with `install.sh` / `uninstall.sh`; user units, `synos.target`, session entries, `synos-session`, `synos-setup` — 4 `synos_package_*` suites; installed, run, updated, removed and purged in clean Ubuntu 22.04 / 24.04 and Debian 12 / 13 containers, also under systemd. UNVERIFIED: a real screen, a login screen, KMSDRM, tty1 autologin, governor / udev on hardware, arm64, a board

- [!] S2.5 `apps/terminal` (R-TERM-1…8) — the shells of Arstro Remote; 2 suites, looked at headless at 1280×800, 800×480, 480×800; the protocol also tried on a real remote. OPEN: copy and paste
- [!] S2.6 `apps/browser` (R-WEB-1…10) — Chromium without a window, got without root by `synos-browser-engine`; 2 suites with the real engine, looked at
  headless at 1280×800, 800×480, 480×800. UNVERIFIED: a finger on a panel, two fingers, video with sound, signing in. OPEN: R-WEB-11
- [!] S1.7 `net/` + Settings › Network (R-NET-1…10, R-SET-25) — 3 suites on a fake and on a private bus. UNVERIFIED: joining a real network, pairing a real device
- [!] S1.8 Log of 512 MB (R-SYNOS-14), battery (R-BAR-3), notifications of devices (R-PLUG-1…4), MIDI devices page (R-SET-26, R-CONTROL-14), momentum everywhere (R-SDK-7), launch from the icon (R-NAV-7) — suites green. UNVERIFIED: a real battery, a real plug, a real MIDI keyboard live

### T0 — the stack exists, end to end — DONE
- [x] T0.1 Service: model, 19 commands, 15 events, 10 settings, one text codec, rejection by name — `synos_shell_core` (138 checks)
- [x] T0.2 System gestures in the service: home / recents / back / shade, claim-after-slop — same suite
- [x] T0.3 API document generated and drift-tested — `synos_shell_api_doc`
- [x] T0.4 App protocol (socket + shared memory), SDK (`arstro::app::run`), kit (tokens, fonts, icons, touch controls)
- [x] T0.5 Scene: spring poses, finger-follows-exactly, icon launch/return, recents row, flick to close — `synos_shell_scene` (632 checks; it found the opacity pop recorded in the decisions log)
- [x] T0.6 Host: SDL3 GPU compositor + Cairo headless compositor, home, status bar, shade, app server, process spawn/reap, control socket, script runner
- [x] T0.7 Headless host with real app processes — `synos_shell_live`
- [x] T0.8 `synos-pm` pack / install / update / remove / list / info and its refusals — `synos_shell_pm`
- [x] T0.9 Apps: Clock (the example), Settings
- [x] T0.10 Looked at: home, shade, recents, launch and go-home mid-transition at 1920×1080, 1280×800, 800×480 and 480×800 (headless PNGs); run full-screen on a second desktop monitor with the GPU renderer and driven by mouse
- [!] T0.11 Touch hardware — **UNVERIFIED**: no touch panel on the development machine. SDL turns a touch into the mouse events the host handles, but no real finger has driven it.
- [!] T0.12 Small-board performance — **UNVERIFIED**: never run on a Pi-class board (→ T1.1).

### T1 — a device boots into it
- [ ] T1.1 Run on a board under KMSDRM with a touch panel; measure; record the numbers here ← **NEXT**
- [ ] T1.2 A session: autologin → `synos-shell` (systemd unit, no display manager); restart on crash
- [x] T1.3 Install rules: the programs, and the system apps into `<prefix>/lib/synos/apps` — done as S0.2
- [ ] T1.4 Present only when something changed (R-PERF-4)
- [ ] T1.5 Rotation and portrait panels that report landscape

### T2 — the platform apps need
- [ ] T2.1 The equivalence test (rung 5): one script headless and through a live window, dumps diffed
- [ ] T2.2 On-screen keyboard and text input — **requirements first**, none written yet
- [!] T2.3 Two fingers to apps (R-GEST-7, DR-GEST-8): proven with scripted fingers; no real panel. Open: Artboard multi-pointer input
- [ ] T2.4 Hardware back ends behind one interface: backlight, PipeWire volume, NetworkManager, BlueZ, battery (R-SET-3)
- [ ] T2.5 Standalone window for an app started without a shell (R-SDK-5)
- [ ] T2.6 Memory pressure: stop the least recently used paused task, restore from saved state (R-NAV-6)
- [ ] T2.7 Lock screen and power — requirements first
- [ ] T2.8 "Clear all" in recents; home pages when the apps do not fit one screen
- [ ] T2.9 The app's clock in a headless run: the shell steps a virtual clock but the SDK runs on real time and ignores `FrameDone.timeMs`, so a scripted `wait 300` is not 300 ms of the app's animation and an app's mid-transition frame is not at a known time. Drive the SDK's clock from `FrameDone.timeMs`.
- [ ] T2.10 An accent change reaches an app in one frame: `sdk/App.cpp` calls `palette::setAccent` on `Configure`. Settings eases it itself; the SDK should ease it for every app.
- [ ] T2.11 `kit::TouchScroll::render` ignores its own `opacity` (it only tests faded-out). Fading one directly would pop; today a parent is faded instead.
- [ ] T2.12 Reduced motion: Artboard collapses every tween to instant, but `arstro.rule.animation` asks for ~150 ms fades to remain. Never switched on in a run — look at it, then decide where the fade lives.
- [ ] T2.13 Settings: the top page's one-line summaries and the device name swap text in one frame when changed from outside; cross-fade them. Editing the device name waits on the keyboard (T2.2).

### T3 — speed and safety
- [ ] T3.1 Artboard GLES render target, so an app's own drawing is on the GPU (R-PERF-5) — an `arstro.artboard.implement` cycle
- [ ] T3.2 Damage rectangles in the app protocol; dma-buf instead of a copy
- [ ] T3.3 Package signing and app confinement (R-PKG-6)
- [ ] T3.4 The Windows port: `protocol/Channel` on a named pipe and file mapping; process start in `ShellHost`

### Artboard gaps found (each is an `arstro.artboard.implement` cycle, not a patch here)
- [ ] AB-7 A captured drag does not bubble to a scroll container, so a list of tappable rows in `ScrollView` cannot be scrolled by touching a row. Worked around by `kit::TouchScroll` keeping its content out of the child list. `Segment::dispatchGesture` is private and non-virtual, so the workaround cannot be a subclass of `ScrollView`.
- [ ] AB-8 `GestureRecognizer` has no cancel. A cancelled touch is fed as an Up far off screen.
- [ ] AB-9 `Segment::renderOverlay` is not virtual; a container that owns content outside the child list forwards the overlay pass by hand.
- [ ] AB-10 One pointer only: `RawPointer` has no pointer id.

## Decisions log (newest first)

- **2027-01-01 — PipeWire for one user, beside PulseAudio support (R-AUDIO-24).** With an EVO 4 the rate, the buffer and the connections are the point, and
  PulseAudio has none of them. Measured on the Orange Pi with the EVO 4: 48 kHz / 128 and / 256 without a drop-out on an idle machine, but 10 in
  about 6 s at 128 with four busy processes, WITHOUT real-time rights (they need root: `packaging` setup). Solaris' own ALSA driver beside it:
  0 drop-outs at 128 and 64. UNVERIFIED: a real restart of the machine, a voice through the microphone, Bluetooth sound.

- **2027-01-01 — synos-audio manages PulseAudio too (R-AUDIO-23).** The Orange Pi's Debian 12 has PulseAudio and no PipeWire, so the slider and Settings › Audio did
  nothing there. Changing the machine's sound server was left: Solaris and the desktop run on it, and it needs root. Two faults of the machine were
  found beside it and are in `packaging/docs/INSTALL.md`: its DisplayPort output stands still with periods of 44100 frames (24000 work), and
  PulseAudio gave the main output to the card found last, an HDMI socket with nothing in it. `synos-tone` and `arstro::audio::Stream` still need PipeWire.

- **2027-01-01 — the browser's engine is a headless Chromium on a pipe (R-WEB-1…3).** The shell stays no display server (R-SCOPE-2), nothing needs root,
  and the engine is renewed apart from synos, which a browser needs for safety. Looked at and left: WPE WebKit in Debian 12 is 2.38 (2022)
  and WebKitGTK draws only into GTK. The price: pictures come as JPEG and the engine draws in software; Mali's GL was tried and Chromium fell
  back to software each time. Measured on the Orange Pi on a long article: 23 pictures a second at 1920 pixels across, about 35 at 1440, which is the default.

- **2026-12-30 — a take is played by the service, into the page the live picture uses (R-VIDEO-23…27, R-CAM-29…32).** The app decodes nothing, so an agent
  can play and look too. A raw is read by its index; coded files go through ffmpeg in software. The hardware decoders are NOT used: a test of
  `hevc_rkmpp` on the Orange Pi crashed its kernel and restarted the machine. Do not try them again there without asking.
  UNVERIFIED: the sound by ear (the samples and their place are tested, the lead of 0.12 s is an estimate); a finger on a real panel.

- **2026-12-30 — an HDMI source that is silent for 3 s is opened again (R-VIDEO-11 amended).** On the Orange Pi the picture came for a
  minute, the link broke for a second, and synos said "no signal" for ever while the receiver had 3840x2160 locked: the Rockchip driver
  gives no frame after a break until the stream is started again.

- **2026-12-29 — a fling is told before the finger's Up (R-SDK-7, DR-SDK-5).** `TouchScroll` had momentum and a green test, and in
  every app the list still stopped with the finger: Artboard's recogniser says Up, Drop, Fling, and a `Segment` forgets its captured child at Up.
  The test's scroller was the root, so it never met this. Fixed in the kit's `TouchInput`; the test now has one inside a page inside a
  root. Artboard itself is unchanged: other apps rely on its order.
- **2026-12-29 — the Terminal has no shells of its own (R-TERM-1).** The founder wants them to go on in Arstro Remote, so the remote
  keeps them and the app is one more viewer. Without the remote there is no terminal, and the page says so.
- **2026-12-29 — one log of numbered files, not a daemon (R-SYNOS-14).** No process has to be alive for a line to be kept.

- **2026-12-28 — the Camera is full screen, option A · Glass (R-CAM-23 accepted; R-CAM-24…28;
  R-CAM-3, 4, 6, 8, 12, 16, 18 amended; DR-CAM-20…25).** The founder answered the proposal with
  "nice, implement it" and named no option, so the three recommendations on the page were taken:
  A · Glass; the picture fills the screen and Raw shows the whole frame; it replaces the old layout
  (no second one is kept). Departures from the drawn proposal, each in the DR entries: Settings and
  Gallery still open during a take, with the rows a take locks shown locked; a Marker button beside
  the record button while recording; a pill naming the look in force; Photo and Video share one
  fill / whole choice. The glass is a dark see-through fill (76 % and 88 %), not a blur — the kit
  has none, and the darker fill is what keeps the text readable over a bright picture. Proven by
  the 8 Camera / MCP suites (model 278 checks, view 291, live by touch at 800×480), nine deliberate
  breaks each caught, and frames looked at for both sizes. Not verified: a real panel, a finger, a
  camera, a board.

- **2026-12-28 — a chosen display and starting at login (R-HOST-9, R-HOST-10, R-SET-24).** The
  founder asked for "a setting to make it run at full screen mode on boot to take up a specify
  display". Two shell settings, `display` and `autostart`, and a row for each in Settings › Display.
  A display is remembered by NAME (a number also works). `autostart` is the desktop's own entry in
  the user's folder — no root; on a board the kiosk stays the way. UNVERIFIED: a real second screen,
  a real login, a Wayland desktop (no window may open on this desktop). Seen while testing:
  `synos_video_service` failed 2 runs of 4 at load 49 ("no event recording.started") and passed
  alone — a timing flake to look at, not touched here.
- **2026-12-28 — the package (S3.1) and the whole of milestone S built.** One version for all of synos in
  `apps/synos/VERSION` (raise it for each release: installing the same number again needs
  `--reinstall`). SDL3 is carried privately in `lib/synos/` when the build's copy is not the
  distribution's. `synos-session` waits for the shell instead of exec'ing it, so something stops the
  services it started; in kiosk mode the unit owns the services, so a shell crash does not end a
  recording. Removing the package deletes the group `synos`; an update keeps it. The kiosk adds its
  user to `input`, `video` and `render` (`input` can read every key press; the script says so).
  Whole-tree proof: a fresh Debug build, `ctest -R '^synos_'` 74/74 (2 skipped without a package);
  the Release build inside `build-package.sh` runs them again before packing.
- **2026-12-28 — Settings (S2.1) and video (S1.3).** Settings' build rules moved into
  `apps/settings/CMakeLists.txt` (it links `synos_svc` and registers its own tests). Rows with no back
  end are shown disabled with their reason, never as a working fake (Wi-Fi, Bluetooth, SSH, update,
  shut down, agent pairing). Noticed, not yet looked into: the headless shell used 32–34 % of a core
  while idle in Settings' measurement. Video: `frame <out>` is a query that writes only under the
  runtime folder; the raw is removed once its copy passed the check.
- **2026-12-28 — text input (S2.4).** An app owns its text and the shell owns the keyboard; typed text goes to
  the app by a callback and never as an event, so a password has no way into a log. The accepted page's
  keyboard has no layer, layout or hide key: they were put in its bottom row, and "-" and "_" are left
  out on a narrow screen. A letter is typed at the lift (the finger may still slide to the right one), backspace at the
  press. Vietnamese is typed by holding a letter: rows are its shapes, columns the tones (Telex is not built).
  Keys are the page's size, 42 dp high on a low screen, under the 48 dp of other controls.

- **2026-12-28 — the first wave of services (S1.1, S1.2, S1.4, S1.6), built by parallel agents.**
  `synos-cc api` is the merged document of every service; the shell's own is `synos-cc shell api`.
  What an agent may do in Live mode is decided by `readsOnly` in each service's API document; unknown
  means it changes something. Audio: `rate`/`quantum` are what was asked (`auto` by default), the
  values in force are `rate_now`/`quantum_now`. Keys that depend on when you look (`bar`, `beat`,
  the guard's measurements) are in `state --full`, not plain `state`. The guard finds a role by
  thread name `<role>[:<who>]` (`arstro::rt::promote`). `svc` gaps noted by three units, not yet
  closed: a service cannot declare its own program options; no kind for "changes state but leaves
  lastError"; no shared atomic state-file write.
- **2026-12-28 — the shell's surfaces of the accepted design (S1.5).** Small panels are one pixel to the
  dp (R-HOST-3 amended): the design was drawn that way, and the old rule showed 1280×800 as 864×540. The
  hold that leaves an app in Live mode completes on the clock, not on the lift, so the bar can show it.
  An agent's mark belongs to the **line** (`--origin agent`), so a reconnect cannot lose it; its *count*
  belongs to the connection, so a crash cannot leave AGENT lit. `shot` writes a file and is therefore not
  a query; in Live mode an agent may still take one to a new file in the runtime directory. An agent
  never answers a dialog. The services are read by asking `state --full` after their events and the beat
  is computed between answers, because no service sends an event for a beat. Left out against the page:
  level meters, DSP load and temperature in the bar (no contract key says the first two; Monitor shows
  heat), and line icons for apps (tiles stay the initial, or the app's own PNG). A dialog's quiet button
  is lighter than on the page, where it cannot be told from the card.

- **2026-12-28 — the synos names (S0.2).** Entries below this one keep the names of their day:
  arstro-shell is `synos-shell`, arstro-shell-cc is `synos-cc`, arstro-pm is `synos-pm`, and
  `apps/launcher/shell` is `apps/synos`. The two apps' programs are `synos-app-clock` and
  `synos-app-settings`, not `synos-clock`: that name is the tempo service's. Old settings
  (`~/.config/arstro/shell.conf`) and old bundles are not read or migrated: nothing was shipped.

- **2026-12-28 — the Camera proposal corrected to MagicYUV.** The founder's controller checkout on
  disk was stale; its remote makes MagicYUV the default lossless copy (74 fps encode / 200 fps decode
  at 4K 4:2:2, ~19 % bigger than FFV1). The page now follows `origin/main` and adds a Monitor tab.
  **When learning from another repository, read its remote's newest commit, not only the files on disk.**

- **2026-12-28 — the synos page gained the agent and the Camera.** Read the founder's
  `OrangePi5PlusController` (recorder/arh.py, capture.py, jobs.py, verify.py, gpu.py) and proposed
  Camera from it; the page's video recommendation changed from "FFmpeg only" to that project's
  proven GStreamer + Rockchip elements. Camera replaces "Capture". Driven headless: a raw take's job
  runs copy → check → raw removed with its events; `set audio.bufer=128` is refused by name and
  changes nothing; in Live mode the console is read-only; no script error; no text overflow at 800×480.

- **2026-12-28 — synos is proposed as a page, not as code.** The founder named the stack "synos by
  arstro" and asked for its UI/UX and layers to review on localhost. The page recommends: PipeWire as
  the audio graph with a synos-audio manager; FFmpeg libraries inside a synos-video service; only
  synos apps (R-SCOPE-2 kept); Armbian first; Orange Pi 5; three live cards on Home (would amend
  R-HOME-1); renaming arstro-shell/-pm to synos-*; one accent plus three signal colours; no logo
  until options are chosen on the brand page. The page's controls were driven in a headless browser
  at three sizes (no script error, no text that does not fit) and its frames looked at.

- **2026-11-27 — Headless composites with Cairo, not SDL's software renderer.** SDL's software
  `RenderGeometry` tore every textured rounded card (the fan's triangles sampled wrongly). One
  primitive, `ShellHost::quad`, now has two back ends. The service, scene, views, protocol and
  poses are shared, so a headless PNG shows the real layout and motion; what it cannot show is a
  GPU-driver fault.
- **2026-11-27 — The card's fade ramp is `presence / 0.85`, spring 14 rad/s.** The first ramp
  (`/ 0.6`, 15 rad/s) dropped 0.07 of alpha in one 8 ms frame where the spring is fastest — over
  the 0.06 limit in `arstro.rule.animation`. Found by `sceneTests`, not by eye.
- **2026-11-27 — Brightness default is 1.** At 0.8 the software dim greyed every screenshot.
- **2026-11-27 — No Wayland, no wlroots.** "Only arstro app" (the founder) makes a private app
  protocol sufficient: a socket, one shared buffer per app, commit / frame-done. It is ~250 lines,
  it gives the shell every touch first, and it is portable to Windows.
- **2026-11-27 — SDL3 is the host's platform layer.** It is already installed, has a KMSDRM driver
  for a board with no desktop, a GPU renderer everywhere, and Windows.
- **2026-11-27 — Tokens are aliased from cosmo; the fonts come from cosmo's generator.** The
  touch stack is one of the family (`arstro.rule.design` §2), with its own metrics only.
- **2026-11-27 — A manifest is `key = value`, not JSON.** The shell reads it on every boot of a
  small board and must not need a parser library to learn what is installed.
- **2026-11-27 — This unit replaces `android-shell`.** See REQUIREMENTS.md, *Withdrawn*. The old
  directory is left in place and still builds; deleting it is the founder's call.

## Verification notes (the honesty ledger)

- Driven by a **mouse** only. No touch panel, no multi-touch.
- Run on a **desktop GPU** only (X11, second monitor, 1920×1080). Never on KMSDRM, never on ARM.
- Settings was written by a helper agent and reviewed by frame (every page at 1920×1080, 800×480, 480×800, both transitions mid-flight). Not exercised: reduced motion on; an outside `set` arriving while a finger holds a slider.
- Wi-Fi, Bluetooth, volume and do-not-disturb change the model and the UI and **nothing else**;
  brightness is a dim drawn over the screen (R-SET-3 is open).
- `git pull --rebase` and `git push` were **not** run for the first commit: the index held another
  session's staged interstellar work, which a rebase would have had to disturb.
