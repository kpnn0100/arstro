# cosmo — Detailed Requirements (as-built)

This is the **detailed, source-derived** requirements specification for the `cosmo` photo
editor. It documents what the shipping implementation actually does, subsystem by subsystem,
with `file:line` anchors into the source so each requirement is traceable and verifiable.

Relationship to the other docs:

- [`../REQUIREMENTS.md`](../REQUIREMENTS.md) is the **numbered-requirement / decision ledger**
  (`R-<area>-<n>`) — the running record of what was asked for and its status. It stays the
  authority for *intent and history*.
- **This file** is the authority for *as-built behavior* — the complete contract the code
  honors today. Where a behavior traces to a numbered requirement, the tag is cited (e.g.
  R-LOADING-0).
- [`architecture.md`](architecture.md), [`detailed_design.md`](detailed_design.md),
  [`design.md`](design.md), and [`architecture.puml`](architecture.puml) cover structure and
  rationale.

Requirements are grouped `DR-<AREA>-<n>` (Detailed Requirement).

---

## 1. Product scope

cosmo is a native desktop, professional non-destructive raster photo editor. It manages
**projects** (catalogs that reference image files on disk), organizes images in a **group
tree**, and edits each image through a fixed non-destructive engine pipeline with a **branching
undo history**. It is a GTK3 + Cairo application built on the platform-free `artboard` 2D UI
framework, sharing all UI-free logic with `cosmo_core` (`arstro::cosmo`) and delegating pixel
work to the `ImageProcessing` engine (`arstro`).

- **App shell namespace:** `arstro::cosmo_v2` (kept internal; the product, binary, and build
  target are all `cosmo`).
- **Base artboard size:** 1440×900 logical px (`linux_main.cpp:34`); window default 1440×900,
  freely resizable (`linux_main.cpp:888-890`).
- **Frame tick:** ~60 fps (`g_timeout_add(16, onTick, …)`, `linux_main.cpp:910`).

---

## 2. Non-functional requirements

### DR-NFR-1 Layering & platform-independence
The codebase is four layers, each depending only downward:

1. **host** (`apps/cosmo/linux_main.cpp`) — the only layer allowed OS/GTK calls: window, events,
   file dialogs, threads, fonts, logging, PNG export.
2. **app** (`arstro::cosmo_v2`, `apps/cosmo/App.*` + `apps/cosmo/widgets/*`) — the UI, built on Artboard
   `Segment`s; renders through the `IRenderTarget` HAL only.
3. **cosmo_core** (`arstro::cosmo`, `apps/cosmo/core/*`) — UI-free session, group tree, history,
   presets, persistence, and the native decoder. No Artboard dependency (`EditSession.h:1-14`).
4. **ImageProcessing** (`arstro`) — the headless edit engine; no UI, no threads of its own
   beyond the RenderService worker.

The app never calls a concrete render backend; it emits primitives to `artboard::IRenderTarget`
and the host binds a `CairoTarget` (`linux_main.cpp:717`). cosmo_core never includes Artboard.

### DR-NFR-2 Everything animates, nothing snaps (R-G-1)
Every visible change — position, size, show/hide (fade), color, corner radius, scroll/zoom
offset, panel/tab/dialog open-close, list ring — is driven through an `artboard::AnimatedProperty`
(or `Spring`), never a single-frame jump. Motion eases (`Easing::EaseOutCubic`, ~120–520 ms
depending on scope) and collapses to the final state under `artboard::reducedMotion()`. Known
framework limit: true per-sibling opacity cross-fade is unavailable, so a few in-place widget
swaps (e.g. mixer channel editor) are instant; scroll, panel/dialog open-close, tab swaps, and
screen transitions all animate.

### DR-NFR-3 Responsiveness under load (R-LOADING)
Opening a multi-image project must never stall the UI. Image decode runs on a **background
thread** (`decodeWorker`, `linux_main.cpp:466-493`); the GTK thread consumes finished results in
entry order on a 15 ms poll (`pollLoad`, `linux_main.cpp:498-549`) so the loading animation holds
full frame rate and the progress bar reflects real decode progress. Preview rendering likewise
runs on the `RenderService` worker thread (`ARSTRO_ENABLE_THREADS`); the UI polls completed
frames with a non-blocking `tryAcquire` (`App.cpp:502`).

### DR-NFR-4 Non-destructive editing
No edit ever mutates source pixels. All edits are `EditParams` (data); the engine renders from
the decoded source + params on demand. Export re-renders at full resolution
(`EditSession::exportFullRes` → `RenderService::renderFull`, `EditSession.cpp:741-747`).

### DR-NFR-5 Logging & crash diagnostics (R-LOG)
The app writes a timestamped, levelled log to `<configDir>/cosmo.log`
(`ProjectStore::configDir()`), appended across sessions; every `g_print`/`g_printerr` is routed
through it via GLib print handlers (`linux_main.cpp:152-159, 836-841`). A fatal-signal handler
(SIGSEGV/SIGABRT/SIGBUS/SIGFPE/SIGILL) appends an async-signal-safe backtrace and re-raises
(`log::installCrashHandler`). Logging is host-layer only (it does OS I/O).

### DR-NFR-6 Consistency locks
One accent (`palette::primary()` = `#4F7EF7`), one radius scale (`radius::hairline()=1`,
`radius::control()=2`), one type ramp, all from `Theme` (`apps/cosmo/Theme.h`). The `cosmo.` wordmark
is drawn identically everywhere (letter-spacing `-0.03·size`, accent dot after the measured
"cosmo" width) — home sidebar, top bar, and both transitions all call `App::drawWordmark`
(R-G-2a).

---

## 3. Home screen & projects (R-HOME)

### DR-HOME-1 Launcher
On start with no file arguments the app shows the **Home** screen (`Screen::Home` default,
`App.h:190`; `linux_main.cpp:881-886`). Home is `widgets/HomeScreen` — a 300 px sidebar
(wordmark, tagline, New project / Open project… / Import catalog… actions - sentence case since
DR-FAMILY-14 - reserved Settings/What's New/Help links, version) and a right pane with a "Recent projects" header +
count + search box and an auto-fill `minmax(220px,1fr)` grid of project cards plus a dashed
New-Project card. HomeScreen is **not** part of the editor Segment tree; the App advances and
renders it separately (`App.cpp:463-476`).

### DR-HOME-2 Project file = catalog (`.cmp`) (R-HOME-2)
A project (`.cmp`) IS a workspace catalog that **references image files on disk** plus each
image's edit params, history, and the group tree. New/Open/Import all reuse the workspace
machinery (`saveWorkspaceAs`/`readWorkspaceFile`); `.cmp`, `.cosmoproj` are the same format.
Project "size" on a card is the sum of the referenced files' byte sizes
(`rememberProject`, `linux_main.cpp:439-461`).

### DR-HOME-3 New / Open / Import
- **New Project** → SAVE dialog for a `.cmp` name, `ensureCmp` appends the extension,
  `resetWorkspace()`, `saveWorkspaceAs`, remember, `showEditor()` (`linux_main.cpp:602-625`).
- **Open Project…** → OPEN dialog filtered to `*.cmp` → `startProjectLoad`, which reads the
  entries and hands them to `startEntriesLoad(…, saveOnFinish=false)`.
- **Import Catalog…** → multi-select image dialog, then a SAVE for a new `.cmp`; the picked paths
  become root-level `WorkspaceEntry`s and go through the SAME `startEntriesLoad(…,
  saveOnFinish=true)`, so an import plays the full R-LOADING transition and decodes on the
  background thread instead of freezing the UI inline. `saveOnFinish` makes `pollLoad` write the
  `.cmp` after the last image lands, since the file does not exist yet; the loading cover falls back
  to the first decoded image (no cached thumbnail for a never-opened catalog).

### DR-HOME-3a A RAW beside its JPEG opens alone (R-HOME-5a, D-70)
`import` and `add` pass their path list through `CosmoService::preferRawOf`
(`core/service/CosmoService.cpp:316`, called at `:1225` and `:379`) before any entry is built, and
`project open` passes the saved entries through `preferRawIn` (`:325`, called at `:1190`), so every
front end — the Import Catalog dialog, a recent card, `cosmo-cc`, the control socket, an agent over
MCP, the touch shell — opens the same set. The rule is `preferRaw` (`core/RawPairs.cpp:31`), a pure function over
path strings: a non-RAW path is left out when a RAW in the **same folder** has the same stem, the stem
compared case-insensitively (`shotKey`, `:18`); order is kept; other folders, two RAWs, and two
non-RAWs of one stem are all kept. RAW is `isRawExtension` (`core/decode/ImageDecoder.h:69`), the one
extension list — `NativeImageDecoder` and `AndroidImageDecoder` forward to it. The service drops a
file only when the decoder says it can read RAW: `IImageDecoder::decodesRaw()` (`ImageDecoder.h:93`,
`false` unless overridden; `true` from Native/Android when LibRaw is compiled in, forwarded by
`PinnedDecoder.h:97`), asked of one probe instance (`decoderReadsRaw`, `:307`) and only when a pair
exists. Each file left out is one event:

    [evt] info import.skipped path=/photos/abc.jpg raw=/photos/abc.RW2

On `project open` a rendering that carries work is kept (`:350`): params whose `serializeParams` text
differs from a default `EditParams`'s, a bypass, or more than one history node. It is reported, not
dropped:

    [evt] info import.kept path=/photos/abc.jpg raw=/photos/abc.RW2 reason=edited

Group parents (`parent=` is an entry index) are re-indexed past the entries left out; only images are
ever left out, so every parent survives. The `.cmp` is not rewritten by the open — the next save
writes it without them. Measured on the user's `vungtau.cmp` (75 RW2 + 75 JPG, imported before the
rule): `project.opening entries=75`, 75 `import.skipped`, 0 `import.kept`.

`cosmo <files…>` (bare argv images, which still decode inline in the host) calls the same
`preferRaw` in `openPaths` (`linux_main.cpp:228`) and logs the same line through `formatEvent`.
Worked check (the real decoder, a real RAF beside a JPEG):

    printf 'project new /tmp/p.cmp\nimport /x/abc.jpg /x/abc.RAF /x/def.jpg\nwait load.finished\nstate print\n' > s.txt
    cosmo-cc run --watch --script s.txt   # → import.skipped path=/x/abc.jpg raw=/x/abc.RAF; nodes abc.RAF, def.jpg

Guard: `cosmo_core_tests` `a_raw_and_its_jpeg_open_as_one_photo`.

### DR-HOME-4 Recent projects (persisted) (R-HOME-6)
Recents persist in a tab-separated `recent.tsv` in the config dir, newest first, capped at 24
(`ProjectStore`, `kMaxRecents=24`). Each `RecentEntry` stores name, `.cmp` path (identity key),
first-image path, photo count, total byte size, last-opened epoch. `recents()` drops entries
whose `.cmp` no longer exists. Creating/opening a project calls `remember()` (de-dupe by path,
push front, rewrite). Each card's thumbnail is the project's first image, decoded and cached by
the host (`onDecodeThumbnail` → `downscaleCover(…, 480)` → `host.thumbs`, `linux_main.cpp:865-877`).

### DR-HOME-5 Search
The search box is a focusable `artboard::TextBox`; typing filters recents by
case-insensitive substring of the name; no matches shows the empty-state placeholder
(`HomeScreen.cpp:259-264`).

### DR-HOME-6 The sidebar's bottom block (R-HOME-8, AMENDED by R-UX-5)
One link, **Settings** (live, R-SETTINGS-5), and the version line under it. What's New and Help &
Documentation are gone: `kLinkCount = 1` in `widgets/HomeScreen.cpp`, the hit test, the hover ids and
the paint all loop over it, and `kVersionY` / `kBottomBlockH` (97) are derived from it. The version is
`HomeScreen::versionText()` = `"cosmo v" COSMO_VERSION`; `COSMO_VERSION` is set once in
`apps/cosmo/CMakeLists.txt` and handed to `HomeScreen.cpp` as a source-file definition (`Version.h`
holds a `"dev"` fallback for a hand-rolled compile). `HomeScreen::settingsLinkRectFor(h)` publishes
where the link is, and the shots aim at it. `minContentHeight()` is `max(sidebar sum 426, one card
row, kSettingsModalFloorH 466)` - see R-HOME-11's amendment and D-82. Guard: `cosmo_widget_tests`
`homeHasNoDeadLinksAndShowsTheBuildsVersion`. Not yet from the build: the splash's "v1.0.0"
(`SplashScreen.h`, shared), the touch shell's "v1.0.0-beta" and the Android manifest's versionName.

---

## 4. Screen state machine & transitions (R-LOADING)

### DR-SCREEN-1 Three screens
`enum class Screen { Home, Loading, Editor }` (`App.h:159`). `render()` dispatches: Home →
render HomeScreen + `mScreenFade` scrim; Loading → `renderTransition`; Editor → `renderEditor`
(`App.cpp:456-480`). Input during Loading is fully swallowed (`App.cpp:418`, `key()` 1021,
`wheel()` 418).

### DR-SCREEN-2 Open transition — 3 phases (R-LOADING-0/1/2/3)
`beginOpenTransition(name)` sets `Screen::Loading`, `Phase::Intro`, animates `mIntro`→1 over
`kIntroMs=460 ms` (`App.cpp:710-729`). Phases (`enum class Phase`, `App.h:197`):

- **Intro** (pure animation, no I/O): the home `cosmo.` wordmark flies to the top-bar slot
  (46 px→13 px via `drawWordmark`), the clicked project's cover lifts from its card rect
  (`mCoverFrom`, from `HomeScreen::lastOpenCardRect`) toward center over a near-black star-sky
  (`kLoadingBg={0x0A,0x0A,0x0A}`), the project name grows (`sz=17+6·intro`), stars fade in.
  **The decode is already running behind it** — R-LOADPERF amended that, and the `onLoadingReady`
  hook this entry used to describe no longer exists in the code (it contradicted DR-LOADUX-4 in
  this same file; D-1). The decode starts when `CosmoService` dispatches `ProjectOpen`, whose
  `ProjectOpening` event is what calls `beginOpenTransition` in the first place, so the pool is
  already at work as the first intro frame draws. At `!mIntro.isAnimating()` the phase advances to
  Loading and the progress bar fades in.
- **Loading** (progress only): the decode continues and its results stream in; `setLoadProgress`
  eases `mProgress` toward `done/total`; the cover thumbnail fades in when supplied
  (`setLoadingCover` → `mCoverFade`). A minimum of `kMinLoadingMs=260 ms` keeps the bar from
  merely flashing (`App.cpp:806`).
- **Reveal**: when the load completes (`mLoadComplete`) and the minimum has elapsed,
  `beginReveal()` animates `mReveal`→1 over `kRevealMs=520 ms`. The editor materializes on the
  same dark backdrop (`fadeIn = clamp((reveal-0.40)/0.60)`) while the loading cover/stars/name/bar
  fade out in place (`fadeOut = clamp(reveal/0.45)`); the wordmark cross-fades
  (`drawWordmark(target,1.0,1.0-fadeIn)`) so it never doubles. At `!mReveal.isAnimating()`,
  `Screen::Editor`, `Phase::None` (`App.cpp:808-887`).

### DR-SCREEN-3 Return transition — 3 phases (R-LOADING-5/6)
`showHome()` from the editor runs `renderReturn` in three phases (`App.cpp:937-1004`):
**ReturnEnter** — the editor fades to the star-sky (`mEnterFade`→1 over `kEnterMs=300 ms`), shown
immediately on click; **ReturnLoad** — a `kReturnHoldMs=200 ms` star-sky beat during which
`refreshHome()` runs behind the shown loading screen (recents + thumbnails from cache, no
re-decode); **ReturnExit** — home fades in from the star-sky (`mExitFade`→1 over `kExitMs=320 ms`).
The wordmark flies from top-bar back to home (`mReturn`→0 over `kReturnMs=480 ms`); the sidebar
wordmark stays hidden (`HomeScreen::setWordmarkHidden`) until it lands.

### DR-SCREEN-4 Reset clears editor state (R-BUGFIX-2)
`resetWorkspace()` resets the session **and** the editor's visible state — `mLastAfterFrame={}`,
both photo `ImageView`s `clearImage()`, filmstrip `clearThumbs()`, breadcrumb `setPath({})` — so
the next project reveals from scratch, not through the previous project's leftovers
(`App.cpp:219-231`). It runs immediately after `beginOpenTransition`, before the new decode.

---

## 5. Editor shell

### DR-SHELL-1 Layout
The editor Segment tree under `mRoot`: `TopBar` (full width, `kHeight=29.25`), `LeftRail`
(collapsible preset dock, `kOpenWidth=196`, below the top bar), `RightColumn` (fixed
`kWidth=324`, right edge), and `CenterStage` filling the space between rail and column
(`App.cpp:168-199`). Modals (HistoryView, ContextMenu, PresetDialog, SettingsDialog,
ConfirmDialog) are full-window children drawn in the overlay pass. `layout()` re-runs every
frame so children reflow while the rail width animates (`App.cpp:489`).

### DR-SHELL-2 Top bar (`widgets/TopBar`)
Left: the `cosmo.` wordmark (click → `requestHome`, i.e. save-or-discard confirm then home) and
the `MenuStrip` menu bar. After the menus (left, DR-FAMILY-9 - it was centred): the open project's name and the unsaved dot. Right: the current image filename +
`(i/n)` index, and the left-rail toggle button (`icon::panelLeft`). `setRailOpen` reflects rail
state on the toggle.

### DR-SHELL-3 Menus (`widgets/MenuStrip`) (`App.cpp:263-301`)
- **File**: Home; Open…; Save (Ctrl+S) → `saveWorkspace()`; Save As… (Ctrl+Shift+S) → workspace
  save dialog.
- **Settings**: Engine Settings… (modal); Reset Workspace.
  **(SUPERSEDED by DR-FAMILY-8, 2026-11-17: the menus are File · Edit · Develop · Preset · View; this
  list is the pre-family one.)**
- **Develop**: Copy Settings; Paste to Selected; Paste to All Images; Group Selection; Ungroup
  Selection.
- **History**: Undo (Ctrl+Z); Redo (Ctrl+Y); Show History Tree….
- **Preset**: Save Preset…; Import Preset….
At most one dropdown open; opening raises the TopBar so dropdowns win hit-testing
(`onOpenChanged`, `App.cpp:273`).

### DR-SHELL-4 Keyboard shortcuts (`linux_main.cpp:760-829`)
Text input is handled first (BackSpace + printable unicode to a focused field). On Home or during
a transition, all editor keys are swallowed. Editor shortcuts: **Ctrl+Z** undo (Ctrl+Shift+Z
redo); **Ctrl+Y** redo; **Ctrl+S** save project (Ctrl+Shift+S = Save As); plain **o** open;
plain **s** export PNG; **Delete** delete selected (R-PERSIST-2).
**(SUPERSEDED by DR-FAMILY-13, 2026-11-17: plain `o` and `s` are gone; the keys are `App::shortcut`'s.)**

### DR-SHELL-5 Left rail & preset tree
`LeftRail` shows a "PRESETS" header over a scrollable `PresetTree`. The tree flattens
`cosmo::PresetNode` roots into rows; single-click toggles a folder, double-click applies a
preset (`onApply` → `applyPreset` + re-select), right-click opens a context menu. Rail open/close
animates its width over `kRailAnimMs=200 ms` driven by an `Observable<bool> mRailOpen`.

---

## 6. Center stage (`widgets/CenterStage`)

Vertical stack: `PhotoCanvas` (fills), `Breadcrumb` (`kHeight=22.75`), `Filmstrip`
(`kHeight=86`) (`CenterStage.cpp:21-35`).

### DR-TOUCH-1 The touch shell binds to the service (R-TOUCH-1)
`PhoneApp(cosmo::CosmoService &svc, double w, double h)` ([touch/PhoneApp.h](../touch/PhoneApp.h))
holds the service by reference and owns **no** session — it used to declare
`cosmo::EditSession mSession`, so the phone was a second application that happened to link the same
library: nothing it did could be scripted, dumped, or driven over the control socket, and its edits
never passed through a `Command`.

Every write now leaves as one. `Tray`, `SheetLayer` and `EditorScreen` each take the service and
expose two members: `sess()` (the transitional READ accessor the desktop App also keeps until S4
moves ownership in) and `emit(Command)` (the only way out). The 20-odd `applyParams(np)` calls
became commands:

- scalars, curves, crop, quarter-turns → **`editcmd::diff(*p, np)`**, which serialises both sides
  with `serializeParams` and sends only the keys that differ, so a view that edits a whole
  `EditParams` needs no per-field table and can never accept fewer keys than a project file does.
- masks → `editcmd::addMask` / `maskSet` / `maskDelete`, because a `mask=` line **appends** on parse
  (`EditParamsIO.cpp:200`) and a diff therefore cannot express "edit mask 2". The four mask sliders
  carry their index for exactly this reason.
- undo/redo/group/ungroup → their own commands; preview quality, thread count and GPU → `settings
  set`, which also removed a direct `par::setThreads` call from the UI (a second owner of the CPU
  budget, R-SVC-10).
- preview frames → `mSvc.takeFrame(f)` instead of `renderService().tryAcquire`, so the service is
  the single caller that moves a frame out (R-SVC).
- decode → `Command::Import`, so the codec left the view (R-SVC-7). It had constructed an
  `AndroidImageDecoder` inline, which is also what made the whole file unbuildable off Android.

**And it takes its whole picture from the model.** `PhoneApp::syncFromModel()` runs at construction
and whenever `AppModel::revision` moves, setting the screen (`model().screen`, or Loading while
`load.active`), the project name, the empty state, the edit-target controls and Home's cards
(`model().recents`). Nothing about a project is kept locally: the shell's own `mRecents`, `mImgs`,
`buildSession`, `enterProject`, `pushRecent` and `refreshHome` are gone. New / Open / Import are host
seams (`onNewProjectRequested` / `onOpenRequested` / `onImportRequested`, wired by the desktop host
to the SAME native dialogs the desktop shell uses, and falling back to the shell's own browser on a
phone host), a recent card dispatches `project open <path>`, and `finishProject` asks for
`screen editor` instead of deciding. Entering the editor over an already-loaded project re-selects
the current image, because no render is in flight and the stage would otherwise stay empty until the
next edit. This is D-39: without it the shell showed its own empty Home after a mode switch, and its
Home actions could have reset the workspace the other view was looking at.

The UI→Command mapping is shared, not duplicated: [EditCommands.h](../EditCommands.h) holds the
number/blob formatting and the command builders, and **both** shells call it — `RightColumn`'s local
`num`/`pointsStr`/`maskBlob`/`adjustFields` are now `using` declarations of the shared ones
(R-TOUCH-1's one-mapping rule).

### DR-TOUCH-6a Touch mode is a persisted setting (R-TOUCH-6, core half)
`AppSettings::touchUi` (default false) round-trips through `settings.txt` like every other
preference, and `CosmoService::applySettingsFields` accepts `touchUi=0|1`
([core/service/CosmoService.cpp:382](../core/service/CosmoService.cpp#L382)) — stored in
`AppModel::settings`, emitted as `SettingsChanged`, printed as `settingsTouchUi` by `formatModel`,
and never acted on by the service. It is the second store-and-forward view key after `uiScale`, for
the same reason: which shell a host draws is not something the service may know about (R-SVC-3).

Being in the grammar is what makes it useful beyond the dialog: `settings set touchUi=1` from a
script, from `cosmo-cc` or over the control socket puts the touch shell on screen, so the touch UI
can be driven and shot on a desktop host with no device (R-TOUCH-5). Guarded by
`test_settings_and_dump_options_reach_the_model` (the command, the model, the dump, and back) and the
settings roundtrip test (it survives a restart; a file that predates the key gets the desktop shell).

### DR-TOUCH-6b The desktop window can draw the touch shell (R-TOUCH-6, host half)
The Settings dialog gains a sixth row, **Input** — chips `Mouse` / `Touch`, labelled by what you
get rather than "Off/On", with the middot suffix "touch keeps your project open" because that is the
question a user actually has ([widgets/SettingsDialog.cpp](../widgets/SettingsDialog.cpp)). The
callback does not swap anything itself: a view cannot replace itself with a different view, so it
sends `settings set touchUi=…` and notifies the host, exactly like every other row.

The host ([linux_main.cpp](../linux_main.cpp)) holds `std::unique_ptr<cosmo_touch::PhoneApp> phone`
beside its `App`, built on first use and kept afterwards, and `setTouchMode` eases
`Host::touchFade` between them (260 ms, `EaseOutCubic`). While the fade is in flight both shells are
drawn, each inside `pushLayer(alpha)`; at rest only one is drawn and no layer is opened, so the
common case costs what it did before. **Both shells bind to the same `CosmoService`**, which is what
makes this a live switch rather than a restart: the open project, the selection, the parameters and
the undo history are the service's, so nothing reloads.

Input and layout follow the active shell: pointer, motion and wheel go to the phone shell in touch
mode with the viewport offset subtracted, and `onSizeAllocate` re-measures both.

`TouchViewport.h` holds the rule for WHERE the phone shell sits, in its own header so the shot
renderer uses the same one: a portrait-ish window gets the whole thing, a window wider than tall gets
a centred **430 dp portrait column** with the app background painted around it. That letterbox is
deliberate and dated — the touch shell has no landscape layout yet (D-38 / ledger T2) — and it
collapses to "fill the window" when the two-pane layout lands.

`PhoneApp::setOrigin(x, y)` exists because of that: the shell offsets **itself**. A translate applied
by the caller is wiped on the first node, since the tree sets the transform absolutely (`CairoTarget`
maps `setTransform` onto `cairo_set_matrix`) — the first shot of the desktop window in touch mode drew
the column flush left, which is how this was found rather than shipped.

Shown by `cosmo_touch_shots --only desktop-touch` (1600×1000: the phone column centred, letterboxed,
its tray and tool bar clean at that height) and by launching the real app with `touchUi=1` seeded in
`settings.txt` — it comes up in the touch shell and stays up.

### DR-TOUCH-5 The touch shell renders with no device (R-TOUCH-5)
`cosmo_touch_shots` ([tests/touch/touchShots.cpp](../tests/touch/touchShots.cpp)) builds `PhoneApp`
over a real `CosmoService` on the desktop host and either renders every state to PNG or (`--assert`,
run by `ctest -R cosmo_touch_layout`) checks that the shell builds, renders, takes a photo into the
model and survives a rotation at **393×852**, **360×780** and **852×393**. It drives the editor the
way a user does — `finishProject` only registers the project on Home, so the harness taps the first
recent card.

What the first renders showed, which is why this had to exist before any layout work: the portrait
editor's action bar (Save / Import / Export) is drawn **over** the last slider row, and in landscape
the tray, the section chips, the action bar and the tool bar all occupy the same pixels — R-TOUCH-2
and R-TOUCH-3 are unimplemented, not merely unpolished (D-38).

### DR-FONT-1 The typeface is compiled into the binary (R-FONT-1…4)
`cmake/embed_fonts.cmake` turns the five vendored TTFs into `EmbeddedFonts.generated.cpp` in the
build dir — `file(READ … HEX)` plus one regex, so there is no `xxd`, no `objcopy` and no host
codegen target, and MSYS2 runs the same line as Linux. The `add_custom_command` in
[CMakeLists.txt](../CMakeLists.txt) depends on the TTFs and the script, so it re-runs only when one
changes, and the generated file is compiled into `cosmo`, `cosmo_shots` and `cosmo_ui_tests` alike
(R-FONT-4).

`registerEmbeddedFonts()` ([EmbeddedFonts.cpp](../EmbeddedFonts.cpp)) is the only code that pairs a
family NAME with bytes (R-FONT-3); it calls `artboard::CairoTarget::registerFontMemory` per face,
which builds an `FT_Face` over the static array without copying it (Artboard FR-22a). The desktop
build therefore defines `ARTBOARD_CAIRO_FT` — previously Android-only — which switches
`CairoTarget::drawText`/`measureText` to "a registered face wins, otherwise the toy API", and links
`freetype2` instead of `fontconfig`. **Nothing in cosmo calls Fontconfig any more.**

The families are `Roboto` / `Roboto Medium` / `Roboto SemiBold` (UI) and `JetBrains Mono` /
`JetBrains Mono Medium` (numerics, filenames), matching `Theme.h`'s `font::` accessors name for name.
The binary carries ~880 KB of face data and `strings` finds every family in it, which is the cheapest
proof that the embedding worked.

One visible consequence, fixed in the same change: the wordmark's accent dot was placed with
`estimateTextWidth` (`len * px * 0.6`, font-independent), so it detached from the `o` as soon as the
typeface changed. `App::renderWordmark` and `HomeScreen`'s sidebar now measure, like `SplashScreen`
and the phone shell already did (R-G-2a as amended).

### DR-PHOTO-1 Photo canvas
A `#0A0A0A` backdrop behind an `ImageView` (Contain fit). The main image shows the edited
("After") frame; Before shows the geometry-only baseline (`renderBefore`); Split shows the before
image clipped to the left half with a 1.5 px seam (`refreshPhotoForMode`, `App.cpp:233-252`;
`PhotoCanvas.cpp:75-105`). A Before/Split/After `SegmentedControl` pill sits bottom-center.

### DR-PHOTO-1a The photo dissolves (R-VIEW-1, R-VIEW-2)
`PhotoCanvas` holds two stacked `ImageView`s and one animated property — `mPhotoTop->opacity` — so a
new render is a cross-dissolve rather than a pixel swap: `App::refreshPhotoForMode` calls
`photo->setPhoto(rgba, w, h, nowMs)` ([App.cpp:346](../App.cpp#L346)) and
`PhotoCanvas::setPhoto` ([widgets/PhotoCanvas.cpp:145](../widgets/PhotoCanvas.cpp#L145)) puts the
pixels in whichever view is hidden and eases the top's opacity toward it (160 ms, `Easing::Linear`).
The composite is `a·top + (1−a)·bottom`, so the layer being covered stays opaque and the canvas
never shows through mid-dissolve; nothing is copied between views, and successive renders simply
dissolve in alternating directions.

During a drag renders arrive faster than the dissolve, so an interruption is the normal case, and
**the frame waits** (R-VIEW-1a): `setPhoto` copies it into `mHeld` while
`mPhotoTop->opacity.isAnimating()`, and `PhotoCanvas::advance` applies it through `showPhoto` once
the dissolve settles — the only moment the hidden view's weight is exactly zero. Writing pixels into
a layer that is on screen steps the composite by that layer's weight times the difference between
two renders, which is what the first version did (it reversed the dissolve in place) and what the
user reported as the photo blinking. The second half of the same report was the covered-layer
optimisation reading the PREVIOUS frame's alpha, so the base was hidden for the first frame of every
1→0 dissolve and the canvas showed through: `mPhotoBase->visible` is now set at the END of
`advance`, after the opacity update and after the held frame, and before anything is drawn
(R-VIEW-1e). The curve is `Easing::Linear` over 160 ms rather than the house `EaseOutCubic`, because
16 ms into a 120 ms ease-out is already 35% of the way across and one frame carrying a third of the
change reads as a cut. It sets instead of dissolving only for the first photo (nothing to travel
from) and for a frame of a different **shape** (`sameShape`, half a percent of aspect slack, so a
preview at another resolution still dissolves) — there both views take it so no stale pixels peek
around it (R-VIEW-1b/1c).

Guarded by `theStageNeverBlinksDuringADrag` in `cosmo_ui_tests`, which drives 100 adjustments (a new
exposure every third frame) and asserts two per-frame facts off the recorded op stream: every
see-through photo has the one it came from drawn underneath it, and no frame re-uploads the pixels of
a photo whose **contribution** to the composite (`w · ∏(1−w_above)`, not its own alpha) exceeds one
animation step. Both assertions were run against the shipped behaviour first, and both fail on it.

Mode changes ride the same seam (R-VIEW-2): Before↔After dissolves because it is just another
`setPhoto`, and `applyMode` now records a wanted state that `PhotoCanvas::advance` turns into an
opacity tween on the split clip and its seam instead of a `visible` flip.

### DR-PHOTO-2 Zoom & pan (R-ZOOM)
Ctrl+wheel over the photo zooms about the cursor in 1.15× notches, clamped 1×–8×
(`App.cpp:423-438`, `PhotoCanvas::zoomAbout`); plain wheel does not zoom. While zoomed, press-drag
pans; EVERY view on the stage — the dissolving pair and the split's before-view — shares one
zoom/pan so the seam stays aligned and a view cannot slide into place under the next dissolve
(`PhotoCanvas::zoomAbout`/`resetZoom`/`handleGesture`, R-ZOOM-3 as amended by R-VIEW-1). Each zoom step scales preview render resolution
(`EditSession::setPreviewZoom`) and resets to base at 1× or on image change. R-ZOOM-5 (eased zoom)
is deferred to an Artboard `ImageView` change; today zoom applies per notch.

### DR-PHOTO-3 Mask overlay (R-MASK)
When a local-adjustment mask is selected (Mask tab), `MaskOverlay` draws interactive geometry over
the photo, mapped to the ImageView's fitted rect including zoom/pan (`setFittedRect`). Radial:
drag center to move, edge handles to resize; Linear: drag the two endpoints; Brush: drag to paint
coverage dabs. It edits `MaskParams` geometry only, never pixels; `onChange` bridges to
`RightColumn::writeSelectedMask`. With no mask selected the overlay is fully click-through
(`hitTestSelf` returns false), so it never intercepts zoom/pan or the pill.

### DR-FILMSTRIP-1 Filmstrip
Horizontal strip of 86×62 photo cells and 78×62 dashed folder chips. A sliding accent ring marks
the primary cell (eased over 200 ms); per-cell hover cross-fades via `HoverFade`; horizontal
scroll eases over 180 ms. Click selects (`onSelect(cell, shift, ctrl)`), double-click activates a
group (drill in) via `onActivate`, right-click opens a context menu anywhere in the strip
(`onContext`, even on empty space). Thumbnails are a reused `ImageView` child pool
(`mThumbCount`); `clearThumbs()` restarts it in lockstep with the engine's reset slot ids
(R-BUGFIX-2).

### DR-BREADCRUMB-1 Breadcrumb
Shows the current group path (plus the edited image's filename). Every crumb but the last is
muted and clickable; `onCrumbClick(index)` navigates to that group. Per-crumb hover cross-fades.
Crumb widths come from `estimateTextWidth`; an embedder may opt in to real metrics with
`setMeasuredText(true)` (measured in paint, cached for hit-testing — Interstellar does, DR-UI-12).
Cosmo leaves it off; its shots are byte-identical either side of the addition (2026-10-02).

---

## 7. Right column — the edit stack (`widgets/RightColumn`, R-EDITSTACK)

### DR-EDIT-1 Structure
Fixed 324 px column: `HistogramWidget` on top, then `EditStackTabs` with five merged pages, then
a pinned `ActionBar` (Save/Import/Export) at the bottom. The whole column paints `palette::card()`
so the active tab welds into the body. Every control's change callback funnels through
`mSession.curParams()` mutation + `mSession.submit()`; `syncToSlot()` pushes the current slot's
`EditParams` back into every panel (`RightColumn.cpp`).

### DR-EDIT-2 Tabs (R-EDITSTACK-1)
Five tabs, each label-sized (+even padding to fill the strip, never clipped): **Basic/Detail**
(index 0), **Mask** (1), **Mixer/Curve** (2), **Grade** (3), **Xform** (4). A 1.5 px accent bar
slides under the active tab (200 ms); page swaps cross-fade via an overlay scrim (180 ms). The
mask-overlay bridge keys off `maskTabActive()`, not a hard index.

### DR-EDIT-3 Histogram (`HistogramWidget`)
Draws the engine's real RGB + luminance histogram, always log-scaled, as three translucent area
plots plus a white luminance outline (`kHeight=94.325`). Fed each frame from the acquired
`Frame::hist` (`App.cpp:506`).

### DR-EDIT-4 Basic/Detail (`ParamPanel`)
A scrollable list of `SliderRow`s in titled sections: TONE (Exposure, Contrast, Highlights,
Shadows, Whites, Blacks), COLOUR (Temperature, Tint, Vibrance, Saturation), PRESENCE (Texture,
Clarity), EFFECTS (Dehaze, Grain Amount/Size), SHARPENING (Amount, Radius, Masking), NOISE
REDUCTION (Luminance, Colour), LENS (Distortion, CA, Vignette). Unit conversions happen in the
`RightColumn` callbacks, not the row: Exposure `v/80` (−400..400 → −5..+5 EV), Temperature
`6500 + v/100·3500` K, Tint `v·1.5`, sharpen Radius `v/10`; the reverse on `syncToSlot`.
Temperature/Tint rows carry colour-ramp tracks.
**Stacked-value reach (green #4cb573).** Each row's thumb marks the item's *own* value; when the
edit target sits inside groups, the slider also shows the **effective** value after all recursive
ancestor-group settings stack on top — a green reach from the thumb to `own + Σ(ancestor deltas)`
plus a thin end tick (Artboard `Slider::setSubValueOffset`; negative reaches left). `syncToSlot`
computes each row's offset as `effectiveEditParams − own` in slider units and pushes it via
`ParamPanel::setSubValues`; with no groups the offset is 0 and no green shows.

### DR-EDIT-5 Mixer/Curve (`StackPanel` → `MixerPanel` + `CurvePanel`) (R-BUGFIX-3)
- **Effective ("final") curve behind (both editors).** Like the sliders' green reach, each curve
  editor draws the **effective** curve — the item's own curve **summed** with its ancestor groups'
  (`effectiveEditParams`, i.e. `item(x) + group(x) − x` per axis) — `#4cb573` **behind** the
  editable one, so you see the final result after group stacking. Fed via
  `RightColumn::refreshCurveReferences` (`MixerPanel::setReference` / `CurvePanel::setReferenceCurves`),
  called on sync **and on every curve/mixer edit** so the "final" tracks the drag live; when it
  equals the own curve (no group curve) it is not drawn.
- **It is a readout, and it is drawn as one (D-28).** Originally it was a solid 1.5 px line — the
  same weight as the tone curve it sits behind — with no caption. Two lines of equal weight in one
  interactive plot is one line too many: a user reads the second as a curve to grab, and grabbing
  it does nothing, because the reference carries no nodes and is not in the input path at all. So
  it is now **dashed** (`widgets/DashedLine.h`, arc-length stepped so the rhythm survives tight
  bends), **1.0 px against the editable 1.5**, at **α 0.34 rather than 0.5**, and **captioned**
  `— final, with group` in muted text: the tone curve puts the caption in the strip below its plot,
  the hue editor in the free strip above its own. Dashing is what says "readout" without a legend;
  the caption is what stops the only way to find out being to try to drag it.
- **A grab moves what you grabbed, by the drag (D-32).** Both editors record the pointer's offset
  within the grabbed node or handle on the press (`beginGrab`) and add it back on every drag
  (`grabbedX/Y`). Before that they assigned the pointer's own position, so a press anywhere inside
  the forgiving 13 px pick radius teleported the node up to 13 px on the first pixel of movement —
  to the click point, which put it *on* the readout whenever the user was aiming near the green
  line. That, and not anything about the reference, is what "it switch to that curve" was.
- **The reference never reaches input, and it leaves while you work (D-31).** `pointAt` /
  `handleAt` scan the active curve only, in both editors — but that was never the whole problem.
  Being drawn in space the plot treats as empty made it a **target**: a double-click on the green
  line adds a corner exactly on it (18 of 21 sampled points), so the edited curve snaps to touch the
  reference and the user has apparently grabbed and dragged it; and at either end the two curves
  share an endpoint, so a press there grabs the user's own node through the 13 px pick radius.
  So the readout now **fades out on a press inside the plot** and back in once the gesture is over —
  `mPressed`, plus a 220 ms `mRevealAtMs` hold so a double-click's two presses read as one gesture
  rather than flashing the line between them; out in 110 ms, back in 180 ms. A line that is not on
  screen cannot be aimed at, and it is present whenever the user is not editing, which is when they
  are reading it. The cost is that the "final" no longer tracks a drag *visibly* while the drag is
  happening — it is still recomputed throughout, so it is correct the instant it returns.
  Unchanged on purpose: a double-click still adds a corner where you click (the editing model), and
  a press within the pick radius of your own node still grabs it.
  Swept, not spot-checked: `curveReferenceIsNotEditable` walks 21 points along the reference and
  requires it absent at every one during a press, present at rest, absent through the hold, back
  afterwards, and adding no node anywhere. The first version of this guard asserted one point, and
  that point was one of the three where nothing happens — which is how D-31 shipped.
- **The line fades (R-G-1).** It appears and disappears through a 180 ms `AnimatedProperty` rather
  than blinking on the frame a group's curve starts or stops differing; each editor keeps the last
  drawable copy so the fade-out has something to fade. Note for tests: a `render()` with no
  `advance()` now draws no reference at all, which is why `greenRefStrokes` ticks the clock first.
- **MixerPanel**: a Hue/Sat/Lum segmented picker over one visible `HueCurveEditor` per channel
  (`EditParams::mixer[3]`). Each editor is a cyclic hue mapper: X = input hue [0,360), Y =
  adjustment [−1,1], wrapping at the 360/0 seam. Points are **bezier control points**
  (`CurvePoint{x,y,ix,iy,ox,oy,smooth}`); Alt-drag pulls tangent handles; double-click adds/removes
  a point. The editor emits control points (handles + smooth flag preserved); the engine flattens
  them with the shared `curve::sample()` for its LUT, so the drawn curve and the render never
  diverge, and a saved project restores the exact editable curve. A Reset button flattens the
  active channel.
  **What the engine does with those curves (R-MIXER):** each channel's `y` is scaled by
  `smoothstep(ColorMixer::kChromaFloor, kChromaFull, chroma)` — `0.010 → 0.040` in linear light — so a
  pixel that is indistinguishable from neutral receives **nothing** and a coloured pixel receives the
  curve in full ([core/ImageProcessing/src/color/ColorMixer.cpp:98](../../../core/ImageProcessing/src/color/ColorMixer.cpp#L98)).
  Without it the Lum channel gave every pixel of a flat grey a different full-strength lift, because
  hue at zero chroma is noise: measured at 110× the luminance spread on a synthetic patch and **624×**
  on the flattest patch of a real X-Trans frame, against 1.00× with the weight. The editor is
  unchanged — this is entirely in the engine — but the panel's effect on a desaturated region is
  deliberately smaller now (R-MIXER-3).
  **And that weight is then spread over a neighbourhood (R-MIXER-5..9, see DR-MIXER-5..9).** Refusing
  the noise pixel was only half an answer: the grain inside a red flower is red grain, and the bokeh
  behind a subject is a smeared version of the colours in front of it, so a per-pixel gate declined
  both. `EditParams::mixerSpread` (0..100, default 25) softens each channel's weighted adjustment over
  `0.004 × min(w,h) × spread/100` pixels and takes the larger magnitude of the pixel's own and its
  neighbourhood's — so the spread only ever ADDS reach. There is no panel control for it yet; it is
  reachable as `set mixerSpread=`.

- **CurvePanel**: an RGB/R/G/B picker + Reset over a tone-curve plot that edits with the **same
  UX as the mixer's HueCurveEditor** — points are **bezier `CurvePoint`s** (`EditParams::curve` /
  `curveChannel`, same model + `curve::sample` sampler): **corners** (straight segments) by
  default, no auto-easing; **Alt-drag a node** pulls symmetric tangent handles (a smooth spline),
  and dragging a handle shapes it (Alt breaks in/out symmetry). Double-click adds a corner on empty
  space / removes an interior node; endpoints are locked in x (0/1). Each channel has **its own
  independent curve**: **RGB** is the master (applied to all three channels), **R/G/B** each edit
  their own `curveChannel[0..2]`, applied after the master (`out_c = channel_c(master(x_c))`). The
  picker switches which curve is shown/edited; the plot's curve + nodes are drawn in the active
  channel's colour (accent for RGB, red/green/blue for R/G/B). Reset clears only the active channel.
  All four round-trip (bezier control points) through the session/sidecar file; legacy projects with
  plain `x,y` points load as corners.
- **Anchor/handle pick radius (both editors).** A drawn anchor dot is only ~4 px, which is
  fiddly to click and drag. The clickable target is a **forgiving radius, larger than the dot**,
  taken from ONE shared token (`metrics::anchorHitRadius`, 13 px) so the mixer hue curves and the
  tone curve feel identical. When two anchors' targets overlap, the **nearest** anchor within the
  radius wins (not the first found), so a click resolves to the point the user aimed at. The token
  also governs the bezier tangent-handle grab. Visual dot size is unchanged — only the hit area
  grew.

### DR-EDIT-6 Grade (`GradePanel`)
A Shadows/Midtones/Highlights region picker → hue (0..360) / saturation (0..100) / luminance
(−100..100) triplet per region, a Balance slider (−100..100), and a Hue-Remap sub-section
(Enable toggle + Source 0..360 / Range 0..180 / Target 0..360 / Strength 0..100). Writes
`EditParams::grade[region]`, `balance`, `remap*` (strength stored as 0..1).

### DR-EDIT-7 Xform (`XformPanel`)
A scrubbable rotation readout (drag = ±0.15°/px, clamped −45..45), −90°/+90° quarter-turn
buttons and a reset, and an aspect-ratio chip row (Free/1:1/4:3/16:9/3:2/5:4 → centered
normalized crop). Flip and Auto rows are drawn but inert (the engine has no flip/auto API).
Writes `rotation`, `quarterTurns`, `cropX/Y/W/H`.

### DR-EDIT-8 Mask (`MaskPanel`)
Three add-mask chips (Radial/Linear/Brush), a ComboBox to select the active mask, Invert and
Delete controls, a Feather slider (0..1), then Basic-style tone/colour/presence sliders scoped to
the selected mask's `LocalAdjust`. Per-mask controls are hidden until a mask is selected. The
overlay bridge (`selectedMaskParams`/`writeSelectedMask`) round-trips dragged geometry.

### DR-EDIT-9 Action bar (`ActionBar`) (AMENDED by R-UX-4)
A pinned row of three PRESET actions, always visible at the column's bottom (`kHeight=39`):
**Save preset / Import preset / Export preset**, three outline chips (none accent-filled), each
label measured, centred with its glyph and ellipsized to its button. Wired in `App.cpp` to
`presetSaveClicked`, `onImportPresetRequested` and `presetExportClicked`. `ActionBar::buttonRect(i)`
publishes each box.

---

## 8. Group tree, selection & clipboard

### DR-TREE-1 Model
`EditSession` holds a group tree of `GNode{group,name,parent,slot,params,history,kids}` rooted at
"All Photos" (`EditSession.cpp:27`); a group node carries its own `EditParams`+`History` (its
settings), an image leaf its `slot`. Image leaves reference a slot index into the per-slot vectors
(`mSlotParams/History/Names/Paths/Sessions/Thumbs`). The filmstrip renders `currentGroupCells()`;
the breadcrumb renders `breadcrumbPath()`.

### DR-TREE-2 Selection & navigation
`selectNode(cell, shift, ctrl)` implements range (shift, from anchor), toggle (ctrl, keeps ≥1),
and replace (plain) selection. Selecting a group sets `mEditGroup`; selecting an image sets the
current slot, resets preview resolution, and submits. `navigateToGroup` drills in/out;
`createGroupFromSelection`/`ungroupSelected` restructure the tree; `deleteSelected` releases
engine slots for the subtree and re-anchors selection so the next image slides in (root protected).

### DR-TREE-3 Group settings (a group is an editable item; its edits stack onto members)
A group is itself a selectable, editable item: every `GNode` carries **its own full
`EditParams`** (not just a scalar offset) and its own branching `History`. Single-clicking a
group selects it for editing (`mEditGroup = node`); the develop panels then edit the **group's**
params (`curParams()` returns the group's params while `editGroup() >= 0`), and the canvas
previews a **representative member** — the group's first descendant image — rendered with the
stacked result, live, so the effect is visible as the group's sliders move.

`effectiveParams(slot)` = the image's own params **composed** with every ancestor group's params,
walking child→root (recursive; a nested group's settings stack on top of its parent's). The
composition (`arstro::composeParams(base, over)`, ImageProcessing) is defined per field so that
"a group with exposure +1 adds 1 to every member's exposure":
- **Additive** (the bulk): exposure, contrast, highlights/shadows/whites/blacks, tint, vibrance,
  saturation, texture, clarity, dehaze, grain amount/size, sharpen amount/masking, NR luma/colour,
  lens distortion/CA/vignette, grade hue/sat/lum per region, balance, rotation, quarter-turns —
  `result += over` (each field's neutral is 0). **Temperature** adds the group's Kelvin *offset*
  from neutral (`over.temp − 6500`); **sharpen radius** its offset from 1.
- **Tone curves** (RGB master + R/G/B) and the **mixer** curves stack **additively in Y**: at each
  sampled input the group's deviation-from-identity is added to the member's curve (an identity
  group curve is a no-op). Resampled for render only — the member's authored control points are
  untouched.
- **Masks** concatenate: a group's masks apply to every member (after the member's own).
- **Crop** does **not** stack (framing is inherently per-image); a group's crop is ignored. This
  is the one deliberate exception to "all develop settings".

Composition is used only to build the render/export params; each item's stored params stay its
own. Group params + history persist in the workspace (`#group` block, same params/`#hnode`
serialization as images); legacy projects with the old 12-scalar `offset=` line still load (mapped
into the group's `EditParams`).

### DR-TREE-4 Clipboard
Copy Settings stashes the current params; Paste to Selected / to All Images applies them to the
target slots as discrete history steps (`copyCurrent`/`pasteTo`).

### DR-TREE-5 Rename a group (in-app, animated)
A group is renamed inside the app (no native dialog), through **one** rename affordance — the
`ContextMenu`'s **rename mode** — reachable two ways:
- **Right-click a group** → the menu includes **"Rename Group"**; choosing it morphs the menu in
  place: the other items collapse away so only a **"Rename"** header remains, then an inline
  **textbox expands below it** (R1: one eased `AnimatedProperty`, ≈260 ms EaseInOut — items fade
  out in the first half, the box grows in the second; collapses instantly under `reducedMotion()`).
- **Click the group's name** in the top-right of the top bar (shown while a group is the edit
  target, DR-TOPBAR) → opens the same rename mode at that spot.

The textbox seeds with the current group name (e.g. "Group 1"), takes **keyboard focus with the
text selected** (first keystroke replaces it; Backspace clears the selection), and is styled as an
**elegant light field** — near-white background, near-black text (`palette::inputLight` /
`inputLightText`), one accent caret + selection wash, both placed by the MEASURED width of the text (never the
estimate; Solaris D-34) and one text line tall; Backspace takes a whole letter (a code point).
The caret is placed by a press and moved by Left / Right / Home / End; typing, Backspace and Delete act there, and a
long text scrolls with it (Solaris R-UI-40). A part of it is selected with Shift, a drag, Shift+click, a double click
(a word) or Ctrl+A, and copied, cut and pasted (Ctrl+C / X / V) through the desktop's clipboard, which
`linux_main.cpp` installs into `artboard::Clipboard` and whose keys it passes while a field is typed in (Solaris R-UI-41). **Enter** commits (`onRename` →
`EditSession::renameGroup(node, name)`, then re-sync), **Escape** or click-away cancels. While a
rename textbox is focused the app's single-key shortcuts are suppressed (`App::isTextEditing`).

### DR-TOPBAR Group name in the top bar
When a group is the edit target, the top bar's right slot shows **"Group: <name>"** (in place of a
photo filename + counter), as a **clickable, hovered** affordance (R-G-3) that opens rename mode
(DR-TREE-5). For an image it shows the filename + "(i/n)" as before.

---

## 9. History (R-PERSIST-1)

### DR-HIST-1 Branching model
Each slot has a `History` — a branching DAG of `HistoryNode{params,parent,kids,label,seq}`
(`History.h`). `record(p, nowMs)`: identical params = no-op (navigation); within the coalesce
window (`coalesceMs=450 ms`) on a fresh childless leaf = overwrite in place (a whole drag is one
step); otherwise a new child (branching if the node already has children), labelled by
`describeChange` (the single changed preset category, "Adjustments" for many, "Edit" for none),
then `prune()` caps the tree at `maxSteps=100` keeping the current node + nearest ancestors +
most-recent branches.

### DR-HIST-2 Navigation
`undo()` → parent; `redo()` → the highest-`seq` child (newest branch); `jumpToHistory(node)` →
any node. The History modal (`widgets/HistoryView`, Show History Tree…) draws the tree git-log
style, click-to-jump, drag-to-pan, painted in the overlay pass while modal. Two OPT-IN members for a host
that reuses it (Solaris R-HIST-3, 2026-10-16): `easeCurrent` eases the current node's highlight from the node it
leaves to the node it reaches (200 ms) instead of jumping, and `hint` replaces the line under the title (a host whose
keys are settings names its own) — and `title` (default "History" — it was "HISTORY" until R-FAMILY-7, DR-FAMILY-7),
a host's word for the card's header (Solaris R-ACCESS-2, 2026-10-17). Cosmo leaves them at their defaults; the read-only
`appearAmount`, `nodeCount`, `current`, `nodePoint` and `currentAmount` are for a host's tests.

### DR-HIST-3 History persists with the project
`saveWorkspaceAs` writes each image's full history after its current-params block; `readWorkspaceFile`
parses it back into `WorkspaceEntry::history`; `applyParamsToSlot(slot, params, history)` restores
it via `History::restore()`, which rebuilds `kids` from `parent`, restores `current`, and resumes
`seq` past the highest loaded value. Old projects with no history load with a single root
(`EditSession.cpp:531-650`, `History.cpp:123-140`).

---

## 10. Presets

### DR-PRESET-1 Format & library
Presets are `.apf` documents produced by `editParamsToApf(params, categories, name)` and applied
by `applyApfToEditParams` (the engine's category-masked param serialization). `PresetLibrary::scan`
builds a folder/leaf tree of `.apf` files under the preset dir (folders-first, alphabetical).

### DR-PRESET-2 Save / export / import / apply
`savePreset(name)` writes `<presetDir>/name.apf` (restricted to `mPendingCategories` if a picker
chose a subset). `exportPresetTo(path)` writes anywhere. `importPresetFrom(path)` parses, rejects
a mismatched engine id, and returns the present categories for a picker;
`applyImport(categories)` applies the chosen categories to every selected slot as discrete
history steps. `applyPreset(name)` quick-applies to the current slot. A category-picker modal
(`PresetDialog`) backs save/export/import (R-PRESETPICK).

---

## 11. Persistence formats

### DR-FMT-1 Session (`.cosmo`, single image)
`image=<path>\n` followed by `serializeParams(effectiveParams(current))`. `readSessionFile`
extracts the `image=` line and `deserializeParams` (`EditSession.cpp:505-527`).

### DR-FMT-2 Workspace / project (`.cmp` = `.cosmoproj`)
Line-based, `key=value`, section markers:
```
cosmoworkspace=1
#group
parent=<id>
name=<name>
bypass=1                                ; optional (R-BYPASS-6); absent = filter enabled
offset=<12 comma-separated LocalAdjust scalars>
#image
parent=<id>
path=<source path>
bypass=1                                ; optional (R-BYPASS-6)
<serializeParams(params) …>            ; current params
hcurrent=<i>  hmax=<n>  hcoalesce=<ms>  ; history header (optional)
#hnode                                  ; one per history node, vector-index order
hparent=<i>  hseq=<n>  hlabel=<label>
<serializeParams(node.params) …>
```
Nodes are written in vector-index order so parent indices stay valid; the reader routes lines to
the current-params buffer until the first `#hnode`, then to each node
(`EditSession.cpp:531-650`). Backward compatible: files without `#hnode` load with a single-root
history; the mixer curve reads a 2-field token as a corner point and 6 fields as a smooth point
(R-BUGFIX-3).

### DR-FMT-3 Reset invariant (R-BUGFIX)
`resetWorkspace()` calls `RenderService::reset()` (which restarts engine slot ids from 0) and
clears all per-slot vectors before rebuilding the root group, preserving the "slot id == index,
grow-only" invariant that a prior monotonic counter violated (the reset-then-open segfault).

---

## 12. Rendering engine seam

### DR-ENGINE-1 RenderService
`EditSession` owns a `RenderService` and never touches `EditEngine` directly. `submit()` computes
`effectiveParams` and calls `render(slot, params)` (coalesced to the latest request); the UI polls
`tryAcquire(Frame&)` each frame. `renderFull` (export) and `renderPreviewSync` (before/after
baseline) block. The engine lives entirely on the RenderService worker thread under
`ARSTRO_ENABLE_THREADS`, degrading to synchronous otherwise. A `Frame` carries `rgba`, `width`,
`height`, the histogram, and the pre-curve / pre-mixer taps.

### DR-ENGINE-2 EditParams & pipeline
`EditParams` is the complete non-destructive description: tone (exposure/contrast/highlights/
shadows/whites/blacks), colour/presence (temp/tint/vibrance/saturation/texture/clarity),
effects (dehaze/grain), detail (sharpen/NR), lens, a tone `curve` + log flag, a 3-channel `mixer`
of `CurvePoint` bezier curves, a 3-region `grade` + balance + hue remap, transform (crop/rotation/
quarterTurns), and a list of `MaskParams` local adjustments. The engine applies a fixed pipeline
order (Crop → Rotate → Lens → NR → Exposure → Contrast → ToneRegions → WB → ToneCurve → Texture →
Clarity → Vibrance → ColorMixer → ColorGrading → Dehaze → Sharpen → Grain), then masks.

### DR-ENGINE-3 Decode
`NativeImageDecoder` decodes to top-down RGBA8 via GdkPixbuf (JPEG/PNG/TIFF, channels expanded to
RGBA) and, when built with `COSMO_HAVE_LIBRAW`, RAW formats (rw2/arw/cr2/cr3/nef/dng/orf/raf/pef/
srw/rwl/raw) via LibRaw — the list is `isRawExtension` in the seam header, shared with the Android
decoder. A RAW is preferred over the same-stem JPEG beside it by the service, for every front end
(DR-HOME-3a).

### DR-GPU-7 The GPU backend is chosen at run time, and a GLES-only ARM board uses its GPU (R-GPU-7, R-GPU-1, R-GPU-6)
`createComputeAccelerator()` (`core/ImageProcessing/src/compute/ComputeBackend.cpp:49`) pushes every
backend the build compiled — desktop GL (`:53`), then GL ES (`:56`) — and, when there is more than
one, wraps them in `SelectingComputeBackend` (`ComputeBackend.h:73`). Its `chosen()`
(`ComputeBackend.cpp:13`) resolves under `std::call_once` to the first candidate whose `available()`
is true, on the first call to any member — never in the constructor, so an `EditEngine` still
creates no GPU context until someone asks. With none available, `available()` is false and the
engine renders on the CPU byte-identically.

The GLES backend (`GlesComputeBackend.cpp`) links EGL only: `GlesFns` (`:40`) resolves every `gl*`
entry point through `eglGetProcAddress`, falling back to `dlsym(RTLD_DEFAULT, …)` (`:51`) for an EGL
without `EGL_KHR_get_all_proc_addresses` — which is how Android's directly linked `libGLESv3` is
found. `glesDisplay()` (`:125`) finds one display per process: Mesa surfaceless, else
`EGL_DEFAULT_DISPLAY`, else `gbmDisplay()` (`:92`), which `dlopen`s `libgbm.so.1` and walks
`/dev/dri/renderD128…131`, `card0`, `card1`. `makeGlesContext()` (`:153`) makes the context
surfaceless when the display offers `EGL_KHR_surfaceless_context`, else over a 1×1 pbuffer.
`probeGlesCompute()` (`:195`) also requires the context to report ES ≥ 3.1. The option
`ARSTRO_IMG_GLES_COMPUTE` defaults ON (`core/ImageProcessing/CMakeLists.txt:64`) except on Windows
and Emscripten; an existing build tree keeps its cached `OFF` and needs
`cmake build -DARSTRO_IMG_GLES_COMPUTE=ON` once.

Measured on an RK3588 / Mali-G610 (libmali g13p0, Debian 12), 2026-09-29:

```
$ cosmo-cc backends                    # before
gpuAvailable=0
backend cpu=CPU gpu=CPU
$ cosmo-cc backends                    # after — also with DISPLAY unset (GBM path)
gpuAvailable=1
backend cpu=CPU gpu=OpenGL ES
defines=ARSTRO_ENABLE_THREADS,ARSTRO_GL_COMPUTE,ARSTRO_GLES_COMPUTE
```

The conformance tests now print where they ran — `EditEngine_gl_backend_matches_cpu`
(`unittest/engineTests.cpp:1150`, through the default factory), `EditEngine_gles_backend_matches_cpu`
(`:1208`) and `RenderService_gpu_worker_matches_cpu` (`:1257`) all report `ran on: OpenGL ES` on
this board, with and without an X session; before, all three skipped silently. Selection is
covered machine-independently by `SelectingComputeBackend_runs_the_first_backend_the_driver_accepts`
(`:1077`). On a 4096×2731 exposure/contrast/white-balance edit, `lastRenderAccelerated()` is true
and the RGBA8 output matches the CPU in all 44,744,704 bytes — but the GPU render takes ≈720 ms
against ≈680 ms on eight CPU cores, because the float upload, the readback and the CPU-side
histograms cost more than three point ops save. That is D-60; this entry claims availability and
conformance, not speed.

---

## 13. Known gaps & deferred (from the source)

- **R-ZOOM-5** eased zoom — deferred to an Artboard `ImageView` change; zoom currently steps per
  notch.
- **R-PARITY-CROP** interactive crop box on the photo — open (Xform exposes numeric crop only).
- **R-PARITY-SPLIT** draggable split divider — open (seam is fixed at 50%).
- **Import category picker** — import is "quick apply all present categories" plus a picker; a
  standalone import-only picker is a follow-up (`App.h:102-105`).
- **`onSaveRequested`** (`App.h:89`) is a declared-but-unwired seam; `App::renameGroup` is
  currently a no-op seam even though the dialog exists.
- **CurvePanel R/G/B** buttons all edit one shared curve; **XformPanel Flip/Auto** are inert;
  **HistogramWidget** has no Log/Linear toggle (always log). These are intentional per the source.

## 14. Filter bypass (R-BYPASS)

### DR-GPU-8 The desktop GL backend is a multi-pass pipeline (R-GPU-5, amended 2026-10-05)
`GlComputeBackend::process` (`core/ImageProcessing/src/compute/GlComputeBackend.cpp:159`) accepts an
edit when every stage it uses is ported (`glcompute::pipelineSupports`, `GlComputeShared.h:68`) and
then keeps the frame on the GPU from upload to encode, as a sequence of compute passes over two image
buffers (`GlPipelineShaders.h`: point_pre = Exposure·Contrast·ToneRegions·WhiteBalance fused,
curve, lum, gauss_h/v, box_h/v, local, vibrance, mix_weights, mix_apply, grading, encode), each a
step-for-step port of its CPU stage. Where the CPU derives a table, the backend configures its own
`ToneCurve` and `ColorMixer` with the same setters and uploads their tables (`:168`); the blurs
reproduce `spatial::gaussianBlurPlane` (`:372`) and `fastBlurPlane`'s box cascade with the CPU's own
widths (`:401`), clamped edges. Programs compile lazily per pass on the calling thread's context
(a failed compile declines that pass from then on). The intermediate histogram taps are read back
only when `IComputeBackend::setWantIntermediateTaps` (new, forwarded by
`EditEngine::setWantIntermediateHistograms` and `SelectingComputeBackend`) asks for them. Measured
on the AMD radeonsi here at 1080p: exposure+contrast+clarity+saturation 311 → 78 ms;
regions+texture+vibrance+curves 117 → 50 ms; mixer with spread + wheels + remap 212 → 56 ms; max
difference 1/255. Guarded by `EditEngine_gl_pipeline_matches_cpu_per_stage`
(`unittest/engineTests.cpp:1207`: eleven cases, each run on the GPU and within 2/255 — red with
Clarity's midtone gate dropped, max diff 22) and `EditEngine_gl_backend_matches_cpu`.
**The rest, the same day:** `rotate` and `lens` (the CPU's inverse maps over an `Image::sampleBilinear`
port), `nr_chroma`/`nr_chroma_apply` (three chroma planes, their exact Gaussian) and `nr_lum` (the
bilateral, radius ≤ 4), `dehaze_reduce` (each work group's max of the darkest channel; the CPU
finishes the max with Dehaze's 0.1 floor) and `dehaze`, `sharpen_detail`/`sharpen` (two exact
Gaussians, the masking gate), `grain` (the CPU's hashed value noise, seed 1 — EditEngine never
reseeds it). The crop and the quarter turns are Cosmo's own `Crop`/`Rotate` stages run before the
upload — exact copies by construction — and masks are Cosmo's own `applyMaskStack` + encode on the
read-back linear image. `pipelineSupports` now accepts every edit (kept so a stage added to the CPU
later declines until ported). Measured: noise reduction + sharpening + dehaze + lens + grain +
rotation at 1080p, 762 → 94 ms. The per-stage test grows to 22 cases — crop, quarter turn, rotation,
lens, NR colour and luminance, dehaze ±, sharpening with masking, grain, a radial mask, all together
— each on the GPU within 1/255 (red with grain's seed changed: max diff 92); `gl_backend_matches_cpu`'s
former "declines" cases (sharpening, the lens) now assert the GPU took them and matched.
### DR-BYPASS-1 Model
`EditSession::GNode` carries `bypass`. `isBypassed(node)` / `setBypassed(node,on)` /
`toggleBypass(node)` read and write it; `editTargetNode()` / `editTargetBypassed()` answer for
whatever the develop panels are currently editing; `setSlotBypass(slot,on)` restores it on load.
Setting it marks the session dirty and re-renders the current slot immediately.

### DR-BYPASS-2 Composition
`effectiveParams(slot)` is the ONLY place bypass is applied for rendering: a bypassed leaf
contributes `EditParams{}` instead of its own params, and a bypassed ancestor group is skipped in
the fold. Preview, histogram, before/after and export therefore agree by construction.
`effectiveEditParams()` (panel "stacked reach" only) honours bypass on the ancestors but keeps the
edit target's own values — see `design.md`.

### DR-BYPASS-3 Context menu
`App::openEditContext` adds **Disable Filter** / **Enable Filter** for any cell (group or image);
the label names the current state's inverse. The action calls `toggleBypass` then
`syncControlsToSlot()`.

### DR-BYPASS-4 Edit-stack scrim
`RightColumn::setBypassed(bool)` drives an eased `AnimatedProperty` (180 ms, `EaseInOutCubic`,
`reducedMotion()`-safe). `RightColumn::onOverlay` washes `editStackRect()` — histogram bottom to
ActionBar top — at 62 % black and draws a `FILTER DISABLED` pill (ban icon + label) centred just
below the tab strip. Controls stay enabled: a bypassed item is still editable.

### DR-BYPASS-5 Filmstrip badge
`Filmstrip::Cell::bypassed` drives a per-cell eased amount (`advanceBypassFades`, 160 ms,
smoothstep). A bypassed cell gets a 52 % dark wash, a ban badge in its top-left, and its selection /
primary ring lerps from accent toward neutral grey.

### DR-BYPASS-6 Persistence
`bypass=1` is written on a node's `#group` / `#image` section in the `.cosmoproj`; absent means
enabled, so older projects load unchanged. `WorkspaceEntry::bypass` carries it to the host, which
passes it to `addWorkspaceGroup(..., bypass)` / `setSlotBypass(slot, bypass)` on both the
synchronous and the threaded load paths.

## 15. Export modal (R-EXPORT)

### DR-EXPORT-1 Chrome
`widgets/ExportDialog` — a focusable, self-drawn modal `Segment` on the PresetDialog chrome: scrim,
centred 560 px card, header (download icon + "Export" + ✕), clipped scrolling body, pinned footer.
Opens with an eased fade + 8 px rise folded into `cardRect()` itself, so layout, hit-testing and
paint can never disagree. Click-outside / ✕ / Cancel / **Esc** close it; it takes keyboard focus on
`show()` because `dispatchKey` only reaches the focused Segment. `App::isTextEditing()` reports true
while it is open so the host's plain-key shortcuts stay suppressed.

### DR-EXPORT-2 Tree
`show(nodes, preselect)` takes the group tree in pre-order (`App::openExportDialog` walks
`EditSession::nodes()` from the root's children). State lives on the image leaves
(`mLeafChecked`); `checkState(node)` derives a group's 0/1/2. The public model surface —
`rowCount()`, `rowIsGroup()`, `rowState()`, `toggleRow()`, `toggleExpand()`, `setAllChecked()`,
`selectedSlots()` — is what `handleGesture` calls after mapping a pixel to a row, and is what the
unit tests drive. The box shows exactly `kTreeRows`(8) whole rows and scrolls (eased) beyond that.

### DR-EXPORT-3 Destination
A **Same as source** checkbox sits at the right of the destination row (default on). On: each image
is written beside its own original and the path field is an inert hint. Off: one folder is used,
seeded from the first selected image's folder, changed via `onChooseDestination` →
host folder chooser → `setDestination()`. Two optional modifiers below — **Filename prefix** and
**Export to subfolder** — each a checkbox + label + hand-rolled text field (focus + `handleKey`, as
in `ContextMenu`'s rename box); the field is drawn muted and inert while its checkbox is off. A mono
preview line under the row shows the resolved path + example filename, front-ellipsized.

### DR-EXPORT-3a An export never overwrites a file (R-EXPORT-3a, D-72)
One function names every output: `exportNaming::outputPath(req, sourcePath, fallbackName, exists)`
(`widgets/ExportNaming.h`, header-only, no I/O but the `exists` probe, which defaults to
`std::filesystem::exists`). It builds `<dir>/[<subfolder>/][<prefix>]<stem><ext>`; if that is the
source file (compared as normalised paths) the stem gets `_edit`; then, while the name exists, `-1`,
`-2`, … are tried (bounded at 9999). `exporter::resolvePath` (`ExportWriter.cpp`) is that function
plus creating the folder, and the batch worker (`linux_main.cpp` `startExportBatch`) resolves each
photo just before writing it, so two photos with one stem in one batch get two files.
`ExportDialog::previewPath()` calls the same function for the first ticked photo, so the mono line
under the destination row is the name that will be written (cached on the dialog's inputs, re-probed
on `show()`). The scripted writers (`linux_main.cpp` `setImageWriter`, `cli/main.cpp`) pass their
path through `exporter::awayFromSource(path, sourcePath)`: the same `_edit` rule for the source only -
an explicit `--outdir` keeps replacing its own earlier outputs. Guards: `cosmo_ui_tests`
`anExportBesideTheSourceLeavesTheOriginalAlone` (a JPEG exported beside itself with the defaults -
the original is byte-identical, the output is `<stem>_edit.jpg`, a second export is `<stem>_edit-1.jpg`),
`cosmo_widget_tests` `test_export_preview_shows_the_real_output_name`.

### DR-EXPORT-4 Format / size / quality
Format chips **JPEG · PNG · TIFF** (exactly what the GdkPixbuf writer produces). Size chips
**Original · 2048 · 1080 · 720 px** cap the long edge, downscale only. Quality is JPEG-only and is
laid out as **two rows**: a label row (`Quality` left, `NN%` right) and the slider on its own row.
The whole block disappears for PNG/TIFF.

### DR-EXPORT-5 Metadata
Three toggles with eased knobs, honoured by `ExportWriter` where the container can carry them:
EXIF copies the source JPEG's APP1 into a JPEG output; Strip GPS removes IFD0's `0x8825` entry from
that copy; sRGB writes an APP2 `ICC_PROFILE` (JPEG) / an ICC tag (TIFF) / `sRGB`+`gAMA` chunks
(PNG, whose GdkPixbuf saver rejects `icc-profile`).

### DR-EXPORT-6 The three export beats
**Animate first, export after.** `beginExport()` snapshots the `Request` and starts the collapse;
`advance()` fires `onExport` only once `mPhase` has stopped animating, so beat 1 is pure animation
with no I/O behind it (the split R-LOADING-0/1 uses). The host then runs the batch on a **worker
thread** (`ExportJob::worker`) — `exportFullResSlot()` blocks its caller inside
`RenderService::renderFull()`, so on the UI thread it would freeze a frame per image — and the UI
thread drains finished results via `pollExport` (`g_timeout_add(15)`), calling
`setExportProgress(done,total,name)`. `App::render` skips its own `tryAcquire`/`refreshPhotoForMode`
path while `App::exportInProgress()`, since `renderBefore()` re-enters the engine's single-slot
full-render channel that the worker is using. The dialog is modal and non-cancellable
(click-outside and Escape are both swallowed) for the duration. Three faces, tweened
through in order by `mPhase` then `mCompleteAmt`; `cardRect()` lerps the body height across all
three, so the whole sequence is one continuous shrink:

1. **Collapse** (`beginExport`, 260 ms `EaseInOutCubic`). The section header + tree survive; the
   master button leaves fast (`1 - clamp01(phase/0.4)`) and everything below it fades with the form.
   `progressTreeRect()` interpolates the tree's box from its form position/size to the manifest's, so
   exactly ONE tree is on screen — `drawForm` stops drawing the pair the moment `mExporting` is set,
   and `drawProgress` owns it. In `drawTree`, `progress` fades the checkboxes out and closes their
   slot so the icon + label slide left; the indent and chevron keep their place (shifting those too
   would push a depth-0 chevron out through the box's left edge).
   `buildExportRows()` rebuilds the row list as the **manifest** — selected images plus the groups
   that contain them — which is what makes the box genuinely shrink.
2. **Writing.** `progressBarRect()` sits under the tree, with a mono status line (file in flight,
   left; `done / total`, right) below it. Both appear only in the BACK half of the collapse
   (`clamp01((phase-0.55)/0.45)`), and the footer's buttons leave in the FRONT half — two strings
   sharing one slot must not cross-fade through each other. `advanceRowFades` eases a per-row
   "written" amount (a file row once the batch passes it, a group row once every member has landed);
   a written row gets a `successAlpha` wash, a green tick and a green-tinted name, the row in flight
   gets a `primaryAlpha` wash, and `followActiveRow()` scrolls the manifest to keep it visible.
3. **Done** (`beginComplete`, 260 ms). The tree, bar and footer content fade out, the card shrinks to
   `kCompleteBodyH`, and a green `checkCircle` + `Exported n photos` fades in. After
   `kCompleteHoldMs` (950 ms) `advance()` calls `beginClose()`.

`cancelExport()` returns to the form (a write that failed outright), leaving the picker intact.

### DR-EXPORT-8 Draggable card
`headerRect()` is the drag handle in every state. A `Down` there (outside `closeRect()`) starts a
drag; subsequent `Move`/`Drag` accumulate into `mCardOffset`, which `cardX()`/`cardRect()` apply so
layout, hit-testing and paint all move together. `cardX()` clamps so ≥120 px of the card stays on
screen and `cardRect()` clamps y so the header band is always reachable, which also keeps a dragged
card usable after a window resize. `mSuppressClick` swallows the `Click` a drag terminates with, so
releasing over the ✕ (or outside the card) never dismisses it. The offset resets on `show()`.

### DR-EXPORT-7 Bypass honoured
`EditSession::exportFullResSlot(slot,…)` composes the same `effectiveParams(slot)` the preview uses,
so a bypassed image or group exports without those edits.

## 16. Project-load performance (R-LOADPERF)

Measured on this machine (24 cores) with a 12 x 24 MP JPEG catalog: **2512 ms → 478 ms total**
(5.3x), **830 ms → ~0 ms of UI-thread work**, and — because the editor is now revealed on the first
image rather than the last — **2512 ms → ~225 ms before the project is usable**. First-image latency
alone rose slightly (181 → 225 ms): eight decoders share memory bandwidth, so image 0 no longer has
the machine to itself. That is the deliberate trade.

### DR-LOADPERF-1 Ordered parallel pipeline
`apps/cosmo/core/OrderedParallelLoad.h` — a UI-free, header-only template: `start(count, workers, window,
maxInFlightBytes, produce, weigh)` runs `produce(i)` on a pool, and `tryConsume(out)` hands items to
a single consumer **strictly in index order**. Ordering is mandatory because a `.cosmoproj` names a
node's parent by entry index. Back-pressure is two-fold — a window of entries ahead of the consumer
AND a cap on decoded-but-unapplied bytes — because a decoded 24 MP frame is ~100 MB.

**Deadlock-freedom:** workers claim indices with a monotonic counter, so a worker holding `i`
implies every index below `i` is already claimed; the index the consumer needs next is therefore
always either produced or held by a worker, and that worker is **exempt** from both limits. Verified
by `cosmo_core_tests` over 60 randomised (workers × window × byte-cap) combinations — with caps
deliberately smaller than a single item — and separately under ThreadSanitizer.

**Every change to the wait predicate is made under `mMu`, including `stop()`'s** (`OrderedParallelLoad.h:114-137`).
That argument above is about the predicate's *logic*, and it was correct and complete — the defect
was in the *signalling*, which it never covered. `stop()` used to set `mStop` and `notify_all`
without taking the lock, and a worker inside `mCv.wait(lk, pred)` holds the lock while it evaluates
`pred`: setting the flag in the gap between that evaluation returning false and the worker blocking
meant the notify reached nobody and none was ever coming, so the worker slept forever and `join()`
never returned (D-42). `tryConsume` was always safe signalling outside the lock — it changes the
predicate *inside* it, and a worker in that gap is holding the very lock `tryConsume` needs — which
is what made `stop()`, the one signaller that took no lock at all, the only racy one. Guarded by
`ordered_parallel_load_stops_cleanly_midway`, which arms a watchdog **before** the scenario and
repeats it 20 times: the race needs `stop()` to be called with nothing at all between it and
`tryConsume`, so a version that measured the deadline afterwards, or moved `stop()` onto a
`std::async`, passed on the broken code.

### DR-MEM-1 Resident pixels are capped in bytes, and a cold slot is re-decoded (R-MEM-1/2/4)
`EditEngine` keeps two byte-capped LRU pools — `mSourceLRU` (full-resolution linear-float sources)
and `mProxyLRU` (preview proxies) — sized by `setMemoryCaps(sourceBytes, proxyBytes)`
(`engine/EditEngine.cpp`), defaults 800 MB / 1 GB. `touchSourceLRU`/`touchProxyLRU` evict from the
cold end until each pool is under its cap, **skipping the slot being rendered and leaving it in the
list** (popping it would stop tracking it, so it could never be evicted later).

A slot with neither a source nor a proxy at the current preview size is **cold**:
`slotNeedsSource()` says so, `renderPreview()` returns an empty buffer, and
`RenderService::ensureSource` re-decodes the original file through `setSourceLoader(fn)` before the
render. `CosmoService::setDecoderFactory` installs that loader from the same `IImageDecoder` the
project load uses, so the re-decode goes through the host's budgeted `PinnedDecoder` (R-CPU-2c) and
is not a second, unbudgeted path. The loader takes a **path** because it runs on the render worker;
`RenderService::addImage(..., sourcePath)` carries it alongside the slot.

`releaseImage` sets `Slot::released`, which is what `selectImage` refuses — "no source" no longer
means "removed from the session", because eviction now produces that state routinely.

**Measured, not asserted (R-MEM-4).** `AppModel::budget.residentBytes` and `.rehydrations` come from
the worker; `state print` shows them as `engineResidentMB` / `engineRehydrations` (non-stable, like
`budgetPeakDecode`). Worked command and the numbers it produced on the reported case:

```bash
cosmo-cc project /tmp/p120.cmp --print | grep engine
#   engineResidentMB=765
#   engineRehydrations=0            # 120 x 24 MP RAW, 50 s, flat
```

Engine residency measured flat across project size — 739 MB at 8 images, 739 at 16, 765 at 24, 765
at 120 — against 465 MB *per photo* before (1.6 GB for four, 3.7 GB for eight, ~54 GB extrapolated
for 120). Guarded by `engine_memory_is_capped_and_a_cold_slot_is_re_decoded` and
`a_cold_slot_is_re_decoded_through_the_service` in `cosmo_core_tests`, both checked to fail with
eviction disabled. Process peak during a load is now dominated by the decode pool rather than by the
photo count: at 24 images it is 2348 MB at `cpuPercent=25` (3 workers) against 3753 MB at 100%
(8 workers), and the steady state after the load settles to ~0.9 GB whatever the count.

### DR-CPU-1 The budget, and how a percentage becomes a thread count (R-CPU-1, R-SVC-10)
**As of S1 the conversion happens in `ThreadBudget`, once.** `ThreadBudget::total()`
(`core/ThreadBudget.cpp:39-43`) is `clamp((cores * percent + 50) / 100, 1, cores)` — integer
round-to-nearest, never zero, never more than the machine — with `hardware_concurrency()` falling
back to 4 when it reports 0 (`ThreadBudget.cpp:16-20`). Percent is the user-facing unit and a count
is what is enforceable, because no portable per-process CPU-time cap exists across the platforms
cosmo targets and a sleep-based throttle would occupy the cores it is trying to spare. The default is
50, in `AppSettings::cpuPercent` (`core/AppSettings.h:29`), persisted as `cpuPercent=` in
`settings.txt`; a value outside 1..100 falls back to 50 rather than clamping up, in both
`AppSettings::load()` (`AppSettings.cpp:52`) and `ThreadBudget::setPercent()`
(`ThreadBudget.cpp:27-31`), since an out-of-range budget means a corrupt file, not a request for the
whole machine.

`AppSettings::workersFor(percent, cap)` (`core/AppSettings.cpp:14-24`) still exists and still has its
test (`cpu_budget_scales_with_percent`), but it is **legacy**: a pure function that each consumer
called for itself is exactly how the budget came to be applied twice (D-11). It has no callers in the
app any more.

### DR-CPU-2 Where the budget is enforced, and how it is divided (R-CPU-2, R-SVC-10)
**One total, divided — not converted per consumer.** `Host::budget` (`linux_main.cpp:140`) is told
the percentage and the explicit thread count once at startup (`linux_main.cpp:1280-1296`) and again
on every settings change, and it owns the engine's width from then on.

1. **Decode pool** — `ProjectLoader::start` (`core/ProjectLoader.cpp:16-39`) takes its size from
   `ThreadBudget::beginLoad()`, which **reserves** that share for the load's duration;
   `startEntriesLoad` (`linux_main.cpp:642-690`) logs
   `load: <n> entries on <w> decode workers, engine <e> threads (cpu budget <p>% = <t> of <c> cores;
   decode cap 8)`.
1a. **The UI's thread, off the top (R-CPU-2d)** — `ThreadBudget::schedulable()` is
   `max(1, total() - kUiReserve)`, and it is what the pool and the engine divide; `total()` itself is
   never handed out. Before it, `cpuPercent=100` on a 16-core machine gave 8 decode workers and 8
   engine threads — the whole machine — and the thread drawing the window was the seventeenth,
   competing with cosmo's own work for every core it got ("the UI is really lag when loading
   photo"). One thread rather than a share: the UI is single-threaded and cannot use more, and a
   percentage would grow the reservation exactly where it is least needed. Reported by
   `cosmo-cc backends` and by the host's startup line, so the division is readable rather than
   inferred:

   ```
   budget percent=100 total=16 of 16 cores engine=15 decode=8 schedulable=15 (cap 8, engine floor 1, ui reserve 1)
   ```

2. **Engine threads** — `ThreadBudget::apply()` (`ThreadBudget.cpp:75`) is the only call to
   `par::setThreads` for the budget: `engineThreads()` is the whole schedulable share when idle and
   `total - reserved` while a load runs, floored at 1 so an arriving photo can still render a preview
   (R-LOADPERF-3 shows the editor during the load). An explicit CPU-threads choice (2/4/8) wins for
   the engine per R-CPU-2b, and may exceed the budget — a deliberate override, logged rather than
   clamped. `App::applyThreadBudget` is **gone** (S1b): `App::applySettings` (`App.cpp:851-861`) sets
   the preview edge and the GPU preference and deliberately does not touch the engine's width, and the
   Settings dialog's thread controls only report the choice through `onSettingsChanged` — notified
   *before* `mSession.submit()` (`App.cpp:168-183`), so the re-render uses the new width rather than
   the old one. One owner in code as well as in principle.
3. **Nested library parallelism (LibRaw's OpenMP)** — `cosmo_v2::pinNestedOpenMPForThisThread(teamSize)`
   (`OmpPin.cpp`), called **by the decoder, on whatever thread is decoding**. `PinnedDecoder`
   (`apps/cosmo/PinnedDecoder.h`) is the only decoder the host constructs: it wraps
   `NativeImageDecoder`, pins first and delegates, so the pin is a property of decoding rather than
   a hook a call site has to remember. It had been exactly such a hook — `setWorkerInit`, which
   `OrderedParallelLoad` calls per pool worker — and it therefore covered the project load and
   nothing else. The six other decodes (`openImageFile`, the `.cosmo` open and the synchronous
   workspace load, all on the GTK main thread; `cosmo-cc info`, `bench` and the shot renderer) ran
   with a machine-sized team the budget never counted: 4.6 cores and 20 OS threads of 16 at
   `cpuPercent=25`, and 4.5 at 100% — identical, so the setting did nothing to them (D-41). The
   worker hook is still wired as well; a silent failure is worth covering at both ends.

   **Team size comes from the budget, and 1 is only the pool's answer.** A pooled decoder is built
   by `makePinnedDecoder()` with no budget attached and pins to 1 — `decodeWorkers()` workers times
   a team of one is exactly the budget. A decoder that runs alone gets a `setBudget(&budget)`
   (`linux_main.cpp` for `Host::decoder`, `cmdInfo`/`cmdBench` for the CLI) and sizes its team from
   `ThreadBudget::total()`: with no outer parallelism there is nothing to oversubscribe, and pinning
   it to 1 made opening a 24 MP ARW take 1.85 s against 0.79 s at *every* budget — insensitivity to
   the setting in the other direction. Measured after the fix: `info` is 3.26 cores / 8 threads at
   25% and 4.71 / 20 at 100%. `ompPinUserOverride()` reports a user's own `OMP_NUM_THREADS`, which
   outranks both — the previous pin called `omp_set_num_threads(1)` unconditionally and overrode
   them, against (c)'s own "an explicit user value still wins". It resolves
   `omp_set_num_threads` with `dlsym(RTLD_DEFAULT, …)` / `GetProcAddress` over the loaded OpenMP DLLs
   (`OmpPin.cpp:19-45`), so nothing links OpenMP and the pin is a no-op where LibRaw has none.
   `ompPinStatus()` is logged at startup, because the previous mechanism was assumed rather than
   checked: **`g_setenv("OMP_NUM_THREADS", "1", FALSE)` in `main()` never worked at all** — libgomp
   parses the environment in a load-time constructor that runs before `main`, so the assignment was
   read by nobody (D-12, proven by `core/tests/fixtures/omp_env_order.c`). The thread count is a
   per-thread ICV, which is why it must be set on the worker rather than once at startup.

**Measured, not asserted (R-CPU-4 as amended).** `ThreadBudget::producerEnter/Exit` keep
`peakDecode()`, a lock-free high-water mark of producers inside their work at once, and the load's
completion logs it next to the allotment. Alongside it, `cosmo_v2::ompPinnedThreadCount()` is the
number of **distinct threads the nested-team pin actually bound** — reported by `cosmo-cc backends`,
by `cosmo-cc info` (where a 1 says that lone decode's own thread was pinned; it read 0 before D-41),
and by the host on `LoadFinished`. A count is the right measurement rather than an OpenMP team size
because it behaves identically on hosts whose LibRaw has no OpenMP at all — which is precisely where
D-41 hid for five days. Guarded by `every_decoding_thread_is_pinned` in `cosmo_core_tests`, checked
to fail on the pre-fix code.

### DR-SVC-10 What the division actually measures (R-SVC-10, R-CPU-4)
Two tests in `cosmo_core_tests`. `one_budget_is_divided_not_duplicated` asserts, for cores ∈
{2,4,8,12,16,24,32} × percent ∈ {1,25,50,75,100}: an idle engine gets the whole budget; a load's pool
is ≥1 and ≤8; the engine keeps ≥1 during the load; **decode + engine ≤ total** (the two floors are
the only slack, and only when the whole budget is one thread); the engine is restored afterwards; an
explicit count overrides Auto. It fails on the pre-S1 arithmetic at exactly that assertion.
`project_load_peak_never_exceeds_its_pool` runs an 18-entry load — the reported case — through a
sleeping fake decoder at 25% of 24 cores and asserts results arrive in entry order, thumbnails were
built on the workers, the per-worker hook ran once per worker, `peakDecode() <= pool`, and
`peakDecode() + engineDuringLoad <= total`. Measured on this host (24 cores, real RAF files, real
LibRaw): 25% → pool 5, peak 5, 4.51 cores mean = **19% of the machine**; 100% → pool 8 (the cap
binds), 6.05 cores mean = 25%.

### DR-SVC-1 The service, and what a front end may do (R-SVC-1/2/3/4)
`CosmoService` (`core/service/CosmoService.{h,cpp}`) owns the application: the edit session
(borrowed in S2, see §2.4e of `detailed_design.md`), the project load, the export pass,
settings, recents and the group tree. Its whole interface is `dispatch(Command)` /
`dispatchText(line, err)` / `pump(nowMs)` / `model()` / `subscribe(sink)`. The GTK host no
longer contains a load: `onServiceEvent` (`linux_main.cpp:548-644`) translates the event stream
into App's animation calls and decides nothing, and `startProjectLoad`/`startImportLoad`
(`linux_main.cpp:646-664`) build a `Command` and dispatch it. `onTick` pumps the service once
per frame, unconditionally (`linux_main.cpp:1042-1052`) — the old code added and removed a
dedicated 15 ms GTK source per load, and a service that is always pumped cannot forget to be.

Two App entry points exist for the adapter and are deliberately narrow: `registerThumb(slot)`
(the filmstrip's thumb pool is indexed by slot, so it must be fed in lockstep with attachment)
and `syncFromSession()` (re-push the panels when a *command* changed the edit state from
outside the widgets — a script, or an agent on the control socket). Screen ownership stays with
App in S2 because it drives the transition phases, which are presentation; S4 makes
`AppModel::screen` authoritative.

### DR-SVC-2 One grammar, generated from one struct (R-SVC-2/5)
`parseCommand`/`formatCommand` (`core/service/Command.cpp:92-330`) are the only parser and the
only formatter, and `formatEvent` (`core/service/Event.cpp:35-70`) is the only event
serializer. Verified by `command_text_roundtrips`, which asserts `format(parse(x))` re-parses to
the same kind AND is a fixed point for all 23 documented lines, that a blank/`#` line is a
successful no-op while garbage names its error, and that `"quoted names"` survive.

### DR-SVC-3 A project opens with no UI at all (R-SVC-1/2/3)
`service_opens_a_project_with_no_ui` builds a 7-entry `.cmp` (one group, five decodable images,
one missing), dispatches `project open`, pumps at a fixed 16 ms tick, and asserts: the loading
surface appears, the editor is reached, five images attached, the group is the parent of the
images, the missing one reads `failed` and not `pending`, the budget resolved to 2 of 8 cores at
25%, and the event stream contains `project.opening`, `entry.decoded`, `entry.failed`,
`load.finished decoded=5 total=7`, `project.opened` and `screen.changed editor`. No window, no
Artboard, no click — which is what D-6 made impossible and what let D-11/D-12 ship unmeasured.
`commands_drive_the_session` covers select/set/undo/redo/next/prev/bypass/group/settings/screen/
save plus rejection, each asserted against the model.

### DR-SVC-8 The control socket (R-SVC-8)
`cosmo --control <path>` opens a `cosmo_v2::ControlChannel` (`apps/cosmo/ControlChannel.{h,cpp}`)
— a non-blocking `AF_UNIX` listener polled from the frame tick. `--control` is pulled out of argv
before `openPaths()`, or the socket path would be treated as a photo to open
(`linux_main.cpp:1329-1344`). The channel moves lines and nothing else: no parsing, no dispatch,
no service knowledge, which is what keeps R-SVC-5's single codec true. Events reach clients through
a second `subscribe()` sink that broadcasts `formatEvent(e)` — the identical line the log gets.

`pollControl` (`linux_main.cpp:1052-1085`) parses each line with the one parser and dispatches it
into the SAME `CosmoService::dispatch` a click produces, on the UI thread between frames, so there
is no locking and an agent-driven change is indistinguishable from a clicked one. Two kinds are
answered by the host rather than the service, because only the caller knows where to print and who
owns the loop: `state print` (framed by `[evt] state.begin`/`state.end`, since `formatModel` is
multi-line) and `wait`, which is the client's own loop.

Liveness is time-based, not size-based: a client is dropped after 120 consecutive frames (~2 s) in
which its pending output did not shrink by a byte, plus a 16 MB hard cap as a memory bound. A
byte-cap alone drops healthy clients, because 6000 events in 4 ms outruns any peer momentarily.
Reads are capped at 256 KB per client per frame and accepts at 8 per frame — "non-blocking" is not
"bounded", and an undrained read loop would freeze the window without one blocking call.

`cosmo-cc attach <socket> [--script f] [--watch]` is the client (`cli/main.cpp`, `cmdAttach`) and
the only subcommand that builds **no** service — everything else in `cosmo-cc` *is* an application,
this one is a terminal on somebody else's, which is the asymmetry that keeps pixels in the process
that owns them. `wait <event>` is handled client-side because a wait is a property of the caller's
loop. It exits non-zero if any command was rejected or a `wait` timed out, so a script that
half-worked fails a build instead of looking fine. A command's events arrive *after* the send, so
ending the loop when the script ends drops every response to the final commands — including the
`state print` that was the point of the run. **AMENDED (R-ASSIST-3, 2026-11-04):** it used to stop after
600 ms of stream silence, which dropped the answer to a `snapshot` whose first render took longer; the
script now ends with `ping attach-<pid>`, the pong (not printed) says every line was handled, and only
then does the 600 ms drain for trailing frames start. An older cosmo's refusal of `ping` counts as the
pong.

**Verified live** on the reported 18-RAF project: the GUI was driven entirely over the socket
through `settings set` → `project open` → `wait load.finished` → `select next` → `set exposure=0.8`
→ `state print`, returning `load.finished decoded=18 total=18`,
`info load.peak decode=5 engine=6 budget=6`, `selection.changed node=2 slot=1`,
`params.changed exposure`, and a model dump reading `imageCount=18 currentSlot=1 canUndo=1`. A
window capture confirmed the UI followed: `DSCF5194.RAF (2/18)` in the top bar, the Exposure slider
moved, 18 thumbnails in the filmstrip. Repeated through `cosmo-cc attach` with a longer script —
`select next` twice, `set exposure=1.4 temp=7800`, `undo`, `state print --stable` — returning
`selection.changed node=2 slot=1` then `node=3 slot=2`, `params.changed exposure,temp`,
`history.changed current=0 nodes=2 label=Open`, and a dump reading `currentSlot=2 canUndo=0
canRedo=1`. The window showed `DSCF5288.RAF (3/18)` with Exposure back at 0, the undo having
landed.

**Windows is a deliberate stub**: `open()` returns false with a reason, so `--control` reports
itself unavailable at startup rather than hanging later. An overlapped named pipe is a few hundred
lines whose failure mode is a hung UI thread; `PIPE_NOWAIT` is not a shortcut because it silently
drops data when the buffer fills. The header records both routes, and notes that Winsock `AF_UNIX`
(Win10 1803+) would make the POSIX branch nearly portable as-is.

### DR-SVC-2a The view's outbound channel, and what still bypasses it (R-SVC-2)
`App::onCommand` (`App.h`) is the seam a widget or shortcut uses to ask for a behaviour the
service owns; `emitCommand()` returns false when no service is wired, which is how a bare `App`
in `cosmo_widget_tests` keeps working. Five route through it today — `undo`, `redo`,
`deleteSelected`, `renameGroup`, and the filmstrip's `onSelect` (DR-SVC-2c) — each falling back to
the direct session call only when unwired. `linux_main.cpp` wires it to `CosmoService::dispatch`, so a menu item, a keyboard
shortcut and a line on the control socket are one path.

**What still bypasses it, stated as a number because "the UI contains no logic" is otherwise
unfalsifiable:** `widgets/RightColumn.cpp` makes 60 direct `EditSession`/`EditParams` accesses
and the host makes 2 `svc->session()` calls. Both must reach zero for S to be done
(`service-architecture-proposal.md` §5). Note that counting `mSession.` in `App.cpp` measures
nothing, since a converted method keeps its fallback — see `PROGRESS.md` S4b for why that metric
was replaced.

### DR-MEM-2 The load fills the browse cache, and the caches are sized from the machine (R-MEM-5)
**The proxy is built at ingest, and no full-resolution source is kept for it.**
`EditEngine::addImagePreviewOnly` (`engine/EditEngine.cpp`) downscales straight from the encoded
bytes into the linear-float proxy in ONE fused pass — `downscaleEncodedToLinear`, which is
`downscaleLinear`'s box filter with `fromEncodedBytes`' sRGB LUT folded into the accumulation, so
the arithmetic is identical and the 387 MB intermediate is never allocated. `RenderService`'s worker
uses it for any image that has a **source path** behind it (an image with no file cannot be
re-decoded, so it keeps its source and takes the old path).

Before this, the proxy was built lazily by `ensurePreviewProxy` — i.e. only for a photo the user had
already *visited* — so after a load nothing was cached at all and the first hop to each photo paid a
fresh ~1 s LibRaw decode (D-44). Averaging happens in linear light, per sample, because that is the
engine's standing invariant and the reason the conversion cannot be hoisted out of the inner loop.

**The caps come from the machine.** `apps/cosmo/PixelBudget.h` (host layer, because it is a platform
call) reports physical RAM and returns ~1/12 for sources and ~1/5 for proxies, floored at 256 MB /
512 MB and capped at 4 GB / 8 GB. Both hosts apply it through the existing `setMemoryCaps`. Proxies
get the larger share because they are what browsing touches — a proxy is ~14x smaller than its
source, so the same bytes buy fourteen times as many photos that are instant to step onto. On a
27.7 GB machine that is 2.3 GB / 5.6 GB, which holds ~210 previews at 1600 px.

Measured on the reported case — 120 real 24 MP ARWs, `preview_hop_latency.cpp`:

```
                       BEFORE                              AFTER
walking the rack   8 of 10 hops re-decoded             0 of 10
                   cold ~1.8 s / warm ~0.65 s          uniformly ~0.62 s
resident           765 MB                              3079 MB (120 proxies, under a 5.6 GB cap)
load, 120 photos   50 s                                65 s
```

The trade is explicit: ~2.3 GB more resident and ~15 s more load, in exchange for removing a ~1 s
re-decode from nearly every photo switch for the rest of the session. The load cost is the fused
downscale running on the render worker, which holds **one** engine thread while a load is in flight
(R-CPU-2) — moving it onto the decode pool, where the thumbnail is already built (R-LOADPERF-2), is
the follow-up recorded in `PROGRESS.md`.

**`frame.ready` now reports what it cost** — `ms=`, and the word `rehydrated` when a cold slot had to
be re-decoded (`RenderService::Frame::ms/rehydrated` → `CosmoService.cpp`). The field existed and
`formatEvent` already printed it when non-zero; nothing ever set it, so a 250 ms hop and a 2537 ms
one were the same line and the user had to notice the difference by feel:

```
[evt] frame.ready slot=1 width=1600 ms=751.821
[evt] frame.ready slot=5 width=1600 ms=652.89
```

Guarded by `walking_a_rack_that_fits_the_cap_never_re_decodes` — twelve photos, two full walks, and
the decode count must not move past the load's — checked to fail with the preview-only ingest
removed.

### DR-SVC-2d Selecting a photo is a Command, including while a project is loading (R-SVC-2)
`Filmstrip::onSelect` used to call `EditSession::selectNode(cell, shift, ctrl)` straight through
(`App.cpp:100`), so a click on a photo emitted no `Event`, wrote no log line, and no second front
end could see or script it — which is exactly how it read to the user: *"when photo is loading,
select another photo doesn't work (it don't send even to the core)"*. The core half had always
worked (`selecting_a_pending_image_keeps_the_stage`); the command did not exist.

The lambda now translates the filmstrip's **cell index** — its own private language — into the
**node id** the grammar speaks, and emits `Command::Kind::Select`. `emitCommand` returns false when
no service is wired above (a shot rig, a widget test) and the direct call remains as that fallback,
the same transitional idiom `RightColumn` uses.

Multi-select had to go into the grammar with it: the filmstrip could always ctrl-click and
shift-click, and under R-SVC-2 a behaviour a front end can reach that no `Command` expresses is a
hole in the enum rather than licence to reach past it. `select <node> [add|range]` — a bare word,
matching `bypass <node> on|off`, not a `--flag` — carried in `Command::name`, dispatched through
`EditSession::selectNodeById(node, add, range)`. That function now only calls `navigateToGroup` when
the node is in a *different* group, because a range extends from an anchor that is a cell index in
the current group and navigating first would move the anchor out from under it.

`CosmoService` keeps `selectImage(slot)` only for the plain single-select case: a modifier, or a
photo that is still decoding and therefore has no slot, goes by node id.

```bash
cosmo-cc run --script sel.txt --watch      # dispatched while the load was still running
#   [cmd] select 7
#   [evt] selection.changed node=7 slot=-1     <- slot=-1: still decoding, and it still worked
#   [cmd] select 3 add
#   [evt] selection.changed node=7 slot=-1
echo "select 2 sideways" | cosmo-cc run -
#   cosmo-cc: select: expected add|range, got 'sideways': select 2 sideways   (exit 1)
```

Guarded by `selection_reaches_the_service_during_a_load` (dispatches mid-load, asserts the model
moved *and* that a `selection.changed` event was emitted, plus `add` and a rejected modifier) and by
the two new lines in `command_text_roundtrips`. Checked to fail with the modifier handling removed.

### DR-SVC-2b What needs a command, and what `set` already reaches (R-SVC-2)
Worth stating because it was got wrong once from reading: **`set` already addresses every scalar,
every curve, the colour mixer and colour grading**, because `EditParamsIO` names them —
`set curve=0,0;0.5,0.62;1,1`, `set mixer0=…`, `set grade0=210,18,-4`,
`set rotation=1.5 balance=12 remapEnable=1`, `set mask=<blob>` (which **appends**). A new
adjustment is therefore shell-reachable the moment it round-trips through the params codec, with
no command work at all.

The one thing the codec cannot express is addressing an existing mask **by index**, so
`Command::MaskSet` / `MaskDelete` exist for exactly that (`CosmoService.cpp`, the `MaskSet` case):
`mask set <i> feather=0.42 inverted=1 adjust.exposure=0.75`, `mask delete <i>`, with geometry
(`cx/cy/rx/ry/x0/y0/x1/y1`), `type`, and the twelve `adjust.*` fields. An out-of-range index is
rejected by reason — `mask: no mask 9 (have 1)` — rather than clamped, because silently editing a
different mask than the caller named is worse than refusing.

### DR-SVC-9a Every command kind has a grammar (R-SVC-9)
`every_command_kind_has_a_grammar` pairs each of the 22 `Command::Kind` values with a
documented line, asserts the line parses to that kind, that no kind is listed twice, that all
22 are covered, and that `commandNames()` has exactly 22 entries. `kKindCount` is asserted
against the table's size, so **adding a Kind fails this test until its parser rule and its
documented line exist** — without which the struct path would work while the CLI and the
control socket could not reach the behaviour, which is the divergence the architecture exists
to prevent.

### DR-HOME-11a The recents header row shares one line (R5 / R-SCALE-3)
The header holds a title block (clock glyph + `Recent Projects` + the visible count) and a search
field on one row. Both used to be positioned independently — the field pinned right at a fixed
168 px, the title drawn from the left knowing nothing about it — so at the minimum window width the
title ran straight under the box. Two things cannot both be fixed on one row.

The title is the more important, so it is measured first and the field takes what is left:
`searchRect()` starts at `max(titleEnd + 12, W - pad - 168)` and keeps `max(72, W - pad - x)`. When
even that floor does not fit, `headerTitle()` gives up the long form and returns `Recent` rather than
the field disappearing. `titleBlockW()` measures with the same `estimateTextWidth` the paint draws
with — a box measured one way and drawn another is how the overlap got in. `minContentWidth()` now
sums the header's own floor as well as the grid's and takes the larger, so a future sidebar or title
change moves the minimum instead of breaking the row.

Found by rendering the launcher at `App::minPhysical*` for each screen scale. Guarded by
`homeHeaderTitleNeverRunsUnderTheSearchField`, which **sweeps** every width from the published
minimum to 2200 px (the failure is a threshold, so a spot check at the minimum proves nothing about
the widths either side) and asserts one verdict per property rather than one per width; it also
requires that all three responses — long title, short title, shrunken field — actually occur
somewhere in the range, so the test cannot pass because a branch is unreachable.

### DR-SVC-12 One bind, driven by `revision` (R-SVC-12, D-35)
`App::render()` opens with `bindIfStale()`: if `mSvc.model().revision != mBoundRevision` (or a
first-frame/dirty flag is set), `bindViewToModel()` re-reads the snapshot and writes every displayed
value; otherwise it costs one compare. `bindViewToModel()` is the old `syncControlsToSlot()` body,
unchanged in what it pushes — the change is *when* and *how often* it runs, and that nothing else
decides.

`syncControlsToSlot()` survives as the dirty-marker its fifteen callers already spell, and it does
two things: `mSvc.refreshFromSession()` then set the flag. The refresh is the load-bearing half —
those callers reach it having mutated `EditSession` directly (`selectNode`, `navigateToGroup`,
`jumpToHistory`, `applyPreset`, `createGroupFromSelection`), so without it the view would be filled
from a snapshot still describing the previous edit target, which is D-35 exactly.

`App::boundRevision()` is public so the contract can be asserted in both directions:
`panelsFollowTheEditTarget` requires the bound revision to advance when the model moves **and to
stand still when it has not** — a bind that ran every frame would fight the user's hands on a drag.

Verified end to end with the real window driven over the socket: two images given different curves,
then selected in turn, and the panel logged
`setCurves REPLACES [3] …0.750,0.200… -> [3] …0.250,0.700…` on each move; the same for a group and
its child, which is the "even the group" half of the report.

**Still owed:** `App.cpp` holds ~95 `mSession.` calls. The dozen mutations are correct now because
they funnel through one function that announces, but each should be a `Command` — at which point
`refreshFromSession()` loses a caller, and when it loses the last one it goes too.

### DR-SVC-5a Refresh before you emit (R-SVC-5, D-34)
**Invariant: `refreshModel()` runs before every `emit()`.** A listener reads `model()` from inside
the callback — the GTK host re-seeds the right column from it on `ParamsChanged` — so an event
delivered against a stale model hands the view the value it has just replaced. `applySetFields` was
one of three sites that emitted first (`applySettingsFields` and the export finish were the others,
latent because both write straight into `mModel`); every other handler in the file already had the
order right. Now all of them do, and the `Set` case no longer refreshes a second time, so one place
owns the ordering.

This is **D-13 one step on**: that one was *announce before mutating* (the view cleared state the
load was about to fill); this one is *refresh before announcing*. Both reduce to: an event and the
state it describes must be consistent at the instant it is delivered.

Guarded by `an_event_sees_the_model_it_describes`, which asserts the invariant from **inside** the
handler — the only place it can be observed, since every after-the-fact check of the model passes on
the broken code.

### DR-UI-LOG-1 The widget layer has a trace, and the host owns the sink (§7)
Widgets cannot include `Log.h`: it is a host facility (OS I/O, GLib, `ProjectStore` for the default
path) and `cosmo_widget_tests` deliberately links neither GTK nor `cosmo_core`. So
`widgets/WidgetLog.h` declares a sink — one function pointer, one level, one category — and
`linux_main.cpp` installs a lambda forwarding to `CLOGD(Ui, …)`. `WLOG(...)` checks the pointer
before formatting, so a run without `--debug` pays one load and a branch. `cosmo_widget_tests`
compiles `WidgetLog.cpp` (no dependencies) and leaves the sink null.

`App::pointer` logs every gesture with its **logical** point and the UI scale (`[input]`), which is
§7's headline line: a press whose coordinates are not what the reporter thinks answers most
dead-control reports, and the scale makes a mis-scaled coordinate obvious. `CurvePanel` traces its
whole decision chain — gesture in, hit-test result with the distance to the node it grabbed, the
grab offset, each drag's raw and grab-corrected pointer, what it emits, and **what is pushed back
into it** by `setCurves` / `setReferenceCurves`. That last pair is what found D-34: the panel being
re-seeded is invisible from outside, and it is where an edit can be destroyed.

Run it with `COSMO_LOG_LEVEL=debug COSMO_LOG_CATEGORIES=ui,input` or `--debug`.

### DR-SVC-2c The dump prints BOTH the effective and the own params (R-SVC-9)
`state print --params` prints `params:` — `AppModel::params`, the **effective** value the engine
renders — and now also `ownParams:` — `AppModel::ownParams`, what the panels edit and what `set`
writes — whenever the two differ (with no ancestor groups they are equal and a second identical
block is noise).

Printing only the effective one is how a whole family of defects hid. D-28, D-31 and D-32 all turn
on the own-vs-effective distinction, and every one of them had to be diagnosed by hand-reasoning
about which of the two a number was, because the dump could not say: a 33-point curve in a dump next
to a panel reporting `pts=2` looks like a contradiction until you know one is a composition of the
other. `hasEditTarget` gates it, so a dump with nothing selected does not invent an empty block.

### DR-SCALE-1 `AppSettings::uiScale` — the persisted screen scale (R-SCALE-1)
`int uiScale = 100`, percent, in `core/AppSettings.h` beside the four engine preferences. Percent
rather than a double because `settings.txt` is plain `key=value` text a person may edit and "90"
cannot round-trip wrong the way "0.8999999" can. `AppSettings::uiScales()` is the one list of legal
values — `{75, 90, 100, 125, 150, 175, 200}` — and `clampUiScale(p)` snaps to the nearest, applied on
**load**, so a hand-edited or corrupt value becomes a scale the app has actually been laid out and
rendered at rather than being range-checked into something arbitrary.

The range runs both ways because "small screen" is two different problems. 75 / 90 are for a screen
small in **pixels** (a 1366x768 panel cannot show the editor's three columns and a usable canvas at
the Figma sizes, so the shell is drawn smaller to fit). 125 through 200 are for a screen small in
**inches** but dense (a 7-inch 1920x1200 panel has pixels to spare and controls too small to hit, so
the shell is drawn bigger). 200 is the top because it is what makes such a panel usable and its
window minimum, 1168x932, still fits one.

Reachable from a script as `settings set uiScale=N` (the existing `SettingsSet` grammar needed no
new command) and readable in a dump as `settingsUiScale=`. `CosmoService::applySettingsFields`
stores and echoes it and **acts on nothing** — the only settings key with no engine call beside it,
because what it scales is the view's layout and R-SVC-3 forbids the service to know that exists.

Guarded by `settings_roundtrip_and_survive_a_bad_file`: the value survives a restart, a file that
predates the setting renders at 100, `uiScale=83` loads as 90, `uiScale=1000` loads as 125 (snapped
to the largest, not through it), and every offered scale is a fixed point of the snap.

### DR-SCALE-2 One transform, one coordinate system (R-SCALE-2)
`App` owns `mUiScale` (percent) and keeps **two** sizes: `mPhysW/mPhysH`, what the window last
reported, and `mW/mH`, the **logical** box every widget lays out in — `physical / scale`, floored at
`minLogical*`. Three members carry the whole feature:

- `rootTransform()` = `Transform::scaling(s, s)`, installed **everywhere** the render path used to
  install `Transform::identity()` (ten sites in `App.cpp`) and passed as the parent transform to
  every `render` / `renderOverlay` call. Both halves are required: `Segment::renderContent` computes
  `parent.mul(localTransform())` and calls `setTransform(world)`, and `setTransform` is **absolute**
  — which is also the reason the scale cannot live in the GTK layer as a `cairo_scale`, since the
  first identity reset inside `App` would wipe it.
- `toLogical(x, y)` = the inverse, applied once at the top of `pointer()` and `wheel()`. No widget
  hit-tests in physical pixels, because none of them ever sees one.
- `setUiScale(percent, animate = true)` sets the **target** and eases the **drawn** scale to it.

**The scale eases (R-SCALE-2a / R-G-1, D-29).** `mUiScale` is the target — a preference is a number,
not a motion, and `uiScale()` reports it — while `mScaleAnim` (an `AnimatedProperty`, `kScaleAnimMs`
= 260, `EaseOutCubic`) carries what is drawn. `scale()`, and therefore `rootTransform()` and
`toLogical()`, read the eased value; `App::render` ticks it and, **while it is moving**, calls
`applyLogicalSize()` every frame so the logical box and every widget's layout are re-derived from
the eased scale. Deriving them once at the start would animate the transform and leave the panels at
the old size — the shell would zoom and its contents would not, which is worse than a snap.
`minPhysical*` deliberately uses the **target** scale, so the window's minimum does not wobble
mid-tween. `applySettings` passes `animate = false`: the startup apply has no previous scale to
travel from and a tween there is an entrance nobody asked for. `drawnUiScale()` is public because the
difference between it and `uiScale()` mid-tween is the only thing that can tell an eased
implementation from a snapping one, which is what `cosmo_ui_tests` asserts.

No widget reads the scale and no constant is multiplied at its use site — a per-widget factor is how
a layout acquires two truths. `App::applySettings` sets it before the first render. The splash is
scaled the same way in `linux_main.cpp` (its Segment keeps the 420x260 design size; the window is
sized `x scale`).

`linux_main.cpp` bridges the control socket to the view: on `Event::Kind::SettingsChanged` it
compares `svc.model().settings.uiScale` with `app.uiScale()` and applies the difference. Needed
because the service deliberately does nothing with the value (DR-SCALE-1) — without the bridge
`settings set uiScale=125` would change the stored number, print it in a dump and leave the window
untouched, which is worse than not having the command.

### DR-SCALE-3 The minimum window, and the rail that folds before the canvas (R-SCALE-3)
`App::minLogicalWidth/Height()` are the shell's floor, and they take the **larger** of the launcher's
and the editor's needs. The launcher's has been summed from its own anchored blocks since D-26; the
editor's never existed, which is how the photo canvas could be dragged to 64 px wide with the rail
still open. The editor's floor is `RightColumn::kWidth + kMinCanvasW` wide (324 + 260) and
`TopBar::kHeight + kMinCanvasH + Breadcrumb::kHeight + Filmstrip::kHeight` tall — the fixed rows that
cannot be given up. `App::kMinCanvasW/H = 260x220` is the one place the canvas's floor is written.

Enforcement is the **window**, not the layout code: `applyWindowMinimum()` in `linux_main.cpp` asks
GTK for `minPhysical* = minLogical* x scale`, and re-asks on every scale change, so a bigger scale
requires a bigger window instead of quietly breaking. Across the seven offered scales that is
438x350 / 526x420 / 584x466 / 730x583 / 876x699 / 1022x816 / 1168x932.

**A scale the display cannot honour is offered disabled.** 1168x932 does not fit a 1366x768 panel,
so with the range reaching 200% it is no longer true that every scale fits every screen. The host
reports the monitor **work area** (`gdk_monitor_get_workarea` — a dock or a title bar is height the
window will never get) via `App::setDisplaySize`; `App::scaleFitsDisplay(pct)` is the rule, and
`openSettingsDialog` turns it into the single `maxScale` the dialog needs — one number suffices
because the constraint is monotonic, the logical minimum being fixed. Chips above it draw at 0.4
alpha and ignore clicks, exactly as the GPU row's "On" does with no backend, and the row label gains
`, up to N% here` only when there is a cap. A display size of 0 means "unknown" and disables nothing,
so a headless harness sees the full range; the host logs which of the two happened, because "every
scale is offered" and "we could not find out" look identical in the dialog and only one of them means
a 200% chip is safe to click. `setSize` still clamps, for the cases the host cannot hold (a tiling WM, an offscreen
harness, `--size` below the minimum): a shell drawn slightly cropped is usable, one that refuses to
size is not.

**The rail folds before the canvas does.** Two flags, and the distinction is the point:
`mRailWanted` is the user's intent and only `toggleRail` changes it; `mRailOpen` is what the window
can afford and is **derived** every `layout()` as `mRailWanted && roomForRail()`. It eases both ways
through the observable the toolbar toggle already drives (R-G-1), and `Observable::set` early-returns
on an unchanged value so deriving it every frame starts no animation. Keeping only the effective
flag — the first version — meant a window dragged narrow and then wide again had thrown the user's
choice away and they had to hunt for the toggle.

Shots: `scale-{75,90,100,125}-{home-min,editor-min,settings-min}` render each screen at exactly
`minPhysical*` for its scale — the smallest window that scale permits, and therefore the frame where
three fixed columns and a floor-bound canvas have the least room to disagree — plus
`-editor-1280x800` to show what the setting is for. All fixture-free, so they run in
`cosmo_shots_headless`. `settings-min` in particular proves the dialog that sets the scale never puts
its own Done button off the bottom edge.

### DR-SETTINGS-1a The dialog's chip rows wrap (R5/R6, D-30)
Seven scale chips at ~52 px do not fit a 324 px card interior, and the old `chipRects` laid chips on
one unbounded line — so they would have run off the card's right edge, silently. Chips now **wrap**
at the card's inner width and each row's height follows: `rowBlockH(row) = kLabelH + 6 + lines *
kChipH + (lines - 1) * kChipRowGap`, `blockTop` sums the previous rows rather than multiplying a
constant, and `cardRect` sums all of them — so the card grows only as much as it needs (366 -> 430 px
for five rows, one of them wrapped 5 + 2) and cannot clip its own Done button. Generic, so the next
long row is already handled.

One walk serves both questions: `layoutChips(row, left, top, out)` returns the line count and, given
an origin and a vector, also fills the boxes. That split is load-bearing — see **D-30**: the first
version had the measure path (`rowLines` → `chipRects`) ask `cardRect()` for its wrap bound, and
`cardRect()` needed `rowBlockH` → `rowLines`, so "how big is the card" and "where do the chips go"
each waited on the other and the dialog crashed the moment it was drawn. The wrap bound is `kCardW`,
a constant; only the chips' absolute positions need the card's position.

### DR-TEST-1 `TestMain.h` — a red suite reports red, on both hosts (R-TEST-1, R-TEST-2)
`apps/cosmo/core/tests/TestMain.h` — `testMainInit()`, called first in every suite's `main()`.
Unbuffered `stdout`/`stderr` on every platform (`TestMain.h:65-66`), so an assert's message reaches
a redirected pipe before the process dies and a mid-suite crash does not swallow the lines saying
how far it got. On Windows additionally
`SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX)`
(`TestMain.h:71`) and a `SIGABRT` handler that prints one line and calls `std::_Exit(3)`
(`TestMain.h:52-58,81`).

**Why a signal handler and not `_set_abort_behavior`** (D-40): msvcrt declares `_set_abort_behavior`
unconditionally in `<stdlib.h>` but `libmsvcrt.a` exports no such symbol — it lives only in the UCRT
import library — so on the MSYS2 MINGW64 toolchain the call compiles and then fails at **link** time
with `undefined reference to __imp__set_abort_behavior`. `abort()` raises `SIGABRT` on both CRTs, and
a handler that does not return never reaches the CRT reporting path that stalls, so one code path
covers msvcrt and UCRT with no `#if` on the CRT at all.

The header also **undoes what `<windows.h>` leaks** (`TestMain.h:39-41`): `WIN32_LEAN_AND_MEAN` and
`NOMINMAX` going in, then `#undef near` / `far` / `small` coming out. It is included by
`widgets/tests/widgetTests.cpp:33`, which declares `bool near(double,double,double)` at line 82 — the
empty `near` macro turned that into `expected unqualified-id before 'double'`, a diagnostic that
names neither the macro nor the header.

**Verified on MSYS2/MINGW64**, which is what D-10 left outstanding and D-40 turned into a build
failure — a probe including this header, with one deliberately failing `assert`:

```
compile exit=0
run exit=3  elapsed=0.18s
stdout: [PASS] a test that passes
stderr: Assertion failed: 1 == 2 && "the deliberate failure", file d36_probe.cpp, line 7
        [abort] assertion failed — exiting 3
```

so the passing output, the failure message, a prompt return and a non-zero exit all survive
redirection. **Guarded by the build itself**: `cosmo_widget_tests` declares `near` and includes this
header, so the macro leak cannot come back without breaking a target that is always built.

### DR-UITEST-1 `cosmo_ui_tests` — assertions over the assembled app
A ctest target (`apps/cosmo/tests/ui/uiTests.cpp`) that builds the real `App` over a real
`CosmoService` from `COSMO_APP_NOMAIN`, with no display and no window, and drives its clock through
`render()` into an `artboard::RecordingTarget`. It exists because of **D-29**: R-G-1's compliance
clause says a snap is ruled out by comparing frames, not by reading code, and `cosmo_widget_tests`
cannot do that — it builds widgets in isolation, with no App, no service and no clock. Same
libraries as `cosmo_shots`, for the ODR reason that target's comment records.

Covers today: `scaleChangeIsAnimatedNotSnapped` (the drawn scale passes through several values
strictly between old and new, the logical size changes on those same frames, and it arrives exactly
on target), `theStartupScaleDoesNotAnimate`, and `everyScaleLaysOutAtItsOwnMinimum` (at each offered
scale, size the window to `minPhysical*` and require the logical box to meet the published floor and
`CenterStage` to keep `kMinCanvasW`). The last uses `findSegmentByType` from `UiDump.h` to name the
widget rather than indexing a child list whose order is a layout detail.

### DR-SVC-11 `ui dump` — the view as text (R-SVC-11)
`apps/cosmo/UiDump.{h,cpp}` walks an `artboard::Segment` and prints one line per node: demangled
type (RTTI, so a widget cannot forget to declare a name it then lets rot), **world** rect (a local
x/y says nothing once a parent has moved), size, `opacity`, `visible`, an explicit `SHOWN=no` when
`isFadedOut()`, plus hover / disabled / clip and the child count. `--json` emits the same fields as
an array, `--visible` prunes faded subtrees (off by default — *why is it not showing* is the
commonest question and a filter that hides the answer is worse than a longer dump), `--depth N`
truncates.

`App::uiRoot(name)` / `App::uiRootNames()` expose **two** roots, because there really are two: the
editor tree and the home screen are drawn by different branches of `render()` and neither contains
the other, so a single "the root" accessor would silently return half the UI. The **splash** is
dumped by the host, which owns it — it lives in its own borderless window and is in neither App
root. `--root` selects one; the default dumps all three; a root that does not exist right now
answers `ui-root <name> (absent)`, which is itself the answer to "has the splash gone yet".

`UiInspectable` (`apps/cosmo/UiInspectable.h`) is the opt-in escape hatch for widgets that paint
themselves: one virtual returning a line of `key=value`, found by `dynamic_cast` (affordable — the
dumper already uses RTTI). Cosmo-side rather than a virtual on `artboard::Segment` because
debugging cosmo is not a general UI engine's job, and `core/Artboard` is a submodule whose every
change costs a second commit. `SplashScreen::uiDetail` is the first implementor and is what turned
DR-SPLASH-5's invisible progress bar from a suspicion into a timeline.

Host-side in `pollControl`, framed `[evt] ui.begin` / `[evt] ui.end` for line-oriented clients,
exactly like `state print` and for the same reason (R-SVC-3). `cosmo-cc` headless answers
`(no view attached)` and exits 0, so one acceptance script runs through both front ends without
branching on which it is.

### DR-SVC-9 Two front ends, one state (R-SVC-9)
`two_services_dump_the_same_state` runs the same command sequence twice — once pumped 120 extra
frames, standing in for a GUI that has animated longer — and asserts the `stable` dumps are
byte-identical, while the non-stable dumps do differ (or the exclusion would prove nothing).
`ModelDumpOptions::stable` is therefore the comparison artifact, and `--json` is asserted to be
well-formed enough to start with `{` and contain the `nodes` array.

### DR-MASK-5 Mask geometry is not bounded by the framed image (R-MASK-5)
`MaskOverlay::localToNorm` (`widgets/MaskOverlay.cpp`) no longer clamps to 0..1 — that clamp was
the entire defect. Normalised framed-image coordinates are a coordinate *space*, not a boundary:
a radial mask larger than the frame, a vignette centred off-frame, and a linear gradient entering
from off-canvas are ordinary tools, and R-MASK-1's "inside the photo" described where the
*interaction* happens rather than where the geometry may go.

What bounds a drag now is what the pointer can reach: `hitTestSelf` accepts the whole overlay,
which is the photo *stage*, so the letterbox around a fitted image is draggable. `clampGeom`
(±8 in normalised units) and `positiveRadius` (≥1e-4) are arithmetic hygiene only — they keep a
degenerate `mFitted` mid-transition from turning a stray pixel into a huge or non-finite value
that would then be written into a project file. A radius of zero is not a small mask; it is the
division `maskCoverage` guards with an epsilon.

**The engine never had the limit.** `maskCoverage` (`engine/MaskStack.cpp`) clamps the coverage it
computes and `feather`, never `cx/cy/rx/ry` — which is why the symptom was "the handle stops at
the border" and not "the mask renders wrong", and why no engine change was needed.

Verified end to end: `set mask=` with `cx=-0.3 rx=1.8`, then `mask set 0 rx=2.2 cy=-0.4`, saved
and reloaded — `mask=0,0,0.5,-0.3,-0.4,2.2,1.4,…` round-trips byte-identical, so out-of-frame
geometry survives persistence and is not silently pulled back in on load. Guarded by
`maskRadiusCanGrowPastTheImageEdge`, `maskCentreCanLeaveTheImage` and `maskRadiusStaysPositive`
in `cosmo_widget_tests`, which required adding `MaskOverlay.cpp` to that target and making the
coordinate mapping `protected` — the property under test is what happens *outside* 0..1, which is
unassertable from outside the mapping.

### DR-LOADPERF-2 Off-thread apply
`EditSession::makeThumb` is public and re-entrant so the loader builds the filmstrip thumbnail on its
own thread, and `EditSession::openImageInto(int, vector<uint8_t>&&, …, Thumb&&)` +
`RenderService::addImage(vector<uint8_t>&&, …)` **move** the decoded buffer into the engine instead
of copying it. What is left on the UI thread per image is bookkeeping.

### DR-LOADPERF-3 Progressive reveal
`pollLoad` calls `selectImage` + `finishOpenTransition` on the **first** decoded image; the rest
stream in behind the revealed editor, each calling `App::refreshLibrary()` (browse chrome only — the
develop panels are not re-pushed under the user's hands). `EditSession::finishWorkspaceLoad` only
auto-selects image 0 when nothing is selected yet, so finishing a load cannot yank a photographer
who started working during the stream. A project whose images all fail to decode still reveals, via
the completion branch.

## 17. Browse navigation (R-BROWSE)

### DR-BROWSE-1 The rack scrolls
`App::wheel` hit-tests the filmstrip's world rect **before** the right-column branch and calls
`Filmstrip::scrollBy(delta * Filmstrip::kWheelStep)`, where `kWheelStep` is one photo cell + its gap
— so a notch is one photo. The offset was already eased for the sliding selection ring; it simply
had no wheel route.

### DR-BROWSE-2 Arrow keys
The host maps Left/Right to key codes 37/39 (matching the 8/13/27 it already sends) and offers them
to `App::key` before its own single-key shortcuts. `App::stepSelection(dir)` moves to the adjacent
cell of the current group and calls `Filmstrip::scrollCellIntoView`, which scrolls the minimum
needed. It steps from the **selection**, not the edit target: arrowing onto a still-loading photo
moves the selection without changing the edit target (DR-LOADUX-2), and stepping from the edit
target would then stick on the last ready photo. Clamped at both ends; ignored while a modal or a
text field has the keyboard (`App::isTextEditing`).

### DR-BROWSE-3 Scroll intensity
The develop panels' `scrollBy` treats its argument as pixels and was handed the raw wheel delta —
**one pixel per notch**. `App::kEditScrollStep` (10 px) now scales it, in one named place.

## 18. Application-open splash (R-SPLASH)

`SplashScreen` (`widgets/SplashScreen.{h,cpp}`) is a self-drawn, `inputTransparent` Segment sized
`kWidth`×`kHeight` (420×260). `begin(nowMs)` starts three staggered eased properties — wordmark
rise+scale, tagline, dot row — plus `setProgress()` for the 2 px bottom bar and `beginExit()` /
`isGone()` for the fade-out. The wordmark uses the R-G-2a spacing formula and `IRenderTarget::
measureText` for centring (mixing a measured width with an estimated one is what put it off-centre
first time round).

### DR-SPLASH-2a The activity slot
`setStatus(text)` shares ONE slot with the pulsing dots: the first non-empty call eases `mStatusMix`
0→1, cross-fading the dots out and a **spinner + status line** in; afterwards only the string
changes, because the text is data rather than motion (cross-fading each swap would flicker at the
rate items land). The spinner is the same rotating quarter-arc the filmstrip's loading cells use, so
one activity affordance reads identically app-wide — and never two at once. The line is centred as a
unit (spinner + gap + text) and ellipsizes at `kStatusMaxFrac` of the window. **Ellipsize against
the room available, not against the string's own measured width** — the latter truncates *every*
string, since appending `…` always makes it wider.

### DR-SPLASH-6 The splash takes a brand (R-SPLASH-6)
`SplashScreen::Brand` (`widgets/SplashScreen.h`) carries the logo, the wordmark, the tagline and the
version; `cosmoBrand()`, `interstellarBrand()` and `solarisBrand()` are the three. The default
constructor is cosmo's brand, so `linux_main.cpp` is unchanged. `SplashWindow.h` (header-only, GTK,
host-side) is `runSplash(brand, uiScale, done)`: it owns a 420×260 borderless window, ticks the
splash at 16 ms, asks it to leave once the logo has shown up (`setProgress(1)` + `beginExit()`), and
calls `done()` when `isGone()` — Interstellar's and Solaris's `linux_main.cpp` show their main
window there. Both skip it with a path argument or `INTERSTELLAR_NO_SPLASH` / `SOLARIS_NO_SPLASH`.

### DR-SPLASH-7 The logo's life in the splash (R-SPLASH-7, R-BRAND)
`SplashScreen` owns a `brand::Player`. `begin()` calls `showUp(now, thenIdle = true)`; the mark is
drawn in a 52 px box, 26 px from the top, and the wordmark's baseline is `0.52 × height`. When the
exit is due (`mExitRequested` and the bar at 99.5%) `advance()` calls
`requestOut(now, Leave::EaseOut)`; when the Player reports `leaving()` the chrome's `mExit` starts a
fade of `0.6 × 720 ms` (`EaseInOutCubic`), so text and bar are gone at 60% of the logo's exit.
`isGone()` is `mExiting && mark.gone() && mExit ≈ 0`, and `onPaint` returns only on `isGone()` —
returning on `mExit ≈ 0` cut the logo's disappear off mid-flight (seen in the first render).
`uiDetail()` ends with `mark=<in|idle|settle|out|gone|rest>`. Verified by rendering six moments of
all three brands headlessly (show up, flying, loading, leaving ×3).

### DR-SPLASH-5 The progress bar, and why it waits (R-SPLASH / R-LOADUX-3)
An inset rounded bar pinned above the version line: `kBarInset = 44` (the tagline's optical
margin), `kBarBottom = 34`, `kBarH = 4`, a track at 10% white with the fill in the accent colour,
never narrower than the cap radius (a small fraction drawn thinner than its own rounding reads as a
smudge). Beside it, the R-LOADUX-3 count — `n of N` in the mono face at 9.5 px — because a fraction
with no denominator says how far but never how much; the bar gives up exactly the width the text
needs, and drops the count entirely rather than shrink below 40 px.

Two timing rules, both **measured** through `ui dump --root splash` sampled at 80 ms rather than
reasoned about:

- The **track fades in with the dots** during the intro, not on the first real work. Its first
  version faded in on the first `setProgress`, so that an empty track would not sit through the
  intro looking stuck. But a cover is now the embedded preview (~7 ms, DR-SPLASH-5a) rather than a
  full decode, so on a machine with a few recents the first and last `setProgress` land in the same
  frame the splash starts leaving: the 260 ms fade-in got one 80 ms window at **23% opacity**,
  inside the exit fade. The bar was, in practice, never visible.
- **`beginExit()` only requests the exit.** The fade starts once the eased fill reaches ≥ 0.995,
  because the 220 ms ease and the 260 ms fade run concurrently otherwise and the bar's last drawn
  state was 96% full at 0.1% alpha — the one frame that says *finished* was the one frame nobody
  saw. It costs ~200 ms of launch (measured 1.2 s → 1.55 s) to make completion legible, the same
  trade R-SPLASH already makes for the intro.

Measured after the fix: the bar holds full opacity from ~900 ms to ~1280 ms, filling 4 → 332 px
with `1 of 1` beside it, and only then fades.

### DR-SPLASH-5a A cover is the camera's own preview, not a decode
`ImageDecoder::decodeThumb(path, maxEdge)` — default implementation forwards to `decodeFile`, so
every decoder keeps working — is overridden by `NativeImageDecoder` to pull the **embedded**
preview: LibRaw `unpack_thumb()` + `dcraw_make_mem_thumb()` for RAW, then a GdkPixbufLoader with
`size-prepared` wired up so the JPEG is scaled **during** decode rather than after. Non-RAW files
take the same scaled-loader path. It falls back to the full `decodeRaw` when a file carries no
preview.

Measured on a Fujifilm X-Trans `.RAF`: **8072 ms → 6.6 ms**, and a probe put the returned preview
at 480x320 in 32.1 ms end to end. A cover is drawn at 480 px, so the full demosaic was decoding
~1200x the pixels it would ever show — and it ran **inline in the GTK splash tick**, which is why
the splash froze mid-animation and the status text set two lines above it was never painted before
the freeze began. The home screen's covers come from the same call.

### DR-SPLASH-5b The preview is turned the way the photo is (R-THUMB-1)
`NativeImageDecoder::applyFlip(DecodedImage&, int flip)`
([core/decode/NativeImageDecoder.cpp:245](../core/decode/NativeImageDecoder.cpp#L245)) is LibRaw's
own `flip_index` math (`&4` transposes, `&2` mirrors rows, `&1` mirrors columns) applied to an RGBA
buffer; `decodeThumb` calls it with `raw.imgdata.sizes.flip` after pulling the embedded preview
([NativeImageDecoder.cpp:307](../core/decode/NativeImageDecoder.cpp#L307)).

The bug it closes: `dcraw_process` applies `sizes.flip` to a **full** decode, but
`dcraw_make_mem_thumb` hands the camera's preview back exactly as stored. Measured on this
project's own files, `sizes.flip == 5` (a quarter turn) on 18 of 19 sample RAWs — so
`DSCF5186.RAF` decoded to **4170x6246 portrait** while its cover came back **4416x2944 landscape**.
Every portrait shot's project card and loading cover was lying on its side next to its own photo.

A preview a maker already stored upright must not be turned twice, and a quarter turn swaps the
aspect — so the flip is applied only when the preview's own aspect still matches the **sensor**
frame (`sizes.width >= sizes.height`), which is exactly the case of a preview that has not been
turned yet. A 180-degree flip swaps nothing and therefore offers no such signal; it is applied,
which is what the camera's flag asks for. The no-preview fallback (`decodeRaw`) is already oriented
by `dcraw_process` and is left alone.

Verified two ways rather than from the flag (R-THUMB-3): a unit test
(`test_a_thumbnail_is_turned_the_way_the_photo_is`) pins all four turns against a hand-computed 3x2
whose every pixel is identifiable — a 180-degree error passes an aspect-only check — and a probe
over the real RW2/RAF/JPEG set box-averages `decodeThumb` and `decodeFile` onto one grid and picks
the rotation that matches best: **no extra flip** wins on every file (rms 50.0 vs 81.0, 59.4 vs
82.9, 10.2 vs 36.3, 0.43 vs 41.2 against the 180-degree alternative), with the aspect agreeing on
all four.

Host: `startSplash` creates a **borderless, non-resizable, centred** `GTK_WINDOW_TOPLEVEL`
(`gtk_window_set_decorated(FALSE)`, `GDK_WINDOW_TYPE_HINT_SPLASHSCREEN`) with its own drawing area
and 16 ms tick. The main window is constructed but **not shown**. `onSplashTick` plays the intro;
only once `introDone()` does it call `showHome()`, whose `onDecodeThumbnail` requests are **queued**
rather than decoded because `Host::startupPhase` is set — the tick then decodes ONE cover per frame
(each is a full-resolution decode; a loop here would stall the very animation this exists to
protect), feeding `setProgress`. When the queue drains it calls `beginExit()`, and on `isGone()`
destroys the splash window and calls `showMainWindow`. Along the way it names the work —
`Scanning projects…`, `Loading  <project name>` (via `App::recentName`, the launcher's unit is a
project, not a file path), then `Ready`. A launch with image paths on the command line goes straight
to the editor with no splash.

## 19. Load legibility (R-LOADUX)

### DR-LOADUX-1 The tree before the pixels
`App::buildPendingTree(entries)` runs on the UI thread **before any decoding**, creating groups
(`addWorkspaceGroup`) and one `EditSession::addPendingImage` leaf per image, and returns the node
index per entry. `GNode::pending` marks "still coming" — distinct from a slotless leaf that is
genuinely missing. `EditSession::attachImage(node, rgba&&, w, h, path, thumb&&)` later gives a
pending leaf its pixels; `markImageFailed(node)` stops it spinning. Because parents were resolved up
front, arrival order can no longer reparent anything.

### DR-LOADUX-2 Spinner cells
`Filmstrip::Cell::loading` draws a dim plate plus a rotating quarter-arc (900 ms per turn, driven
from the frame clock) instead of a thumbnail. `EditSession::selectNode` on a pending leaf moves the
selection but leaves `mCurrentSlot` alone, so the stage keeps what it was showing; `attachImage`
points the editor at the photo if it is the one selected.

**An offline photo survives a save (D-66, 2026-11-17).** A leaf that never got a slot keeps the
project file's own record of it (`GNode::sourcePath`, and its `params` / `history` / `bypass`, set
by `EditSession::setLeafSource` during the open), and `EditSession::saveWorkspaceAs` writes it back
where it was. Before this the save walk wrote only leaves with a slot, so the photo and its edit
left the file.

### DR-LOADUX-3 Meaningful progress
`Filmstrip::setLoadProgress(done,total)` draws a 2 px determinate accent bar along the strip's top
edge and `Loading n of N` bottom-right — the one band the cells and their selection rings never
reach — eased in while streaming and out when the last photo lands. The host feeds it alongside the
loading screen's own `setLoadProgress`, so both phases report the project's real total.

## 20. Follow-up fixes (browse animation, load legibility, settings)

### DR-BROWSE-2a Why arrow navigation was broken
`Filmstrip::setCells` reset the scroll to 0 unconditionally — and the same cell list is re-pushed on
**every** selection change (and once per photo while a project streams in), so each arrow press
snapped the rack back to the start. It now compares the incoming list's node ids with the current
one and only treats a genuinely different list as a new view. `scrollCellIntoView` is a **no-op when
the cell is already fully visible** (the selector just moves) and otherwise scrolls the MINIMUM,
which lands the cell flush against the edge it came in from rather than yanking it to the middle;
`cellFullyVisible` is the shared predicate. The click path calls the same thing, so a click on a
half-hidden cell brings it in and a click on a visible one scrolls nothing. The rack's viewport is
its own `width.value()`: it is laid out inside the centre stage, so the right column never covers
it.

### DR-LOADUX-4 Why the loading screen said nothing
Two compounding causes: the decode was deferred until the intro finished (R-LOADING-0's original
"pure animation, no I/O"), so the bar sat at zero reading "Preparing…" for the whole intro; and the
editor was then revealed on the FIRST image, so the bar jumped from empty straight to gone.

Both are fixed by the same reasoning. The deferral existed to stop a UI-thread decode hitching the
intro — but decoding moved to a worker pool and the per-image apply moved off the UI thread with it
(R-LOADPERF-1/2), so there is nothing left to hitch on. `beginOpenTransition` therefore starts the
decode immediately (the host starts the pipeline right after it returns; the `onLoadingReady` hook
is gone), and `App` reveals when the load **completes** — or, past `kMaxLoadingMs` with at least one
image usable (`setLoadUsable`), for a catalog too big to sit through, after which the rest stream in
behind the editor with the rack's spinners and progress bar. `kMinLoadingMs` is measured from
`mLoadStartMs` (decode start) rather than the end of the intro, since the overlap already gave the
bar its time on screen.

Effect on a 12 × 24 MP project: reveal at **~1093 ms → ~460 ms**, and the floor is now the intro
animation itself rather than anything I/O-bound. What remains for a much bigger or RAW-heavy catalog
is decode itself; the next lever there is a two-tier decode (preview-resolution first, full
resolution on demand for the photo being edited or exported).

### DR-SETTINGS-5 One dialog, reachable from both screens (R-SETTINGS-5, R-HOME-8 amended)
The home sidebar's "Settings" link fires `HomeScreen::onSettings`
(`widgets/HomeScreen.cpp:322-331`), wired to `App::openSettingsDialog()` — the same entry point the
editor's Settings menu uses, so there is one dialog, one set of callbacks and one persisted record.
What's New and Help stay reserved but still consume their click, so it cannot fall through to the
grid behind them.

The dialog is a child of `mRoot`, which only the Editor screen renders, so `App::render`'s Home
branch sizes it, `advance()`s it and calls `renderOverlay()` on it directly (the dialog paints
entirely in the overlay pass). That is done **every** Home frame rather than only while open,
because `isOpen()` is already false during the closing fade — gating on it would freeze the close
mid-fade (R-G-1) — and because `show()` needs a current `nowMs` to start its open tween.
`SettingsDialog::advance`/`onOverlay` are public for exactly this reason, as `HomeScreen::advance`
already was. The gesture sink routes Home gestures to the dialog while `isOpen()`, else to `mHome`.

Verified by `cosmo_widget_tests`: `homeSettingsLinkOpensSettings`,
`homeReservedLinksStaySilentButSwallowTheClick`, `homeSettingsLinkIsReachableAtASmallWindow`
(1024×640, since the link block is pinned to the sidebar bottom).

### DR-SETTINGS-4 Persisted preferences
`cosmo::AppSettings` (`core/AppSettings.{h,cpp}`) — `previewEdge` / `threads` / `useGpu` /
`cpuPercent` (R-CPU-3) in a plain
`key=value` file at `ProjectStore::configDir()/settings.txt`. `AppSettings::load()` falls back per
field, so a truncated or garbled file cannot stop the app starting. The host applies it via
`App::applySettings` **before the first render**, and each `SettingsDialog` callback updates the
in-force copy and fires `App::onSettingsChanged`, which the host saves.

### DR-PREVIEW-6 A stage at its default value is dropped, not run (R-PREVIEW-6)
D-45 measured a 1600×1066 preview render at **193 ms with every `EditParams` field at its neutral
value**, and attributed **132 of those ms to the seventeen pipeline stages reproducing the buffer
they were handed**. `ImageBlock::process` filtered on `isBypassed()` alone, so "at its default"
was not a state the chain could see.

**The contract.** `ImageProcessor` gained two methods
(`core/ImageProcessing/src/base/ImageProcessor.h:48,71`):

- `virtual bool isIdentity() const` — false by default, so a processor that does not answer is
  always run and adding a stage can never silently drop pixels. It reads
  `paramValue(id)` (`ImageProcessor.h:120`), a const view of the parameter's `target`, because the
  question is asked after `apply()` has snapped and `target` is the meaningful value either way.
- `bool resolveAndIsSkippable()` (`ImageProcessor.cpp:49`) — snaps the parameters, runs `update()`,
  then returns `mBypass || (!mSmoothEnable && isIdentity())`. **Identity is never claimed while
  smoothing is enabled**: a ramping parameter may read neutral at its target while `current` is
  still travelling, and skipping would jump the ramp. Stills set `mSmoothEnable = false`, so this
  costs the still path nothing and keeps `VideoProcessor`'s temporal interpolation correct.

`ImageBlock::process` (`ImageBlock.cpp:55`) now builds its active list from
`!p->resolveAndIsSkippable()`, so a skipped stage is **left out of the run entirely** rather than
copied through. That distinction is most of the win: `apply()`'s own skip still costs a
`std::copy` of the buffer, and the nine spatial stages that already early-outed were doing exactly
that — a **serial** 27 MB copy each, 1.46 ms apiece. `ImageBlock::isIdentity()` (`ImageBlock.cpp:19`)
reports true when every stage is skippable, so a nested block is dropped by its parent too.

**Every processor answers.** Property-driven stages compare against their constructed defaults —
`Exposure` 0 EV, `Contrast` 0, `ToneRegions` all four flat, `WhiteBalance` **6500 K** and 0 tint
(the working white, where `kelvinToRgbGain`'s luminance normalisation gives gains of exactly 1),
`Vibrance` both 0, `Dehaze`/`Grain`/`Texture`/`Clarity`/`Sharpen` on `amount`, `NoiseReduction` on
both channels, `LensCorrection` on all three, `Crop` on the full rect, `Rotate` on angle **and**
quarter-turns, `ColorGrading` on each wheel's saturation and luminance plus the hue remap. Two
judgements worth naming: `ColorGrading` ignores `balance` and a wheel's `hue` (both only shape a
contribution that is zero), and `Sharpen` ignores `radius`/`masking` for the same reason.
`ToneCurve` and `ColorMixer` are LUT-driven with no properties, so they cache a flag refreshed on
every rebuild — `ToneCurve::refreshIdentity` (`ToneCurve.cpp:52`) tests all four LUTs against the
straight line within 1e-6, and `ColorMixer::refreshIdentity` (`ColorMixer.cpp:15`) tests all three
against exact zero.

**`Crop` and `Rotate` had no early-out at all**, which is why they appear here as fixes rather than
as free wins: at the default rect `Crop` still copied the frame row by row (3.73 ms) and `Rotate`
early-outed on the *angle* only, so it still ran `quarterTurn` over the whole frame first (1.90 ms).

**Measured, at 1600×1066, all parameters default** (`preview_stage_cost.cpp`, `floor` fixture):

```
                 BEFORE      AFTER
threads=24       193 ms      69 ms      (and 69 == the all-stages-bypassed floor, exactly)
threads=8        221 ms      75 ms
threads=4        326 ms     109 ms
threads=1        980 ms     331 ms
800 px, 8 thr     55 ms      18 ms
400 px, 8 thr     15 ms       5 ms
```

The after column matching the bypassed floor to within noise is the real check that the skip is
*complete*: at default parameters the chain now costs what an empty chain costs.

**End to end, through the app**, on a 3000×2000 image — `cosmo-cc bench`, the full export render:

```
$ cosmo-cc bench bench.png --iters 3
                    BEFORE          AFTER
stage=renderFull    714.57 ms       240.23 ms      (3.0x, engineThreads=23)
totalMs            1034.95         549.60
```

**Guarded by two tests in `image_tests`** (`core/ImageProcessing/unittest/engineTests.cpp`):
`Identity_stages_report_themselves_and_stop_when_moved` checks every processor's predicate in both
directions, and `A_chain_of_identity_stages_returns_its_input_bit_for_bit` builds the real
seventeen-stage pipeline at defaults and asserts the output is **bit-identical** to the input.
That second one **fails on the unfixed code** — verified by reverting both files and watching
`CHECK failed: differing == 0` — and it fails for a substantive reason, not a timing one: several
stages are only *approximately* identity at neutral (`Contrast` computes `(x − pivot)·1 + pivot`,
which is not `x` in float; `ToneCurve` at the default `curveLog` domain round-trips every channel
through `srgbEncode` → LUT → `srgbDecode`), so **dropping the stage is the more accurate answer as
well as the free one**. `ctest` reports 17/17 suites and `image_tests` 74/74, including the
GPU-vs-CPU conformance tests that would have caught a changed edit.

Reproduce the measurement:

```
g++ -O2 -std=c++17 -DARSTRO_ENABLE_THREADS -I core/ImageProcessing/src \
    -o /tmp/stagecost apps/cosmo/core/tests/fixtures/preview_stage_cost.cpp \
    build/core/ImageProcessing/libarstro_image.a -lpthread -lEGL
/tmp/stagecost 1600 8
```

#### Step 2 — the sRGB transfer function is table-driven (R-PREVIEW-6)
With the identity skip in, the whole of what a default-params render costs is the *floor*, and the
biggest item in it was `std::pow`. `color::srgbEncode`/`srgbDecode` are called per colour channel
per pixel from `encodeInPlace`, from all three histogram taps (`Histogram.cpp:43-52`) and — at the
default `curveLog` domain — twice more from `ToneCurve::processPixel`. `srgbEncode` alone was
`1.055 * std::pow(double, 1/2.4) - 0.055`.

Both are now 4096-knot LUTs with linear interpolation, built once from the closed form
(`ColorSpace.cpp:32-83`). The closed forms survive as `srgbEncodeExact`/`srgbDecodeExact`
(`ColorSpace.h:37`) — they are what the table is built from and measured against.

**4096 is set by error, not by taste.** Linear-interpolation error is bounded by
`|f''|max · h²/8`; the encode direction's second derivative peaks at the 0.0031308 knee at ~2.4e3,
giving ~1.8e-5 over a cell of 1/4095. Everything below that knee is exactly linear, so the first
thirteen cells interpolate a straight line with no error at all — which is exactly where a uniform
table over a power function would otherwise be worst. Two 16 KB tables sit in L1 next to the pixels
being streamed.

Measured worst-case error over 200003 samples chosen off the knot grid, so the interpolation is
actually exercised:

```
srgbEncode worst |err| = 1.626e-05 at x=0.003295      (the knee, as predicted)
srgbDecode worst |err| = 1.192e-07 at x=0.706664
```

One 8-bit step is 3.92e-3, so the encode error is 1/240th of one step — and every consumer
quantises to 8 bits or bins to 256 buckets immediately afterwards.

```
1600x1066, all params default    AFTER STEP 1    AFTER STEP 2
threads=24                       69 ms           53 ms
threads=8                        75 ms           58 ms
threads=4                       109 ms           78 ms
threads=1                       331 ms          208 ms      <- the ARM-relevant column
encodeInPlace                   8.40 ms         4.92 ms
Histogram::compute              11.22 ms        6.65 ms
Histogram::computeHue           4.51 ms         4.06 ms
```

Guarded by `Srgb_tables_match_the_closed_form_far_below_one_8bit_step` in `image_tests`, which
asserts the error bound, that the endpoints and out-of-range inputs still clamp exactly, that the
sub-knee region is still exactly `12.92x`, and that `srgbDecode(srgbEncode(x)) == x` — the last
because `ToneCurve` round-trips every pixel through the pair, so a biased table would tint the
whole image rather than merely blur a value.

#### Steps 3 and 4 — the render stops allocating, and stops answering questions nobody asked
**Step 3: the working buffers are members.** `renderInto` declared `Image preCurve, preMixer;` and
`Image processed;` as **locals**, so every preview render freshly allocated and first-touched ~82 MB
at 1600 px (three 27 MB buffers) — page-faulting the lot on every slider move. `ImageBlock`'s own
`mScratchA`/`mScratchB` were already members for exactly this reason; these three were missed. They
are now `mWorkPreCurve` / `mWorkPreMixer` / `mWorkProcessed` (`EditEngine.h:295`), so `resizeLike`
reuses capacity and a preview render is allocation-free at steady state.

**Keeping them is right for a preview and wrong for an export**, so `renderFull` calls
`releaseWorkBuffers()` on its way out (`EditEngine.cpp:625`) — the three Images plus the three
chains' ping-pong scratch, via the new `ImageBlock::releaseScratch()`. At 24 MP those six buffers are
~380 MB each and would otherwise sit there until the next export, which is precisely what R-MEM-1's
caps exist to prevent. `renderImage` deliberately does **not** release: it is the seam a video editor
reuses frame after frame at a fixed size, so it wants the buffers kept exactly as a preview does.

**Step 4: the two intermediate histogram taps are opt-in.** `Histogram::compute` on the pre-curve
image and `Histogram::computeHue` on the pre-mixer image are each a full statistics pass, and each
feeds exactly one panel background — the tone-curve editor's and the colour mixer's. They ran on
every render whether or not either panel was open. `EditEngine::setWantIntermediateHistograms`
(`EditEngine.h:101`) and its `RenderService` passthrough turn them off; both default **ON**, so a
front end that never asks keeps the old behaviour. With a tap off its accessor **retains** the last
value computed while it was on, which is the right shape for a panel about to open: the view has
something to draw immediately and the next render refreshes it. The final histogram is never
optional — the histogram widget is always on screen.

```
1600x1066, all params default    T0.1    T0.2    T0.3    T0.4 (taps off)
threads=24                        69      53      42      23.8
threads=8                         75      58      46      29.1
threads=4                        109      78      61      35.8
threads=1                        331     208     195     113.4
```

**Cumulative against the D-45 baseline:** 193 -> 23.8 ms at 24 threads (**8.1x**), 221 -> 29.1 at 8
(**7.6x**), 326 -> 35.8 at 4 (**9.1x**), and 980 -> 113.4 single-threaded (**8.6x**) — the last being
the column that predicts an SBC, since the pipeline stops scaling near four threads anyway.

Guarded by `Intermediate_histogram_taps_are_optional_and_pixel_neutral` (switching the taps off may
not move a single output pixel nor touch the final histogram; the default is on; a disabled tap
retains its last value) and `Render_reuses_its_working_buffers_but_full_res_releases_them` (repeated
preview renders return byte-identical pixels, so a reused buffer cannot be leaving stale rows; a
full-res render still returns valid pixels *after* the release, so the release does not take the
output with it; and a preview render immediately after a full-res one still works, which is the path
that would crash if the release left a dangling size behind).

### DR-PREVIEW-2a The parallelFor pool, and why equal slices were the SBC's real tax (R-PREVIEW-2)
`par::parallelFor` (`core/ImageProcessing/src/base/Parallel.h`) spawned **fresh `std::thread`s on
every call** and handed each an **equal** slice of the range. A preview render makes ~13 such calls,
so a render paid ~13 x (threads-1) thread creations and joins — but that is the smaller half.

**The larger half is that equal slices assume equal cores.** On an RK3588 (4xA76 + 4xA55) or an
A733-class part, an A55 takes 2-3x as long as an A76 for the same slice, and `parallelFor` **blocks
until every slice is done** — so every parallel pass in the library finished at little-core speed.
That is a standing multiple, not a constant, and nothing done elsewhere in the pipeline can recover
it.

**As built:** one persistent pool (`par::detail::Pool`), and the range is cut into
`threads * kChunksPerThread` (8) chunks claimed by an atomic counter. A fast core simply claims more
chunks than a slow one — work-stealing in its simplest correct form, needing no core-speed
knowledge, no affinity and no configuration. The calling thread claims chunks too, so it is never
idle. `setThreads()` resizes the pool eagerly, because a settings change is a rare event on a thread
allowed to block whereas the next `parallelFor` is on the render worker with a frame to produce.

**Chunk boundaries come from the chunk INDEX**, not from which thread claimed it
(`Parallel.h`, `claimUntilDone`) — that is what preserves the contract's byte-identical
serial-vs-parallel guarantee while the *schedule* is nondeterministic.

**Not reentrant, on purpose.** A `parallelFor` called from inside one runs its body serially on the
calling thread rather than waiting on a pool whose every worker is already inside the outer body.
The library has no nested parallel loops today; this makes adding one a performance question instead
of a hang.

**Measured.** The motive is big.LITTLE and there is no big.LITTLE machine here — but asymmetric
*cores* and asymmetric *work* are the same scheduling problem, so
`apps/cosmo/core/tests/fixtures/parallel_imbalance.cpp` gives the first 1/T of the range 3x the cost
of the rest, which is exactly what one slow core out of T looks like to the scheduler. It runs the
new pool **and the old equal-split scheme** side by side, so the comparison is between two
implementations rather than between one implementation and arithmetic:

```
threads     pool (new)   ideal (perfect)   equal (old, run)   gain
2             33.52ms       33.38ms            49.63ms        1.48x
4             13.93ms       12.56ms            25.03ms        1.80x
8              5.68ms        5.23ms            12.95ms        2.28x
16             2.73ms        2.66ms             6.61ms        2.42x
24             2.41ms        1.54ms             4.64ms        1.93x
```

The pool lands within 4-56% of *perfect* balance and beats the equal split by 1.5-2.4x on a 3x
spread. That is the number to expect on a big.LITTLE board, and it is orthogonal to everything in
T0 — it multiplies with it rather than overlapping.

On this symmetric desktop the pool's other half (no thread creation) shows up as
`parallelFor(empty body)` **0.37 ms -> 0.08 ms** per call, and a 1600 px default-params render at
24 threads going **42 -> 29.5 ms** (taps on) or **23.8 -> 17.6 ms** (taps off). At 4 and 8 threads
on symmetric cores it is a wash, which is the honest result: there is no imbalance there to absorb.

**The handshake needed a second attempt, and that is worth recording.** The version that shipped in
`7585b80` published the batch as a pointer to the caller's `std::function` — a local in
`parallelFor`'s frame — and claimed chunks with a plain `fetch_add`. A worker waking late for batch
N could then claim a chunk of batch N+1 after N's lambda had been destroyed, and call it: an
intermittent segfault, about one `ctest` run in three (**D-47**). The claim is now a
**generation-tagged ticket**, one 64-bit atomic holding `(batch << 32) | next chunk`, advanced by
CAS — so a stale worker fails its first claim and returns without ever dereferencing the pointer it
holds. Completion stays `mRemaining`, so `run()` still returns as soon as the work is done rather
than waiting for every worker to wake and report.

Guarded by four tests in `image_tests` — `ParallelFor_visits_every_index_exactly_once` (7 thread
counts x 8 range sizes, atomically counted), `ParallelFor_result_is_identical_to_serial_at_every_thread_count`
(bit-identical, not merely close), `ParallelFor_nested_runs_serially_instead_of_deadlocking` (which
would hang rather than fail if the pool waited, and that is the point of having it), and
`ParallelFor_survives_repeated_resizing_under_load`. Timing is measured by the fixture, not asserted
in the suite: a clock assertion in a unit test is a flake generator.

### DR-PREVIEW-1/2/3 A gesture renders coarse and refines when it stops (R-PREVIEW-1, R-PREVIEW-2, R-PREVIEW-3)
The item that changes the shape of the experience rather than a constant factor. Three layers, each
with one job.

**The engine holds the pyramid and no opinion.** `EditEngine::Slot::proxy` is a
`std::vector<Image>` of `kPreviewLevels` (4) levels: index 0 at `previewSize()`, each further level
halving the long edge. `addImagePreviewOnly` builds level 0 with the fused
`downscaleEncodedToLinear` — one read of the encoded source — and `buildPyramidBelow` halves down
from there, so the tail below level 0 costs a third of level 0 and the whole pyramid is **1.328x**
one proxy in bytes (asserted: `Preview_pyramid_costs_about_a_third_extra_in_bytes` measured exactly
1.328). `setPreviewLevel(l)` chooses what `renderPreview()` renders. `ensurePreviewProxy` rebuilds a
missing level by **halving a finer resident one**, never by upscaling a coarser one, and still
reports COLD when there is nothing resident and no source (R-MEM-2 unchanged).

**`RenderService` decides, from one measured number.** `render(slot, params, intent, explicitLevel)`
takes a `RenderIntent` — `Final` (the default, so every existing caller is unchanged) or
`Interactive`. For `Interactive` it calls `levelForBudget()`: the finest level whose predicted cost
fits `interactiveBudgetMs` (33). The prediction is `msPerMegapixel * megapixels(level)`, and
`msPerMegapixel` is an exponential average (0.3) of every completed frame's `ms / Mpx`.

Four decisions inside that, each of which would be a bug the other way:
- **One number, not a per-level table.** Cost is near-linear in pixels, so a measurement at *any*
  level predicts every other one. A table would need every level visited before it could choose and
  would go stale whenever the machine changed speed — thermal throttling, a concurrent load,
  R-CPU shrinking the engine's share.
- **No measurement yet -> level 0.** Optimistic on purpose: a desktop must never render coarse, and
  being wrong on a slow board costs exactly *one* slow frame at the start of the first gesture.
  Starting pessimistic would make every fast machine begin every session blurry — a permanent cost
  to avoid a transient one.
- **A re-decoded frame teaches nothing.** `learnCost` skips frames with `rehydrated` set: those
  measure LibRaw, not the render, and folding a ~1 s decode into ms-per-megapixel would drive every
  later gesture to the coarsest level for no reason (D-44's cold hops are exactly that shape).
- **An unmeetable budget offers the coarsest level rather than refusing.** Asserted.

**`CosmoService` decides *when*.** A new `Command::Kind::Gesture` (`gesture on|off`) says a gesture
is in flight; while it is on, `set` calls `submitInteractive()` instead of `submit()` — same params,
same history, same event, only the level differs. `maybeRefine(nowMs)` runs once per `pump` and, when
the gesture is off and 80 ms have passed with no interactive render, asks for **one level up** via
`submitRefine(level)`. It records no history and does not dirty the session: a refinement is not an
edit, and going through `submit()` would add an undo entry for a value the user never touched again.

**`gesture` is a Command rather than something inferred, and the reason is measured.** While the
finger is down `maybeRefine` refuses to run at all — not even after a pause — because a full-level
render cannot be cancelled once the worker starts it, so a refinement begun during a mid-drag pause
makes the *next* move wait for it. On this desktop that is 36 ms and invisible; on an A733-class
board a level-0 render of a real edit is over a second, which is exactly the lag the requirement
exists to remove. An 80 ms-paced drag through `cosmo-cc --watch` oscillated `1,0,1,0` until that
check existed. `kStuckMs` (500 ms) is a safety net for a front end that sends `gesture on` and
forgets `gesture off` — a wasted render beats a photo that stays coarse forever.

**Observable.** `AppModel` gains `frameLevel`, `frameLevelEdge`, `refining`, `previewLevels`,
`interactiveBudgetMs` and `msPerMegapixel`; `Event` gains a third integer `c`, and `frame.ready`
appends `level=N` **at the very end of the line** so an `expect` that already quoted
`... ms=1200 rehydrated` still matches. In `formatModel` the *contract* (`previewLevels`,
`previewBudgetMs`) is stable and the *outcome* (`frameLevel`, `frameLevelEdge`, `refining`,
`previewMsPerMpx`) is not — two services given identical commands on a fast and a slow box are in
the same state while showing different levels, which is the whole point of the requirement being a
budget instead of a resolution, and would otherwise break R-SVC-9.

**Measured — the level ladder** (`apps/cosmo/core/tests/fixtures/preview_level_ladder.cpp`, 24 MP
source, previewEdge 1600, budget 33 ms). Two columns because they are two different questions:
`neutral` is every parameter at its default, `edited` is exposure + contrast + vibrance + a tone
curve + clarity:

```
threads=24   pyramid built in 37.1 ms (36.3 MB resident)
  level  size          neutral     edited    fits budget
  0      1600x1067     21.14ms    200.20ms   neutral only
  1      800x534        5.90ms     32.95ms   yes
  2      400x267        2.98ms      8.97ms   yes
  3      200x134        2.56ms      3.94ms   yes

threads=4    pyramid built in 77.4 ms
  0      1600x1067     55.09ms    504.37ms   no
  1      800x534       13.34ms     83.23ms   neutral only
  2      400x267        3.41ms     17.78ms   yes
  3      200x134        1.14ms      5.15ms   yes

threads=1    pyramid built in 271.1 ms
  0      1600x1067    182.96ms   1868.75ms   no
  1      800x534       46.00ms    296.17ms   no
  2      400x267       11.32ms     62.26ms   neutral only
  3      200x134        2.87ms     16.14ms   yes
```

**A real edit costs about ten times a neutral one**, and that is the number that matters most here:
T0's identity skip removed the cost of stages nobody is using and could never remove the cost of
stages somebody is. It is also why **R-PREVIEW-3 was amended before this shipped** — 500 ms cannot
cover a level-0 render of a heavy edit on a weak board, so the requirement now says the walk always
completes and 500 ms is the target for the machine and the edit in front of it, with `previewEdge`
as the photographer's deliberate lever.

**End to end**, `cosmo-cc --watch` on a real 6 MP image with a heavy edit, moves 48 ms apart:

```
gesture on
set exposure=0.5 contrast=15 vibrance=25   ->  frame.ready width=1600 ms=95.4  level=0   (no measurement yet)
set exposure=0.6 ...                       ->  frame.ready width=800  ms=14.3  level=1   (chooser engages)
set exposure=0.7 ...                       ->  frame.ready width=800  ms=10.1  level=1   (stays coarse)
gesture off                                ->  frame.ready width=1600 ms=41.8  level=0   (refined)
```

**Guarded by** `image_tests` (four pyramid tests: every level exists after ingest and renders; every
level renders the *same edit* — mean brightness agrees within 4/255, which is what makes refinement
converge instead of changing the look; the 1.33x byte ratio; and rebuild-by-halving) and by
`cosmo_core_tests::a_gesture_renders_coarse_and_then_refines`, which drives the whole thing through
commands with no display: an unmeetable budget must still offer the coarsest level, the walk climbs
**one step per frame** and terminates at 0, a generous budget never renders coarse, and the walk adds
**no history**. The one-step assertion was verified to have teeth by making the walk jump to 0 and
watching it fail. Also depends on **D-46**, filed and fixed in the same commit: `cosmo-cc`'s
`wait <ms>` advanced the service clock 16x too fast, so a scripted drag looked like a slideshow and
the settle walk fired between every move.

### DR-PREVIEW-4 / DR-G-4 The view reports gestures, and stops repainting at rest (R-PREVIEW-1, R-PREVIEW-4, R-G-1)
The view half of T2, plus T3.1 and T0.4's unwired half. Three small changes, each with a reason that
is not obvious from the diff.

**1. Gestures are reported at the ROOT, on any press** (`App::pointer`, `apps/cosmo/App.cpp`). A
`Down` dispatches `gesture on`, an `Up` dispatches `gesture off`. Not per widget, and not only for
draggable ones:
- every draggable surface is covered by construction — the 23 slider rows, the tone curve, the three
  hue curves, the grade wheels, mask handles, and whatever is added next — with no per-widget wiring
  to forget;
- a press that edits nothing is **harmless**: no `set` follows, so no interactive render happens and
  the settle walk has nothing to refine. Marking a press that turns out not to be a drag costs
  exactly nothing, while *missing* one costs a full-resolution render on every mouse move, which on a
  small board is the lag the requirement exists to remove.

**2. R-PREVIEW-4 needs no new code, and that is the finding.** A level landing is a visible change, so
it must dissolve — and **R-VIEW-1 already cross-dissolves every render**, including R-VIEW-1a's rule
that a frame arriving mid-dissolve is held rather than written into a layer with non-zero weight. A
coarse frame is a frame; `ImageView`'s object-contain fit sizes it from the frame's own dimensions, so
an 800 px frame is drawn into the same canvas rect as a 1600 px one and Cairo upscales it with
`CAIRO_FILTER_GOOD` (measured 1.50 ms). Refinement therefore reads as the photo resolving, through
the mechanism that already existed. Verified on rendered frames: `cosmo-editor-project`,
`cosmo-editor-dissolve-early` and `cosmo-editor-dissolve-late` at 1600x1000 and 1280x800.

**3. The window stops repainting at rest** (T3.1). `linux_main.cpp`'s tick called
`gtk_widget_queue_draw` **unconditionally every 16 ms**, so the whole window was re-rendered in
software Cairo sixty times a second forever, with nothing moving. Measured, a frame is cheap — 1.50 ms
for the scaled photo paint, 0.07 ms for a full-window fill — so the cost was never per-frame: it was
that it never stopped, and on a small board that is the core the render engine needs. **R-G-1 forbids
a visible change in one frame; it does not require a repaint at rest.**

`App::needsRedraw(nowMs)` is true when the model's `frameSeq` or `revision` has moved since the last
**paint**, when a load, an export or a refinement walk is in flight, while the screen is `Loading` or
a transition phase is running, while the UI-scale or screen-fade tween is animating, or within
`kActiveWindowMs` (1000 ms) of the last input. The pump still runs every tick unconditionally
(R-SVC-6) — the service must never depend on the view wanting to draw.

Two decisions worth naming:
- **It is a pure query, cleared by `render`, not by asking.** The first version cleared the seen
  counters inside `needsRedraw`, so asking twice without painting reported "nothing to do" while the
  screen still showed the old frame. A predicate a host may call freely must not have a side effect —
  caught by the test below, not by reading the code.
- **It is deliberately conservative, not exact.** Artboard's `Segment` has no tree-wide "is anything
  animating" query, and adding one is an Artboard change — a submodule, and `arstro.artboard.implement`'s
  territory. So the 1000 ms window is longer than every duration in cosmo's motion vocabulary: it can
  waste a few frames and can never truncate a tween. Being wrong the other way is a visible stutter.

**4. The intermediate histogram taps follow the visible tab** (T0.4's other half). `RightColumn`
gained `onTabChanged`; `App::syncIntermediateHistograms` turns both taps on exactly when the
Mixer/Curve tab — the one page that draws them — is selected. That is ~11 ms of every slider move
that the other four tabs no longer pay.

**Guarded by** `cosmo_ui_tests::anIdleAppStopsAskingToBeRepainted`: a fresh app wants a frame; after
three seconds of nothing it stops asking; a press, a wheel and a key each wake it on the same frame;
and — the assertion that protects R-G-1 — **every one of the 16 frames of a UI-scale tween is
requested**, so drawing on demand cannot make a transition step. The wake/settle cycle is checked on
the *editor* screen deliberately: a press on the home grid can land on a real project card and start
an open transition, and a transition in flight legitimately keeps asking for frames.

**That the recents file reached a unit test at all was its own problem**, and it is fixed here:
`cosmo_ui` now runs with a sandboxed `XDG_CONFIG_HOME`, the same way `cosmo_shots` already did.
`CosmoService`'s constructor reads `recent.tsv`, so without it the assembled-app tests were driven by
whatever projects the developer happened to have opened — a click landing on a card on one machine
and on empty space on another. Found by T3.1's idle test wedging into `Screen::Loading` because the
click opened one of my own projects.

**Not done, and deliberately:** `CairoTarget::buildEntry` still premultiplies every new preview frame
at 1.75 ms although the engine emits alpha=255 for every photo, and `drawImage` still rescales the
full photo every frame rather than caching by destination size. Both are in **Artboard**, which is a
submodule and belongs to `arstro.artboard.implement`, not to this skill. Left as T3.4 with the measurement
attached so whoever picks it up does not have to re-derive it.

### DR-LOADPERF-5 A load decodes cheaply; an export decodes properly (R-LOADPERF, D-24)
90% of a RAW decode is one `dcraw_process()` call, and a project load spent it producing 26
megapixels that were immediately downscaled to `previewEdge`. Per-phase, on a 4170x6246 X-Trans RAF:
`open 0 ms | unpack 713 | process 7688 | make_mem 107`. Asking LibRaw for bilinear
(`imgdata.params.user_qual = 0`) takes that 7688 down to **337** — an 8.5 s decode becomes 1.2 s.

**As built.** `cosmo::Fidelity{Preview, Full}` on the decode seam (`decode/ImageDecoder.h`), plus a
`decodeFile(path, Fidelity)` overload whose **default forwards to the existing full-quality
`decodeFile(path)`** — so no implementor is broken by it existing, and a decoder with no cheaper mode
(`AndroidImageDecoder`, the test fakes) costs nothing to keep. `NativeImageDecoder` overrides it and
sets `user_qual = 0` for `Preview`. `PinnedDecoder` forwards, pinned exactly as the full path is: a
cheaper demosaic is still a demosaic and LibRaw's OpenMP team is sized from the environment either
way (R-CPU-2c).

Two callers ask for `Preview`:
- **`ProjectLoader`** — the load, which is what D-24 was about;
- **`RenderService::ensureSource`**, by passing its existing `needFullRes` through the `SourceLoader`
  seam. This is the part that matters more than the load: R-MEM's eviction means a cold slot is
  rehydrated from the file for the rest of the session, and every one of those rehydrations is for a
  preview.

Export is the one caller that asks for `Full`, through the same seam, on `renderFull`.

**`user_qual`, not `half_size`** — the dimensions stay **identical**, so crop rectangles, normalised
mask geometry and every slot's coordinates stay valid and a full-fidelity re-decode drops straight
into the same slot. That is what makes this a contained change instead of a coordinate migration.

**Why it is now barely a choice.** D-24 offered "re-decode at export" or "re-decode in the
background" and preferred the first as contained and reversible. R-MEM-5/D-44 then changed the
architecture underneath it: the load uses `addImagePreviewOnly` and keeps **no full-resolution
source**, so `renderFull` was already going back to the file. Option (1) had become the architecture;
what was missing was only asking for the cheap demosaic on the way in.

**The trade, stated rather than buried:** a preview is built from a bilinear demosaic while the
exported file comes from the quality one, so the two are not bit-identical. At `previewEdge` the
difference is not visible — that is why the load is allowed to be cheap — but it is real, and it is
what buys the 7x. Shipping bilinear *everywhere* remains explicitly not the plan: silently lowering
output quality is the one thing a photo editor may not trade for speed.

**Guarded by** `cosmo_core_tests::a_load_decodes_cheaply_and_an_export_decodes_properly`, which
**counts the asks** — a load must produce zero full-fidelity decodes, an export must produce one per
photo, and neither may leak into the other. Counting is the only available guard: this is a
requirement about which of two code paths runs, and it is invisible in the output, which is exactly
why silently exporting from a bilinear decode could have gone unnoticed. The test also pins that the
un-hinted `decodeFile(path)` overload still means **Full**, so a caller that does not know about
fidelity is never quietly given the cheap answer.

```
[PASS] a_load_decodes_cheaply_and_an_export_decodes_properly (load: 2 preview / 0 full, export: 2 full)
```

### DR-PREVIEW-6a Garbage arriving at a lookup table may not kill the process (D-48, D-49, D-36)
A user's core dump while dragging an exposure slider. Two defects, and both were regressions from
this plan's own commits.

**The crash (D-48).** `color::srgbEncode` became a 4096-knot table in T0.2 (`8a66c42`) with the guard
spelled `if (x <= 0) … if (x >= 1) …`. **Every comparison with NaN is false**, so a NaN passed both,
`(int)(NaN * 4095)` is undefined (INT_MIN in practice) and `lut[INT_MIN]` read unmapped memory. The
symbolised trace is exactly that: `sampleTf` ← `srgbEncode` ← `encodeInPlace`'s lambda ← a pool
worker.

This is **D-36**, filed four days earlier against `ToneCurve::sampleLut`, with the identical clamp
and the identical reasoning — and making the transfer functions tables gave it two more sites and
made them reachable on every colour channel of every pixel of every frame instead of only when a
tone curve was in use. Before that commit `srgbEncode` called `std::pow`, which returns NaN
harmlessly. **The optimisation converted a wrong-pixel bug into a crash**, which is the part worth
remembering: the LUT was measured for accuracy (1.6e-5) and for speed, and never once for what it
does with a value the old code tolerated.

**As built**, the class rather than the site. Every float-to-index conversion now guards NaN-safely
**and** clamps the index:

| site | before | after |
|---|---|---|
| `sampleTf` (both tables) | `x <= 0` / `x >= 1`, unclamped index | `!(x > 0)` / `!(x < 1)`, index clamped |
| `ToneCurve::sampleLut` | `d < 0` / `d > 1` (D-36) | `!(d > 0)`, index clamped |
| `ColorMixer::sampleCyclic` | survived only because `INT_MIN % 256 == 0`; returned NaN | non-finite hue contributes nothing |
| `clamp01` | NaN through to `(uint8_t)(NaN*255)`, undefined | NaN → 0 |
| `Histogram::binOf` | **already correct** | unchanged — it is the pattern the rest now follow |

`binOf` is worth naming: it clamps the **index after the cast** instead of trusting a check on the
input, which is why it was the only one of the five that was never broken. That is now the rule —
*an index derived from a float is clamped where it is used, never trusted because something upstream
checked the input.*

**And the value is stopped earlier**, D-36's other recommendation, split into two halves because a
file and a command deserve different answers (`EditParamsIO`):
- `firstNonFiniteParam` — **strict**. A `set` carrying a NaN or an infinity is refused **naming the
  field** (`set: exposure is not a finite number`), because nothing legitimate sends one and a
  refusal is debuggable. Every UI slider sends a finite decimal, so nothing real is refused.
- `sanitizeParams` — **lenient**. A `.cmp`/`.cosmo` project or `.apf` preset is **repaired** to the
  neutral value and the count is emitted as an `info` event, because refusing to open somebody's work
  over one stray key is the worse failure. Neutral means *that field's* default — 6500 for `temp`, 1
  for `cropW`, not 0 — read positionally through the same walk so there is no second table of
  defaults to drift.

**Where the NaN came from (D-49).** Not from any processor — from the pool. `Pool::stop()` iterated
and cleared the worker set **outside `mMu`**, which it had to (joining under the mutex the joinee
waits on deadlocks) and nothing replaced the guard. `ThreadBudget::endLoad()` calls `par::setThreads`
from whichever thread finishes a load while the render worker is inside `parallelFor`, and
R-LOADPERF-3 streams decoded images into a **live** editor — so "a load finishes while the
photographer drags a slider" is the normal case. Two concurrent stops could leave a worker
**unjoined**; it then ran a batch whose owner had returned and called a **destroyed
`std::function`** whose captured image pointer was freed memory. The garbage floats became the NaN.

Fixed with a dedicated `mLifecycleMu` guarding the worker set and the whole stop-then-spawn
sequence, always taken before `mMu` and never after; and `parallelFor` now only touches the
lifecycle when the size is actually wrong, so the common call does none.

**Two more things, added because the first fix left the failure quiet.**

*The overflow is stopped at its source.* `set exposure=250` is a **finite** parameter, so the
non-finite guard cannot catch it — the overflow happens in the derived gain, where `2^250` is `+inf`,
and inf becomes NaN at the first `inf - inf`. `Exposure::update` now clamps the gain to a
huge-but-finite bound, so an absurd value renders **white**, which is what D-36 said the expected
behaviour was. The engine clamps to 1.0 on output anyway, so nothing a photographer can see changes.

*And a NaN that still gets through says so.* Making a crash into a substituted zero means the next
occurrence would be invisible, which is a worse kind of bug to own. So the guard **counts** what it
substitutes (`color::takeNonFiniteCount()`, a relaxed atomic on the branch that is normally not
taken, so it is free), `RenderService` reads and resets it per frame onto `Frame::nonFinite`, and
`frame.ready` appends `nonfinite=N` when it is not zero:

```
$ cosmo-cc --watch ... set exposure=250        # BEFORE the gain clamp
[evt] frame.ready slot=0 width=2400 ms=93.756 nonfinite=80403 level=0
$ cosmo-cc --watch ... set exposure=250        # AFTER
[evt] frame.ready slot=0 width=2400 ms=94.095 level=0
```

The first line is what "a NaN reached a frame" now looks like in the journal — a number, on the frame
it happened to, instead of a core dump or a mystery. The second is the same command with the gain
clamped: no NaN was produced at all.

**Guarded by**, all verified to fail against the pre-fix code:
- `A_NaN_cannot_index_a_lookup_table_out_of_bounds` — segfaults pre-fix; also asserts that
  `exposure=250` yields finite, blown colour channels (and caught its own first version, which
  checked alpha too — alpha is passed through by every colour op);
- `Non_finite_parameters_are_refused_or_neutralised` — including `guardedParamScalarCount() == 58`,
  so adding an `EditParams` field without listing it fails a build rather than leaving it unguarded;
- `ParallelFor_survives_setThreads_racing_against_a_live_batch` — pre-fix: run 1 **segfaults**,
  run 2 **hangs**; post-fix, three runs of ~550,000 batches, clean.

**And a note on how it was found**, because it says something about the tools: **ASan+UBSan on
`cosmo-cc` found nothing, twice.** The race needs a load finishing against a live drag, which the CLI
never does. It was found by symbolising the user's backtrace — one `addr2line` command — and then by
writing a test aimed at the specific lifetime edge. Across all three pool defects the pattern is the
same: every correctness argument was about the **work** (do all chunks run, exactly once, with
identical results) and every real failure was about **lifetime** (who is still inside when this
object dies). A pool needs a test per lifetime edge, not per work property.

### DR-CURVE-3 A gesture in flight outranks the model (D-50)
Reported as "alt+drag used to show a bezier curve, now it can't". It was a real regression, and it
was not in the curve editor: `cosmo_widget_tests::curveAltDragMakesSmoothSpline` drives
`CurvePanel::handleGesture` directly and had been passing the whole time.

**The mechanism.** Alt+drag is a two-event gesture with state in between. On `Down`,
`CurvePanel` sets `smooth = true` on the picked node and remembers `mDragKind = 3`; it does **not**
emit anything, because nothing has moved yet. The handles are then written on the first `Drag`.

**R-SVC-12 re-seeds every panel from the view-model whenever the model's revision moves** — and a
revision moves every time a frame lands, which during editing is every few tens of milliseconds. So
`RightColumn::syncToSlot` → `CurvePanel::setCurves` ran *between the Down and the Drag of one
gesture*, carrying a model that had never heard of the smooth flag, and flattened the node back to a
corner. The Drag then wrote `ix/iy/ox/oy` onto a point whose `smooth` is false — which
`curve::sampleSeg` ignores by definition — so the bezier the user was dragging out never appeared.

That also explains why it "used to" work: with no photo loaded there are no frames, so no re-seed,
so it works. The failing test in this file needed a **loaded photo** before it could reproduce at
all, which is why the Rig gained `loadFakePhoto()`.

**As built:** `setCurves` returns early while `mDragIdx >= 0`. The rule is general and is stated
where it is enforced —

> **State the user is actively editing may not be overwritten by a refresh.**

— which is the same rule R-VIEW-1a states for pixels ("never write into a layer that is on screen")
and D-34 states for slider values ("refresh before emit"). Skipping is safe: an undo, a preset or a
selection change cannot arrive while a button is held, and the re-seed after the release is
unconditional.

**Applied to every editor with the same shape**, because one fix at one site would have left the
others waiting to be reported:
- `CurvePanel::setCurves` — the reported one;
- `HueCurveEditor::setPoints` — the mixer curves, identical alt-on-press mechanism;
- `MaskOverlay::setMask` / `updateMask` — geometry only; **visibility still applies**, because a
  mask being deselected mid-drag must still disappear.

**Guarded by** `cosmo_ui_tests::curveAltDragSurvivesTheRoundTripThroughTheModel`, which drives
`App::pointer` with the Alt modifier held for the whole gesture — press, every move and the release,
which is what GTK reports — and then asserts what the widget test cannot see: that the node is
smooth, that the handles are **symmetric** (an alt drag on a *handle* is what breaks symmetry), that
`CosmoService`'s own params carry the smooth node with its offsets, and that a further re-bind does
not flatten it again. It fails on all four counts against the pre-fix code, and only reproduces with
a photo loaded.

### DR-VIEW-3 The split seam is grabbable and slides (R-VIEW-3, PARITY #6)
`PhotoCanvas` had Before/Split/After but the seam was `w * 0.5` in three places — the clip width, the
divider's x, and nothing else — so there was nothing to drag. PARITY #6, the last sub-gap in a
feature otherwise at parity.

**As built.** `mSplitPos` is an `AnimatedProperty` in the canvas, default 0.5, read by `layout()`
every frame (which is why one property serves both a drag and an eased re-centre with no extra
plumbing). It is **presentation** and stays in the view (R-SVC-4): where *this* window is comparing
is not something the project contains, so it is not in `AppModel`, is not persisted, and a second
front end may have its own.

Five decisions, each of which would be a bug the other way:
- **The grab area is the shared pick radius, not the line width.** The seam draws 1.5 px and nobody
  can hit that, so `onSeam()` uses `metrics::anchorHitRadius()` — the same 13 px the curve and mask
  editors use, so "how close counts as on it" is one number across the app.
- **It moves by the drag, not to the pointer.** The pointer-to-seam offset is kept at the grab and
  added back on every move. That is D-32's lesson applied before it could recur: a generous pick
  radius without it means grabbing the seam 11 px off-centre teleports it 11 px.
- **A drag does not ease.** R-G-1 governs what the app changes on the user's behalf; in direct
  manipulation the pointer *is* the animation and easing reads as lag. Local precedent already says
  so — `panBy`/`zoomAbout` apply immediately. What the app moves by itself still eases: the
  Split fade (R-VIEW-2) is untouched, and a **double-click re-centres over 180 ms**.
- **Hover is the affordance.** The seam brightens (0.55 → 0.95 alpha) and thickens (1.5 → 3 px) over
  the standard 120 ms, because the HAL has no cursor to change and a 1.5 px line gives no hint that
  it can be grabbed. Both are recomputed in `layout()` from the **eased** hover amount every frame —
  R-G-1 clause (d): a value derived from an animated one is re-derived from it, or it snaps.
- **It is a hit test, not a mode, and it never leaves the photo.** `onSeam()` is false whenever the
  seam is not on screen, so a press in Before/After still reaches the pan; the seam check runs
  *before* the pan so a press on it slides the seam even while zoomed; and the position is clamped to
  one pick radius from each edge, because a seam at the very edge has nothing left to compare and
  nothing left to grab it by.

**Guarded by** `cosmo_ui_tests::splitSeamCanBeDraggedAndRecentres` (14 assertions): the seam does not
claim a press while hidden; it does once Split is on via the pill; it travels 200.0 px for a 200 px
drag grabbed 9 px off-centre (a teleport would read 209); the clipped before-half is as wide as the
seam; dragging past either edge clamps inside but still travels most of the way; and the re-centre
produces **intermediate frames** (9 of them) before landing — a snap would pass an "it arrives" test,
which is why travel is what is asserted.

**Looked at:** `cosmo_shots --only editor-split-seam`, photographed mid-drag with the button still
down so the hover brighten and the thickened line are in the frame — at rest they would have faded
and the shot would not show the affordance at all.

### DR-CROP-1/2/4 A ratio means the photo's ratio, and Free unlocks instead of resetting (R-CROP-1/2/4)
Three of the reported crop complaints share one cause: `XformPanel`'s aspect chips wrote a rectangle
and knew nothing else.

**R-CROP-1 — the ratio was computed against a square.** The old handler said so itself: *"without the
source image's real pixel dimensions plumbed into this panel, the target ratio is applied against a
normalized square — exact for a square source, directionally correct otherwise."* Crop is stored
normalised (0..1 per axis), so a pixel ratio only becomes a normalised one once the photo's shape is
known: `cropW/cropH = r · sourceHeight/sourceWidth`. On a 3000×2000 photo, "16:9" produced 16:10.7.

As built, the dimensions are plumbed: `EditEngine::sourceSize(slot)` reads the per-slot
`srcWidth/srcHeight` (kept even when the pixels are evicted, so a preview-only slot can still answer)
→ `RenderService::sourceSize` → `AppModel::sourceWidth/sourceHeight` → `XformPanel::State`. **Refreshed
on frame arrival as well as in `refreshModel`**, and that is not belt-and-braces: image adds are
*queued* to the render worker, so a `refreshModel` at the end of a load can run before the worker has
applied them and read {0,0} — which it did, and a landing frame is proof the slot exists.

```
$ cosmo-cc state print          # 3000x2000 source
sourceWidth=3000
sourceHeight=2000
```

**R-CROP-2 — "Free" destroyed the crop.** Free ran the same code as every other chip with `r = 0`,
fell through to `w = h = 1`, and wrote a full-frame rectangle. So the one control whose job is *stop
constraining me* was the one that threw the framing away. Free now changes **only** the lock, via a
new `onAspectLockChange` notification — the rectangle is untouched.

The lock is reported separately from the crop on purpose: it is a **mode**, not a value. A crop
arriving from elsewhere (a preset, an undo, the box on the photo) must not silently relight a
different chip, and Free must be able to unlock without emitting an edit at all.

**R-CROP-3 — picking a ratio keeps your framing.** `crop::applyRatio` reshapes the crop *already
there* about its own centre instead of resetting to a centred box over the whole photo. A photographer
who has framed a shot and then asks for 16:9 wants their framing at 16:9.

**R-CROP-4 — Custom.** A seventh chip, plus two fields. `TextBox` has no commit callback, so they are
polled in `advance()` — the same thing `HomeScreen`'s search box does — and applied only when the
**parsed** ratio changes, so typing "1" on the way to "16" does not re-crop the photo to a shape
nobody asked for. The value survives the session, so re-picking Custom does not forget it.

**The arithmetic lives in one header**, `widgets/CropGeometry.h`: `normalisedRatio`, `applyRatio`,
`clampToFrame`, `partAt`, `resizeBy`, `moveTo`. Free functions, no state, no widgets — because the
panel that types a ratio in and the box that drags a corner have to agree *exactly*, and the surest
way to make two callers agree is one implementation rather than two careful ones. It is also directly
testable, which is why the 27 assertions below are unit tests and not UI ones.

**Guarded by** five tests in `cosmo_widget_tests`: the ratio is against the photo's shape (asserting
the resulting box really is 16:9 **in pixels** — 3000×1688 = 1.7778); picking a ratio preserves the
centre and is **not** a centred reset; a crop is never degenerate and slides rather than shrinks when
dragged off-frame; a locked ratio constrains the shape but never the position, and an edge drag moves
the *other* axis rather than being refused; and corners beat edges in the hit test while the interior
is a **Move** — the gesture the user reported missing.

**Looked at:** `cosmo_shots --only editor-crop` → `editor-crop-free`, `editor-crop-16x9`,
`editor-crop-custom`. The last shows all seven chips with Custom lit and the `16 : 10` fields under it.

### DR-CROP-3/5 The crop box on the photo (R-CROP-3, R-CROP-5, PARITY #3)
The half that was missing outright. "When a ratio is locked user can freely choose region" had no
answer because there was **no crop box at all** — only four numbers in a panel.

`widgets/CropOverlay.{h,cpp}`, a sibling of `MaskOverlay` and deliberately modelled on it: same place
in the z-order (above the image, below the compare pill), same click-through-while-inactive contract,
same normalised coordinate space, same fitted rect from `ImageView::fittedRect` so it tracks zoom and
pan. It appears with the Xform tab the way the mask overlay appears with the Mask tab, and fades in
over 180 ms rather than flipping `visible` (R-G-1).

**Gestures**, all through `CropGeometry.h` so the panel and the box cannot disagree:
- **drag inside → move the region.** The gesture the user reported missing. A move is *never*
  constrained by the ratio lock: the lock is about shape.
- **drag a corner → resize**, ratio maintained by driving height from width.
- **drag an edge → resize one side**; with a ratio locked the *other* axis follows about the box's
  centre line rather than the gesture being refused, which is what makes a lock feel like a
  constraint instead of a wall.
- Corners beat edges in the hit test, because a corner sits inside both edges' bands and is the
  harder target. The grab band is `metrics::anchorHitRadius()` — the same 13 px as everywhere else.
- **The pointer-to-anchor offset is kept and added back**, so a corner grabbed 10 px off-centre
  resizes *by* the drag rather than jumping under the pointer (D-32, applied before it could recur).

**Two bugs found by the test while building it**, both worth recording:

1. **`DragStart` re-picked the part.** The claim ran on `Down || DragStart`, and `DragStart` arrives
   *after* the drag threshold — so the pointer had already left the spot it pressed, the hit test at
   the new position returned a different part, and a **corner grab silently became an edge grab**
   (and an edge grab a move). The resize then moved the wrong axis, or nothing. A part is now claimed
   only when none is claimed: the same principle as D-50, a gesture in flight outranks a fresh hit
   test.
2. **The crop was sent as four keys.** `set cropX=… cropY=…` is rejected with "no field matched",
   silently — `EditParamsIO`'s key is the single blob `crop=x,y,w,h`. Every drag looked like it did
   nothing. Routing `set` through the params codec is what makes it reach exactly what a project file
   reaches; the corollary is that the key has to be the codec's.

   Related, and fixed with it: the edit goes out through `RightColumn::writeCrop`, not
   `App::emitCommand`. `emitCommand` **drops the command** when the host has not wired `onCommand` —
   which is every shot rig and every test — while `RightColumn`'s channel has the
   direct-to-service fallback. The mask overlay already routed through `RightColumn` for this reason.

**The photo is rendered UNCROPPED while the box is up.** Without that you can only ever shrink a crop
— never move it outside what is already kept, never grow it back — because the photo on screen *is*
the crop. `EditSession::setCropPreviewMode` existed for exactly this and **nothing had ever called
it**; it is now toggled with the tab, and only on the change (submitting every frame would record a
history entry per frame). The slot's real crop is untouched.

**Drawing:** the discarded area dimmed as four rectangles around the box rather than one with a hole
— the HAL has no even-odd fill, and two stacked alphas over the kept area would read as a different
exposure. Thirds grid over what is kept, a 1 px border, and corner *brackets* rather than dots
because they say "this corner is a handle" without covering the photo. The brackets brighten and
thicken from the **eased** hover amount, recomputed every frame (R-G-1 clause d).

**Guarded by** `cosmo_ui_tests::cropBoxMovesTheRegionAndKeepsALockedRatio` — 24 assertions: inactive
and click-through until the Xform tab opens; the box really is 16:9 **in pixels** on a 3:2 photo; the
interior hit-tests as **Move**; dragging inside moves the region and changes neither the shape nor the
other axis, *with a ratio locked*; the service receives it; a corner drag resizes and the ratio holds;
Free unlocks and leaves the rectangle **exactly** where it was; and a free edge drag moves one axis
only.

**Looked at:** `editor-crop-16x9` — the photo drawn uncropped, the 16:9 region bright-bordered inside
it, the discarded strips visibly dimmed, and the 16:9 chip lit in the panel.

### DR-CROP-3a A locked ratio survives the frame clamp (R-CROP-3, R-CROP-6, D-51)
Reported: *"when use fixed ratio, I drag the corner out of image region, it result in the ratio got
change due to height still expand but width is limited."*

`resizeBy` derived a ratio-correct `(w, h)` and then called `clampToFrame`, which clamps the two axes
**independently** — correct for a free crop, fatal for a locked one. Whichever axis reached the frame
first stopped while the other kept following the pointer, and at any real overshoot both saturated at
1.0 and the box became the whole frame: **10 of 11 handles produced `1.0000x1.0000`**, i.e. 1:1
whatever ratio was asked for.

Neither piece was wrong on its own. The ratio maths was right and the per-axis clamp is right where
it belongs; **composing them was the defect**, because a clamp does not know it is holding a shape.

**As built.** The locked branch of `resizeBy` is written around an explicit **anchor** — the handle
opposite the one being dragged, which by definition must not move — with one `fitKeepingRatio()` call
per case:

| handle | anchor | room to grow |
|---|---|---|
| a corner | the opposite corner | to the frame in both axes |
| a vertical edge (Left/Right) | the opposite edge | its own axis to the frame; the other about the box's centre line |
| a horizontal edge (Top/Bottom) | the opposite edge | mirror of the above |

`fitKeepingRatio` scales **both** axes by one factor, so the shape cannot drift, and applies the
minimum size as a pair for the same reason. Placement then uses the new `clampPositionOnly`, which
slides the box without touching its size. `clampToFrame` keeps its per-axis behaviour — it is what the
free path wants — and now carries a comment naming this defect so the next caller does not repeat it.
An edge drag growing the *other* axis about the centre line is deliberate: an edge drag must not
appear to slide the box sideways.

**Measured, post-fix** — every handle dragged well past every edge, ratio exact to 1e-6:

```
bottom-right, far past both edges: 1.77778 (wanted 1.77778), box 0.3000,0.3000 0.7000x0.3938
right edge,   far past the right:  1.77778 (wanted 1.77778), box 0.3000,0.2156 0.7000x0.3937
bottom edge,  far past the bottom: 1.77778 (wanted 1.77778), box 0.0000,0.3000 1.0000x0.5625
through the app, 1:1 dragged 900 px off the photo: 1.0000, box 0.167,0.000 0.667x1.000
```

That last line is the largest square that fits a 96×64 photo — 64×64 px — with the un-dragged corner
where it was.

**Guarded by** `cropLockedRatioSurvivesADragOutsideTheImage` (all four corners and all four edges,
past every edge in both directions, plus a **tall** ratio so the fix cannot be "whichever axis happens
to be the wide one", asserting shape, containment, non-degeneracy and that the anchor stays put) and
`cropLockedRatioHoldsWhenDraggedOffThePhoto` (the same through `App::pointer`, since the report was
about the live window and the path from a pointer outside the canvas to a normalised coordinate runs
through the fitted rect and the gesture router). Both fail against the pre-fix clamp.

**Why the earlier test missed it**, recorded because it generalises: `cropMoveAndResizeRespectTheLock`
did assert that a locked resize keeps the ratio — and dragged **inside** the frame every time, so the
clamp it would have to survive never fired. *A constraint has to be tested at the boundary that
competes with it.* A ratio lock and a frame clamp are two constraints on one rectangle; the only
interesting case is where they disagree.

### DR-CROP-7 Entering and leaving the crop is a zoom (R-CROP-7, R-G-1, D-52)
The crop box is drawn over the **uncropped** photo (R-CROP-5) and the editor otherwise shows the
**cropped** one, so opening or closing the Xform tab changes what the photo is. I wired that as a
boolean plus one re-render, which is a one-frame swap of the most visible property in the app.

**As built.** `EditSession::setCropPreviewMode(bool)` became `setCropPreviewAmount(double t)`, and
`applyCropPreview` lerps the rendered crop toward the full frame:

```cpp
p.cropX *= (1 - t);   p.cropW += (1 - p.cropW) * t;
p.cropY *= (1 - t);   p.cropH += (1 - p.cropH) * t;
```

`App` eases `t` with an `AnimatedProperty` over **220 ms** (a touch longer than the 180 ms
cross-fades, because it moves the whole picture) and submits a render on every frame the value
changes. Because the engine renders each intermediate framing for real, this is a true zoom — not a
resampled blow-up of the previous frame, which is what animating the view's transform would have
given.

Three consequences, all deliberate:

1. **The transition renders coarse.** Fourteen full-resolution renders inside 220 ms is unaffordable
   on an A733, so they go out with **R-PREVIEW-1's interactive intent** — whichever pyramid level
   meets the 33 ms budget — with one full-level render when the motion settles. `submitRefine` gained
   an intent parameter, and `level < 0` means "let the intent choose", which is what a transition
   wants: many cheap frames without pretending to know what this machine can afford. Neither path
   records history; a transition is not an edit.
2. **A zoom does not cross-dissolve.** `PhotoCanvas::setGeometricTransition(true)` makes an arriving
   render land immediately. R-VIEW-1 dissolves because a *content* change must not pop; successive
   frames of a zoom are not a content change, and R-VIEW-1a's hold would have dropped most of them,
   turning the motion into a stutter. R-VIEW-1c already skipped the dissolve for a differently-shaped
   frame — this states the same reasoning as a mode rather than leaving a 0.5%-tolerance shape
   comparison to notice it.
3. **The box converges onto the crop.** `CropOverlay::setRenderedFraming` gives it the framing being
   rendered, and every coordinate conversion goes *through* it — so at rest (framing = the whole
   photo) the maths collapses to what it was, and mid-zoom the box shrinks from covering everything to
   its true rectangle. It also refuses gestures until `settled()`, because the mapping from pixels to
   the photo is moving while the framing is.

**Guarded by** `leavingAndEnteringTheCropZoomsRatherThanCutting`, which asserts R-G-1's compliance
clause and not the outcome — a snap arrives too, sooner. It requires frames whose rendered framing is
**strictly between** the crop and the whole photo (12 each way), monotonic travel, exact landings at
both ends, and that the overlay reports unsettled and refuses a press mid-flight. Against the
one-frame version it reports `travelled through 0 intermediate framings` in both directions.

**Looked at:** `editor-crop-zoom-{000-open,060-mid,140-mid,999-closed}` — the two mid frames show the
photo part-way between the crop and the whole frame with the box converging onto it.

### DR-HOME-1c Closing the app asks about unsaved work (R-HOME-1c, D-53)
`isDirty()` guarded exactly one exit — `App::requestHome`, the wordmark back to the launcher. The
host wired only GTK's `destroy` signal and there was **no `delete-event` handler at all**, so
clicking the window's close button discarded an entire editing session with no warning. Found in the
release audit, then asked for directly.

**As built.** `App::requestQuit()` is `requestHome`'s twin: a clean project calls `onQuitApproved`
immediately, a dirty one raises the **same** modal with the same three buttons in the same order
(Cancel · Don't save · Save - DR-FAMILY-12; it read Discard), because a user who has answered that question once should not have to read
it again. The host's `delete-event` handler **returns TRUE** — refusing the close — and calls
`requestQuit()`; `onQuitApproved` is wired to `gtk_main_quit`. Refusing matters: the dialog is drawn
*inside* the window, so a window that has already begun closing has nowhere to ask.

A `quit` command from a script or the control socket is **not** second-guessed. This is about the exit
a person takes.

**And the modal grew a keyboard**, which it needed anyway: `ConfirmDialog::handleKey` binds Escape to
cancel and Enter to the primary action, and swallows everything else — a modal that lets keys through
to the editor behind it is a modal in name only. The **destructive** action is deliberately *not*
bound: "discard my work" should cost a deliberate click, not a stray Return on a dialog nobody read.
Routed before the tree in `App::key` and before the host's accelerators in `onKey`, so Ctrl+S behind
an unsaved-changes prompt cannot start a second save while the first question is still up.

`activate(i)` / `cancel()` / `confirmDefault()` / `confirmDestructive()` are public because the
keyboard needs them — which also means a headless test answers the dialog through the real API rather
than a test-only hook. The action is copied out and the dialog closed *before* it runs, because an
action may raise another modal (Save can open a file chooser) and two dialogs both believing they own
the input is a bug waiting to happen.

**Guarded by** `cosmo_ui_tests::closingTheAppAsksAboutUnsavedWork`: a clean project closes with no
question; a real edit makes it dirty; a dirty project does **not** close on its own; the modal is in
the tree; **Escape** cancels and neither closes the app nor quietly marks the work clean; and Discard
closes it and clears the flag.

### DR-WB-1/2 White balance by picking what should be white (R-WB-1, R-WB-2)
Three layers, one per job. `EditEngine::sampleSourceLinear` box-averages the **source** pixels in
linear light around a normalised point — pre-pipeline, because "this should be white" is a statement
about the photograph and a picker that read the rendered frame would fold the exposure and curve into
its answer. `color::solveNeutralWhiteBalance` is the algebraic inverse of `kelvinToRgbGain` and sits
beside it, because an inverse kept anywhere else drifts from the function it inverts:

```
after WB:  r·gr = g·gg = b·gb
from r,b:  w = (b − r) / (0.45·(r + b))        ->  kelvin = 6500·(1 + w)
from g:    t = (1 − r(1+0.45w)/g) / 0.30       ->  tint   = 150·t
```
The luminance normalisation inside `kelvinToRgbGain` divides all three gains by one factor, so it
cannot affect those equalities and is ignored — which is why the solve is exact rather than iterative.
`CosmoService::pickWhiteBalance` then applies the result through the **same params path a slider
uses**, so the picker lands one history entry, one event and one render.

Reachable as `wb pick --x 0.5 --y 0.5` (R-SVC-2). In the UI an eyedropper on the **COLOUR** section
header arms it — a tool belongs to the scope it acts on — and the next click on the photo samples
there. `ParamPanel::Section` gained a generic optional header action for this. Arming is view state
(which click means what is presentation); the solve is behaviour. It **disarms after one sample**,
including a failed one, so the pointer never keeps meaning something unexpected.

It refuses rather than invents: a patch too dark to carry colour gets
`"that area is too dark to balance — pick somewhere brighter"` and the sliders are left alone.

**R-WB-2, and this is what made the feature actually work.** The first version corrected only half of
a real cast, because `toKelvin` mapped the slider to **3000..10000 K** while its own comment claimed
2000..50000 K. The picker solved 11923 K and the clamp threw it away. The mapping is now linear in
**mired** (10⁶/K) over **2000..19500 K** — mired because equal slider distances should be equal
visible steps, and 19500 K because that is `kelvinToRgbGain`'s own ceiling (`w` clamps at 2.0). Stored
values are untouched: `temp` is kelvin in `EditParams`, so a project keeps its value and only the
slider position moves. See **D-54**.

**Guarded by** `cosmo_core_tests::picking_a_white_point_sets_temp_and_tint`, whose central assertion
is not "the temperature went up" but that the picked gains **actually neutralise the sampled colour** —
applying `kelvinToRgbGain(temp, tint)` to the sampled RGB must leave the three channels equal. That is
the assertion that would catch an inverse drifting from its forward function:

```
balanced spread = 0.0000% (was 52.4%)          picked temp=11923K tint=-91.4
```

It also checks that a pick is **one** undoable step and that undo returns to the neutral white, that
out-of-range coordinates are refused with a message, and — via the new
`history_advances_without_a_view` — that history steps at all without a view, which it did not
(**D-55**: only `App` and `PhoneApp` ever advanced the session's clock, so every headless edit merged
into one node).

### DR-SVC-9a A slot's size is known when the add is queued, not when the worker gets to it (R-SVC-9, D-56)
`RenderService::addImage` queues the pixels for the render worker and returns a slot id at once, so
anything derived from the slot's contents has a window in which the engine knows nothing about it.
`sourceSize` used to ask the engine and got `{0,0}` inside that window — while `sourceWidth`/
`sourceHeight` sit in the **stable** dump, because a photo's dimensions are a property of the file.
The front end that had pumped more times printed the size and the one that had not printed `0`: two
front ends given identical commands disagreeing, which is the one thing R-SVC-9 exists to forbid.

The size is now recorded when the add is **queued** (`RenderService::mSourceSizes`, written by both
`addImage` overloads on both builds, read by `recordedSourceSize`) and `sourceSize` answers from it,
falling back to the engine. It is known at ingest and never changes, so there was nothing to wait
for — and the answer now also survives eviction, which the engine's could not.

What still legitimately waits for the worker is anything that reads **pixels** —
`sampleSourceLinear`, and therefore `wb pick`. Refusing there is correct, and a GUI cannot reach the
refusal because a user cannot click a photo that is not on the stage yet; the headless tests enforce
that order with `pumpUntilFrame`, and `pumpUntilIdle` reports the clock it reached so a caller's
clock stays monotonic (a clock that goes backwards makes the service's coalesce and settle windows
never elapse).

### DR-INFO-1/2 Image information: what the file says about itself (R-INFO-1, R-INFO-2)
Four layers, one per job, and the seam is the point.

**The reader.** `IImageDecoder::readMetadata` (`core/decode/ImageDecoder.h:117`) returns
`ImageMetadata` — a flat list of label/value pairs (`ImageDecoder.h:56`), not typed fields, because
the set differs per format and the panel's job is to show what the file carries.
`NativeImageDecoder::readMetadata` (`NativeImageDecoder.cpp:350`) uses LibRaw's `open_file` **without
`unpack`** for a RAW — make, model, lens, sizes, ISO, shutter, aperture, focal length, timestamp,
artist, description and the as-shot WB multipliers — and falls back to `cosmo_v2::exif::read` for
everything else. Neither path decodes: a 26 MB demosaic to print an ISO would be absurd, and the
panel has to answer for a photo whose pixels R-MEM-1 has already evicted.

`core/decode/Exif.cpp` is the JPEG reader: walk the markers, remember the APP1/Exif block **and keep
going** (SOF comes after APP1, and returning at the Exif segment is exactly how the dimensions went
missing), then parse IFD0 plus the Exif sub-IFD for the ~15 tags the panel names.
`tiffBlockOf(path, sofW, sofH)` (`Exif.cpp:19,40`) is where the SOF walk lives, and it is the reason
**Dimensions is a property of the file**: taking it from the engine's frame instead made two
identical runs disagree, because the engine only knows a photo's size once a frame has landed, and
R-SVC-9 promises two front ends given the same commands print the same state.

**The host wrapper.** `PinnedDecoder::readMetadata` (`PinnedDecoder.h:87`) forwards to the real
decoder and is the **one** forwarder there that does not pin an OpenMP team — there is no team to
size when nothing is demosaiced. It exists because the base's default returns nothing: the panel came
up blank on a file whose Exif a standalone harness read perfectly, and one line of the core test now
holds that shut.

**The service.** `Command::Kind::Metadata` (`service/Command.h:99`, grammar at `Command.cpp:368`) is
handled by `CosmoService::readMetadata` (`CosmoService.cpp:477`): resolve the node (`-1` = the
selection), refuse a group or a photo with no file with a reason, then assemble `Path`, `File size`,
the decoder's rows, and — only if the decoder gave none — the engine's dimensions as a fallback. The
answer lands in `AppModel::metadataNode` / `metadataName` / `metadata` (`AppModel.h:208`) and is
dumped by `formatModel` (`AppModelCodec.cpp:165`), so `metadata` + `state print` asserts the reader
with no GUI. The file's NAME is the heading, not a row: a row repeating the heading costs a line and
says nothing.

**The view.** `widgets/InfoDialog.{h,cpp}` is a modal card in ConfirmDialog's chrome and timings
(150 ms in, 120 ms out) with a two-column list that **scrolls** — 16 rows exceed the 292.5 px body
cap, which itself yields to the window so the card stays on a 720p screen. The value column takes
the mono face when the value `looksNumeric`, decided from the value rather than carried per row,
because a presentation flag on a service-produced list is exactly where R-SVC-4 leaks. Labels and
values are elided to fit (paths from the left, so the filename survives). `App::openImageInfo`
(`App.cpp:563`) dispatches the command and opens the dialog only if rows came back; the menu item is
added in `openEditContext` (`App.cpp:615`), above Delete and only for non-group cells.

Covered by `test_metadata_reads_the_file_without_decoding_it` (which builds a real Exif JPEG in
40 lines rather than committing a binary fixture, and asserts the decode count does not move),
`rightClickShowsTheImageInformation` (the whole route: right-click, menu item, rows, eased scroll,
Escape) and the `editor-context-menu` / `editor-image-info` / `editor-image-info-scrolled` shots.

### DR-MASK-6 (core) A mask can be a shape the user draws (R-MASK-6)
`MaskParams` gains `Path = 3` and `std::vector<CurvePoint> path`
(`engine/EditParams.h:38,56`) — a **closed** outline, stored in the order the points were placed.

`CurvePoint` is reused because a path point is exactly what it already models: a position, two
independent tangent handles and a corner/smooth flag. What is *not* reused is `curve::sample`,
which **sorts by x** because a tone curve is a function of x; a closed outline is not, and a sort
would silently reorder a shape that doubles back into a different one. `maskPathPolygon`
(`engine/MaskStack.cpp:31`) walks the points in order, wraps the last segment to the first, and
honours `smooth` per point exactly as a tone curve does — a polygon drawn with plain clicks stays a
polygon. It is the **one** flattener the render and the editor's drawing both use, for the same
reason `curve::sample` is shared.

Coverage is a **plane, not a per-pixel function** (`buildMaskCoverage`, `MaskStack.cpp:129`):
scanline-fill the outline (gather each row's edge crossings, sort, fill alternate spans — O(rows ×
edges) against the O(pixels × edges) a per-pixel test would cost), then feather by blurring the
filled shape with `spatial::gaussianBlurPlane` at `feather × 0.08 × min(w,h)` pixels — a fraction of
the short edge, so the softness does not change with the preview resolution. `feather = 0` leaves
the fill hard, which is a legitimate request. `applyMaskStack` builds a plane only for `Path`; the
closed-form types still evaluate per pixel and allocate nothing. Inside/outside is **even-odd**, so
overlapping loops cut holes. `maskCoverage` still answers for a single point, hard-edged, which is
what a hit test or an overlay wants.

Serialization is a **fourth, optional group** in the mask blob (`EditParamsIO.cpp:65,92,131`),
written by the same control-point codec as the curves and omitted entirely when a mask has no path.
So a project written here loads in a build that predates path masks (the old parser stops after the
third group) and a project written there loads here (a missing group leaves the path empty). The
codec itself is now exported as `formatCurvePoints`/`parseCurvePoints` (`EditParamsIO.h`), because
`mask set path=` needs it and a second parser in the service is exactly what R-SVC-5 forbids. Path
points join the non-finite walk: a NaN x poisons the crossing test that decides a whole row.

Reachable as `mask set <i> path=x,y[,ix,iy,ox,oy];…` (`CosmoService.cpp:969`), which also sets the
type once there are three points — drawing a shape and leaving the type on Radial would render
nothing and read as a bug in the mask rather than in the caller. Like `dabs` it cannot be reached by
any per-scalar field, because its length is variable, and `set mask=` cannot stand in because it
appends rather than addresses.

Covered by `MaskPath_covers_the_drawn_shape` (inside/outside/inverted, order preserved, a smooth
point bowing the outline where it differs from the chord), `MaskPath_feather_softens_the_edge`
(partial values near the boundary, ~0.5 on it), `MaskPath_roundtrips_through_the_project_format`
(handles, the old three-group blob, and the NaN guard) and
`a_path_mask_is_drawn_by_command_and_renders` in `cosmo_core_tests`.

### DR-MASK-6 (design) Drawing the outline on the photo (R-MASK-6, R-G-1)
The Mask panel's fourth chip is **Draw** (`MaskPanel`, `addChipRect(3)`), and it creates a mask with
no points: the photo is where a shape is drawn, so the panel's job ends at "which kind". The
ComboBox label carries the point count (`Draw 1 (2 pts)`), because three points is the threshold
where a path starts to render and a panel that stayed silent about that would leave the user
wondering why nothing happened.

`MaskOverlay` gains a fourth branch. Its geometry is the only one that is a variable-length list, so
`mDrag` carries three families of ids — `kDragPoint + i`, `kDragIn + i`, `kDragOut + i` — as
arithmetic on the one field, so the Down/Drag/Up flow and `applyDrag`'s signature are unchanged for
all four mask types.

- **A press on empty canvas places a point**, and `pickPathHandle` hands back that new point's own
  drag id, so the press that creates a point goes straight on to positioning it. Placing and
  adjusting are one gesture rather than a click followed by a hunt for what you just made.
- **Alt at the press pulls the point's tangent handles** instead of moving it — the same gesture,
  and the same read-the-modifier-once-at-the-press rule, as the tone curve (D-50). The handles are
  **mirrored**, because a point whose two sides bend independently is a corner with extra steps and
  leaving `smooth` false is already how you ask for a corner.
- **Double-click on a point removes it**; on empty canvas it removes nothing.
- **The drawn outline comes from `arstro::maskPathPolygon`** — the engine's own flattener, which is
  `inline` in `MaskStack.h` exactly so a widget can call it without linking the engine's processors
  and thread pool. What is on screen is therefore what renders, segment count included. Two points
  draw a single dim line: half an outline renders nothing, and saying so is better than drawing a
  confident shape with no effect. Tangent handles are drawn only for smooth points.

The write path is unchanged: the overlay hands the whole mask to `RightColumn::writeSelectedMask`,
which sends `mask set <i>` with `editcmd::maskFields`, now including `path` — a variable-length list
no per-scalar field can carry, exactly like `dabs`, with an empty value as the erase. `pointsStr`
there is now a one-line delegate to the engine's `formatCurvePoints`: it *was* a second copy of the
control-point format, which is what R-SVC-5 forbids and what would have had to be found and changed
the first time a point grew a field. The service applies its type inference only when the command
carries no explicit `type`, so the overlay re-sending a whole mask every frame cannot silently
convert one somebody switched back to Radial.

R-G-1 is untouched: a control point is *data*, not a visible property that eases — the same rule
R-MASK-4 already states for the other handle types.

Covered by `aPathMaskIsDrawnByClickingThePhoto` and `altDraggingAPathPointPullsItsHandles`
(`cosmo_widget_tests`, which assert the shared polygon rather than engine coverage, since that suite
deliberately links no engine), `drawingAMaskOnThePhotoReachesTheModel` (`cosmo_ui_tests` — the whole
route: Mask tab, Draw chip, three clicks, the points in the MODEL, and the engine covering the
inside) and the `editor-mask-draw-placing` / `editor-mask-draw` shots.

### DR-MIXER-5..9 The mixer's selection is spread over a neighbourhood (R-MIXER-5, R-MIXER-6, R-MIXER-7, R-MIXER-8, R-MIXER-9)
R-MIXER-1 stopped the speckle by refusing the noise pixel, which is only half an answer. The grain
inside a red flower **is** red grain — it just does not read as red — so the flower moved and the
grain did not, and the flower ended up peppered. The same hole swallows **bokeh**: a defocused green
is a smeared green, its chroma sits below `kChromaFloor`, and a per-pixel gate leaves the whole
out-of-focus background behind while the in-focus subject moves.

Both are one fact: whether a pixel belongs to a colour is a question about its **neighbourhood**.

`ColorMixer` is therefore no longer a `PointProcessor` — it derives from `ImageProcessor` and owns
its own loop (`core/ImageProcessing/src/color/ColorMixer.h:50`,
[ColorMixer.cpp](../../../core/ImageProcessing/src/color/ColorMixer.cpp)). The old per-pixel kernel
is split in two so the spread can substitute for half of it: `weightedAdjust` computes
`w · y(hue)` for each channel (the chroma weight of R-MIXER-1/2, unchanged), and `applyAdjust` takes
three already-decided adjustments and does the HSL round trip. With `spread == 0` the two run back
to back on one pixel and the stage is **exactly** what it was before, allocating nothing — which is
also the path a very small preview level takes, since 0.4% of 200 px is not yet half a pixel.

Above that, `process` builds one plane per **non-flat** channel (`mFlat[3]`, recorded by
`refreshIdentity` alongside the whole-stage identity flag — the reported case bends Lum alone and
should not pay for two blurs of zero), softens each with `spatial::fastBlurPlane`, and then takes,
per pixel and per channel, **whichever of its own and the softened value is larger in magnitude**.

Larger-wins, not the softened value outright, is R-MIXER-6 and it is the load-bearing decision: a
plain blur would *dilute* the effect at the edge of any colour region smaller than the radius, so a
small red flower would move **less** than it does today — a regression for every project that
already exists. As written the spread is a floor on how much a pixel moves and never a ceiling, so
the change is one-directional, which is what makes a non-zero default defensible at all.

**Sigma is a fraction of the image**, `mixerSpread/100 × ColorMixer::kSpreadFraction (0.004) ×
min(w,h)`, not a pixel count: cosmo renders the same edit at 200/400/800/1600 and full resolution
(R-PREVIEW), and a radius in pixels would make the preview stop predicting the export at exactly the
moment the photographer is judging colour.

That makes the radius grow with the render, so the blur may not be O(pixels × sigma).
`spatial::fastBlurPlane` ([Spatial.cpp](../../../core/ImageProcessing/src/base/Spatial.cpp)) is
three running-sum box passes per axis at Kovesi's widths — two adds per pixel per pass regardless of
radius — **delegating to the exact kernel below sigma 4**, because the two methods are strong in
opposite regimes: three integer box widths reach only coarse variances (sigma 1 comes out at 0.82),
and a small sigma is precisely where the exact kernel is cheap. So the accurate method is used
wherever it is also the cheap one, and the cost stops growing where it would otherwise hurt.

`EditParams::mixerSpread` defaults to **25**, and that changes what existing projects render —
stated rather than hidden, exactly as R-MIXER-3 was. The reported symptom is the tool's default
behaviour, so the fix has to be the default too. It composes by **maximum**
(`EditParamsCompose.cpp`), not by addition: adding would make a photo at the default inside a group
at the default spread by 50, so the default itself would compound with the depth of the tree. A
project written before this key existed simply has no `mixerSpread=` line and lands on the default,
which is the intended migration — by R-MIXER-6 it can only get *more* of the adjustment it already
asked for. `set mixerSpread=0` is how a photographer opts out.

Reachable as **`set mixerSpread=<0..100>`** with no command code at all, because `EditParamsIO`
names it (`EditParamsIO.cpp:158,217`) and `set` feeds the same `deserializeParams` the project and
preset formats use. The same one line gives it a place in `.cmp`/`.cosmoproj`, in `.apf` presets
(the `mixer` category, so an undo step is labelled **Mixer** with no special case), in the
`formatModel` params dump, and in the non-finite walk — `guardedParamScalarCount()` is now 59.

The GPU story is unchanged: the compute backends still **decline** any non-identity mixer
(R-MIXER-4), so there is one implementation and it cannot diverge.

Covered by `ColorMixer_spread_treats_noise_and_bokeh_as_part_of_their_colour` (`image_tests`), which
measures the same image at `spread == 0` and `spread == 1` — so it fails without the fix by
construction rather than by assertion. On a 512 px frame: a grey noise pixel inside a red field
lifts **+0.000 → +0.485**; a bokeh fringe whose chroma sits below the floor lifts **+0.000 →
+0.105**; a 4×4 red square smaller than the radius lifts **+0.638 → +0.638**, unchanged, which is
R-MIXER-6; and the flat noisy grey of R-MIXER-1 still comes out unsaturated.
`Spatial_fastBlurPlane_approximates_the_gaussian_at_constant_cost` holds the blur to the radius
asked for (within 7%, measured as the second moment of a blurred impulse), conserves the plane's
weight, and keeps a step edge monotone. `EditParams_mixerSpread_persists_and_composes_by_maximum`
(`image_tests`) covers the default, the round trip, the preset, and the max rule.
`mixer_spread_is_reachable_and_persists` (`cosmo_core_tests`) drives the real service: `set`, the
`Mixer` history label, undo, the model dump, a project save, the **migration** (the key stripped
from a saved project comes back at 25, not 0), and the NaN refusal.

### DR-MIXER-10..14 The Lum curve is a gain (R-MIXER-10 … R-MIXER-14)

**2026-09-03.** Reported: *"fix the lum curve, it is not natural, how lightroom achieve this,
apply that."*

**What it was doing, measured** — a blue sky at sRGB(0.30, 0.52, 0.85), hue 216°, a flat Lum curve
and nothing else:

| Lum | old result | |
|---|---|---|
| −100 | 0.000 0.000 0.000 | **pure black** |
| −50 | 0.173 0.315 0.527 | plausible |
| +25 | 0.365 0.597 0.957 | HSL saturation 0.505 → **0.874** |
| +100 | 0.900 0.925 0.990 | hue 216° → 223.8°, and the colour is gone |

and at −50 over a five-step gradient of one hue, **four of the five steps came out pure black.**

**Why**, and it is three faults in the one line `l += adj[Lum] * 0.5`:

1. **Additive.** Every pixel of a hue moved by the same absolute amount, so the tonal
   relationships *inside* that hue collapsed. That is what flattens a sky and it is what "not
   natural" names.
2. **On LINEAR light.** `ColorMixer` never encodes — nothing in the pipeline does until
   `encodeInPlace` at the very end (R-ENGINE) — so `rgbToHsl` was reading linear values, where
   mid-grey is 0.214. `l -= 0.5` is therefore *below zero*, clamped to black. That is −100, and
   it is why −50 crushed most of a gradient.
3. **Through HSL.** HSL's `l` and `s` are coupled — the real chroma is `s·(1 − |2l − 1|)` — so
   moving `l` with `s` held changes the saturation on the way past. That is the 0.505 → 0.874
   jump, and no amount of care avoids it in that space.

**What replaces it (`ColorMixer::applyAdjust`, `ColorMixer::lumAdjust`).** Hue and Sat still
travel through HSL, unchanged and skipped entirely when both are flat. Lum becomes a **gain**:
`gain = 2^(y · kLumStops)`, `kLumStops = 1.5`, so ±100 is ±1.5 stops (×2.83 … ×0.354).

That is Adobe's model and not a coincidence. The DNG spec's `ProfileHueSatMapData` and
`ProfileLookTableData` — the tables Lightroom and Camera Raw apply — store a **hue shift**, a
**saturation scaling factor** and a **value scaling factor** per grid point, applied in HSV. The
last two are scales, not offsets. And there is an identity that makes the implementation trivial:
**scaling V in HSV is exactly scaling the linear RGB triple by a constant** — `V = max(r,g,b)`,
and hue and HSV saturation are both ratios of the channels, so a uniform scale moves V and leaves
the other two alone. The right implementation of "Adobe's value scale" is a multiply.

`lumAdjust(v, gain, &scale, &toNeutral)` resolves a requested gain into the two things that
happen, for a pixel whose brightest linear channel is `v`:

- **`scale`** — `shoulder(v·g) / shoulder(v)`, capped so the max channel lands no higher than
  `max(1, v)`. `shoulder` is identity below `kShoulderKnee = 0.75` linear (≈ 0.89 sRGB) and
  exponentially asymptotic to 1 above it, so it is C1 at the knee, can never reach 1, and has no
  second corner. **`shoulder(v)` in the denominator, not `v`**, is what makes `gain == 1` exactly
  identity — dividing by `v` would compress every highlight the moment the curve left zero by any
  amount, a discontinuity at the setting a photographer passes through most often. The cap's
  `max(1, v)` rather than `1` is what stops the mixer *darkening* a highlight that arrived
  over-range from an earlier stage.
- **`toNeutral`** — `1 − 1/residual` where `residual = (v·g)/landed`, non-zero only when the scale
  alone could not deliver the gain. Applied as `c/v → (c/v)(1−d) + d`: one affine map on all three
  ratios, so the ratios of the *differences* that define hue are unchanged and only the saturation
  moves.

**The pull is not decoration — without it the + side does not work.** A uniform scale cannot
brighten a colour whose max channel is already at 1; it pins and stalls, and the first cut of this
fix returned the same saturated blue for +25 through +100. In a bounded display space you cannot
make a saturated colour brighter without making it paler, and adding light to a real colour does
exactly that.

**What it does now, same pixel:**

| Lum | new result | hue | HSV sat |
|---|---|---|---|
| −100 | 0.175 0.318 0.532 | 216.0° | 0.671 |
| −50 | 0.231 0.408 0.674 | 216.0° | 0.657 |
| +25 | 0.384 0.595 0.936 | 217.1° | 0.590 |
| +50 | 0.543 0.691 0.979 | 219.6° | 0.446 |
| +100 | 0.763 0.833 0.999 | 222.3° | 0.236 |

and the five-step gradient comes out as five distinct steps, all at 216.0°.

**Two things stated rather than claimed away.**

- **HSV saturation, not HSL.** HSL normalises by the lightness envelope, so its `s` moves under a
  uniform scale even though the colour did not (0.647 → 0.490 on the darkening range). Quoting it
  would look like a defect and be an artefact of the ruler. HSV's does not move: 0.647 → 0.657.
  The residual 0.024 at −100 is the sRGB **toe**, the linear segment below 0.0031 where the
  transfer function stops being a power law and which a deep darkening pushes the dimmest channel
  into. In linear light the saturation is exact.
- **The hue drift on the + side is the price of a physical roll-off.** The pull to neutral is a
  linear-light blend — which is what adding light is, and what film and sensors do to a highlight
  — and a per-channel transfer curve does not commute with a linear blend, so the hue *as read in
  encoded sRGB* drifts: 217.1° at +25, 222.3° at +100. Doing the pull in encoded space instead
  would pin the reading at 216° and desaturate unphysically. For scale: the old code drifted to
  223.8° at +100 and arrived at white.

**Reachable with no GUI**, and it needed no new code to be: `set mixer2=0,0.5;180,0.5;359,0.5`
already worked, because `EditParamsIO` names the channel (R-MIXER-9, R-SVC-5). The panel needed no
change either — the Lum tab is a plain curve editor over hue with no copy that states units or a
model, so there was nothing there to correct.

**`ColorMixer_lum_is_a_gain_that_keeps_the_colour`** (`image_tests`) covers six claims and every
one of them fails on the old code: darkening keeps the hue and the HSV saturation and never
reaches black; brightening is strictly monotone (the stall test), never leaves a channel over 1,
and ends pale rather than white; a gradient survives; a flat curve is **bit-identical**;
`gain == 1` is identity above the knee and for an over-range pixel; and the ±1 endpoints are
exactly ±`kLumStops` stops. `ColorMixer_lum_curve_does_not_amplify_noise_in_a_grey` keeps the
R-MIXER-1/2 contract and now asserts the lift against `lumAdjust` itself rather than a threshold
tuned to it.

**R-MIXER-4 is unaffected**: `GlComputeShared.h` accepts a job only when the mixer is identity, so
no GPU path implements this stage and there is no CPU/GPU conformance question to answer.

**And it is slightly cheaper**, which was not the goal but is worth recording so nobody
re-litigates the `exp2`: measured on a 1600x1066 frame with a Lum-only curve, **11.25 ms -> 10.35
ms**. The per-pixel `exp2` and the shoulder's `exp` cost less than the `hslToRgb` they replaced,
because a Lum-only edit now skips the round trip entirely — `applyAdjust` only enters HSL when Hue
or Sat is non-flat.

### DR-AISEG (removed) The Detect mask, and what is left of it (R-AISEG WITHDRAWN)

**2026-09-03.** The whole feature is out of the tree: `analysis/{Segmenter,Detection,Contour}`,
`apps/cosmo/segment/OnnxSegmenter`, the vendored ONNX Runtime C header, the model-fetch script and
the model survey, `MaskParams::Semantic` with its `subject`/`sensitivity`/`regions`, the
`mask detect` command, the three `detect.*` events, `AppModel::detect`, `AppModel::segmenter`,
`RenderService`'s detect surface and segmenter seam, `EditEngine::detectSubject`, the Detect chip
and its panel block, and the on-photo boundary the overlay drew for it. See R-AISEG in
`REQUIREMENTS.md` for why, and `git log --grep AISEG` for the three attempts.

**What survives, and it is the only part that matters now.** `MaskParams::Type` value **4 is not
reused**, and the mask blob parser stays tolerant of what a project written while the feature
existed contains: thirteen numbers in the first group instead of eleven, and one trailing group
per found region. Both are skipped rather than rejected — the first group has always been read by
index and stopped at eleven, and any group after the path has always been ignored — so such a
project loads and its Detect mask renders as no coverage, which is what this format has always
done with a mask type it does not know. Re-pointing 4 at a live type would turn a mask that does
nothing into a mask that does something wrong.

`Mask_roundtrips_through_the_project_and_the_preset` (`image_tests`) asserts exactly that: a blob
carrying `type=4`, the two extra numbers and a region group loads, keeps its type, keeps its local
adjustment, changes not one pixel through `applyMaskStack`, and reports zero coverage.

### DR-G-5 The accent is one runtime slot (R-G-5)
`palette::accentSlot()` (`Theme.h`) is a function-local static inside an `inline` function — one
object program-wide by the ODR — defaulting to `0x4F7EF7`. `primary()`, `ring()` (alpha 0.5) and
`primaryAlpha(a)` all read it; `setAccent(c)` writes it. `sharedTheme()` (`Theme.cpp`) records the
accent it was built with and rebuilds in place when `primary()` no longer matches, so a sibling app's
setter takes effect whichever is called first. Guarded by `test_accent_is_a_runtime_token` in
`cosmo_widget_tests` (7 checks), checked to FAIL on the old `static const` theme at exactly the
cached-theme assertion. Cosmo's own pixels: all 41 `cosmo_shots` states byte-identical before and
after the change.
The CONTRAST slot (Solaris R-ACCESS-1, 2026-10-17): `palette::contrastSlot()` (`Theme.h`), the same function-local
static, 0 by default; `setContrast(k)` clamps to 0 … 1; `neutral(normal, high[, alpha, highAlpha])` returns `normal`
moved toward `high` by it — every neutral token reads through it (background → black, foreground → white, mutedForeground
`0x636363` → `0xC0C0C0`, border's alpha 0.072 → 0.45, the per-surface grounds → black …), the accent and the semantic
colours untouched. `sharedTheme()` rebuilds when the contrast it was built with has moved. Cosmo never sets it: all 41
`cosmo_shots` states byte-identical before and after (compared).

### DR-G-4 A section header is a row, and the rule is its flexible member (R-G-4)
Reported: *"there is a separate line at colour section that overlap the color picker icon, make it
a row with fixed width text and icon but the line between is dynamic."*

`drawSectionHeader` ([widgets/SectionHeader.h](../widgets/SectionHeader.h)) drew the label and then
a hairline from the end of the label to **`x + w`** — the full width of the panel — while
`ParamPanel::layout` right-aligned the section's tool button inside that *same* span
(`btn->x = w - kPadX - bs`). So the rule crossed the eyedropper's glyph and its hover box. **D-58.**

It is now the row it looks like: **fixed-width label · flexible rule · fixed-width trailing
control.** The function takes a `trailingW` (default 0) for the width the caller has already
reserved at the right end, and the rule runs from `x + labelW + kGap` to
`x + w − (trailingW + kGap)`. The label is as wide as its text and the trailing control is as wide
as its box, so the rule is the only member that changes when the panel resizes — it never has to be
told a number.

Three details that are decisions rather than arithmetic:

- **The reserved width is the button's BOX, not its glyph.** `IconButton` paints its hover wash
  across the whole box, so a hairline stopping at the glyph would still cross the wash — the same
  visual bug one pixel further out.
- **One code path, not two.** A header with no trailing control passes 0 and is the same row with a
  zero-width third member, which is every other header in the app and is why nothing else had to
  change.
- **A row too narrow for both fixed members draws no rule at all**, rather than one running
  backwards. The label is what has to survive; the decoration is not (R5).
- `kSectionActionSize` (`SectionHeader.h`) is now the single source of that width, read by the
  layout that *places* the button and by the paint that *stops short of* it. Two numbers there would
  drift, and the symptom of the drift would be a hairline one pixel inside a hover box.

Covered by `sectionHeaderRuleStopsBeforeItsTrailingControl` (`cosmo_widget_tests`), which drives
the function into a `RecordingTarget` and reads the `LineTo` back: the rule ends before the box,
only just before it, absorbs the whole of a width change while the fixed members stay put, and
disappears entirely when there is no room. Visible in `cosmo-editor-empty-1600x1000.png`, where the
COLOUR rule now stops a gap short of the eyedropper.

### DR-ICON-1..4 The colour-picker and delete glyphs are the supplied artwork (R-ICON-1 … R-ICON-4)
Both are transcribed into `widgets/Icons.cpp`'s normalised 0..1 box (`Frac`) by dividing each source
coordinate by its viewBox — written as the division rather than as the result, so any number can be
checked against the file it came from.

**`deleteBin`** (was `trash2`), from `delete-2`, viewBox 24, stroke 2 (= 0.083 of the box, which is
1.1 px at the 13 px it renders at — the same default weight it replaces). Four subpaths, carried
across as they are: the lid `M4 7 H20`; the rounded handle `M9 5 C9 3.895 9.895 3 11 3 H13 C14.105 3
15 3.895 15 5 V7`; the can `M6 10 V18 C6 19.657 7.343 21 9 21 H15 C16.657 21 18 19.657 18 18 V10` —
straight sides with rounded bottom corners, which is what distinguishes it from the tapered lucide
bin; and two **parallel** ridges where the old glyph splayed them. Renamed because the silhouette is
no longer lucide's `Trash2` and a name that says otherwise is only ever found by the next person
redrawing it. One call site (`MaskPanel`'s delete-mask button).

**`pipette`**, from `color-picker-dropper-colour`, viewBox 32. The source is one **filled** path with
a second subpath hollowing the barrel out, and two places where fidelity had to yield to legibility —
both stated in the code (R-ICON-4):

- **The hollow barrel is 1.98 source units across, which is 0.8 px at 13 px.** Reproducing it as a
  fill asks the rasteriser to resolve a sub-pixel hole and produces a grey smear, so the barrel is
  drawn as the stroke it visually is. Only the **head** is filled, where the artwork is genuinely
  solid at 7.6 units across — corners `(17,8.6) (22.3,3.3) (27.7,8.7) (22.4,14)` with the source's
  rounded cap as one cubic. That split is what keeps the glyph reading as an eyedropper rather than
  as a pen.
- **The two collar stubs** — `(14.3,7.3)..(14.3,8.7)` on the barrel's upper edge and
  `(23.7,15.3)..(23.7,16.7)` on its lower one, at different points along it — render literally as
  one visible tab and one detached 2 px speck, because the head is drawn over everything between
  them. They are drawn as the one collar they read as: perpendicular to the barrel, just below the
  head, equal on both sides. The barrel's direction is `(-11, 11.6)`, so the perpendicular is
  `(0.686, 0.650)` and ±4.5 units puts the upper end at `(14.5, 7.7)` — the source's own stub, so
  this is the artwork's geometry rather than a substitute for it.
- **The tip** stops where the source's rounded foot begins. Tracing that foot's cubics as a stroke
  curls the end back on itself and the glyph reads as a walking stick — which is what the first
  attempt rendered as, and the reason this sentence is here.

Verified by looking, not by reading: `cosmo-editor-empty-1600x1000.png` cropped and scaled 12× at the
COLOUR header for the dropper, and `cosmo-editor-mask-draw-1600x1000.png` scaled 14× at the mask row
for the bin.


## 21. Cosmo over NTWB (R-NTWB)

### DR-NTWB-1 `cosmo-cc ntwb serve` — the service on the bridge (R-NTWB-1)
`cmdNtwbServe` (`cli/main.cpp`) builds the usual Host (decoder factory, OpenMP pin, pixel caps,
startup settings), connects `ntwb::Client` (`core/Ntwb`) to `$NTWB_SOCKET` with `$NTWB_TOKEN`, and
loops `client.poll(8)` → `pumpOnce` → `adapter.tick(wallMs())` until the host says `bye` or the
socket closes. `NtwbAdapter` (`cli/NtwbAdapter.{h,cpp}`) maps: call `command {line}` →
`parseCommand` → `dispatch` (a rejection fails the call with `lastError`; `state print` returns the
model; `wait`/`ui dump`/`quit` are refused with a reason); every `Event` → NTWB event
`eventName(kind)` with `{line, text, a, b, c, ms}`; `AppModel` → state `model` (formatModel JSON
with params) whenever `revision` changed, at most every 40 ms. Other methods: `model`, `controls`,
`commands`, `thumbs`, `frame`, `browse` (a folder of the board: dirs, `.cmp` projects, images),
and - per client, the blob addressed to the caller only (R-NTWB-2) - `before`, `uncropped`, `cover`
(`cli/NtwbAdapter.cpp:207-285`). The host hooks two things in (`cli/main.cpp:1688-1735`): a
`PreDispatch` that puts an `export`'s `--format/--quality/--long-edge` into the host's writer
(`applyExportOptions`, as `run` does; it used to be skipped, so browser exports were full-size PNG),
and an event subscriber that saves the settings on `settings.changed` and stamps the project in the
recents with the time on `project.opened` / `project.saved` - an interactive front end keeps what
the window keeps, unlike `run`, which never writes the user's files.
Worked example (via Arstro Remote):
```
arstro-remote apps call cosmo command '{"line": "project new /tmp/t.cmp"}'
arstro-remote apps call cosmo command '{"line": "import /photos/a.jpg /photos/b.jpg"}'
arstro-remote apps state cosmo model
```

### DR-NTWB-2 Frames (R-NTWB-2)
`NtwbAdapter::tick` takes the newest `RenderService::Frame` via `CosmoService::takeFrame`, encodes
it with the injected `JpegEncoder` (`encodeJpeg` in `cli/main.cpp`: RGBA→RGB, GdkPixbuf, q 85) and
sends blob `preview` with meta `{seq, slot, w, h, level, levelEdge, ms, hist}` (`hist`: r/g/b/lum,
all 256 bins each plus `max` = the frame's `maxCount`, `cli/NtwbAdapter.cpp:41` - what
HistogramWidget plots; it was 64 summed bins until the MVVM web view) and `coalesce: true`; the newest preview is re-sent to a client on
`client.open` and on `frame`. `thumbs` reads `session().thumbForSlot` (a marked reach past the
service - thumbnails are pixels and have no service accessor yet) and sends one JPEG per decoded
image to the caller, not coalesced.
**One view's pixels** (`before` / `uncropped` / `cover`, R-NTWB-2): `CosmoService::renderBefore`
wraps `EditSession::renderBefore` (the geometry-only render, cached per slot + geometry by the session;
the adapter also caches its JPEG on the same key) and `CosmoService::renderUncropped` renders
`effectiveParams(currentSlot)` with the crop set to `0,0,1,1` through `RenderService::renderPreviewSync`
(`core/service/CosmoService.cpp:277-294`) - queries, no state change, no event, verified by
`render_queries_for_one_view` (revision and params unchanged). The blobs go to `call.client` only,
meta `{slot, w, h[, ms]}`. `cover {path, edge = 480}`: the host's `PinnedDecoder::decodeThumb` (the
fast RAW preview path), `downscaleCover` (`CoverScale.h`, now shared with the GTK host's home cards)
and JPEG q 82; 48 covers are kept encoded.

### DR-NTWB-3 Model additions (R-NTWB-3)
`formatModel` (`core/service/AppModelCodec.cpp`) now also prints `loadStarted`, `loadStatus`,
`loadStage`, `loadPermille`, `historyLabel`, `exportName`, `exportOutDir`, and - outside a stable
dump - `recents` (`name, path, firstImagePath, photoCount, sizeBytes, lastOpened`). New keys only;
no existing key moved or changed. **Then** (the MVVM web view): `hasEditTarget`, `loadEntryStage`
(outside a stable dump - it depends on timing), `history: [{parent, label}]` (the edit target's DAG,
index = step; `refreshModel` copies `currentHistory()->nodes`) and `presets: [{path, name, folder}]`
(`refreshPresets`, `CosmoService.cpp:258`: a depth-first walk of `PresetLibrary::scan(presetDir)`,
redone only when the folder changed or after `preset save`), and `dirty` is the session's own
`isDirty()` (`CosmoService.cpp:147`; it was never set). Commands `history jump <step>`
(`CosmoService.cpp:1083`: bounds-checked, then `jumpToHistory`, `history.changed`) and `add <img>...`
(`startAppendLoad`, `CosmoService.cpp:296`: no reset, no screen change, no `project.opening`; pending
nodes at the top level, the same loader, `mAppending` makes the finish save the project and emit
`info add.finished` instead of `project.opened`). Guards: `the_model_carries_what_a_second_view_draws`,
`add_appends_to_the_open_project`, and the grammar tests (32 kinds).

### DR-NTWB-4 The catalogue (R-NTWB-4)
`EditControls.h`: 7 sections, 23 controls, matching `RightColumn.cpp`; `NtwbAdapter::controlsJson`
samples each control's `toEngine` at 41 evenly spaced track positions (`stops: [[track, engine]]`).

### DR-NTWB-5 The web UI: the App's shell and PhoneApp's, widget by widget (R-NTWB-5, R-NTWB-7)
`web/` (plain ES modules + CSS, no build step; `index.html` loads `/ntwb/ntwb.js` and `js/main.js`).
`js/main.js` connects, builds `CosmoSession` (the model's proxy) and the page's view-model, and
mounts `js/desktop/shell.js` when `(min-width: 584px) and (min-height: 466px) and ((pointer: fine)
or (min-width: 1024px))` matches - the desktop minimum is App's (584 x 466, `App.cpp:744-759`) - else
`js/touch/shell.js`; a change of that answer cross-fades the two shells over 260 ms. Shells load as
modules and a failing one is reported, not fatal.
- **Desktop** (`js/desktop/*`, ported from the widgets' constants per the porting specs):
  `shell.js` (the per-page UI-scale root, logical size `max(584, W/s) x max(466, H/s)`, eased; keys;
  `gesture on/off` on every editor press), `screens.js` + `home.js` + `loading.js` (Home with the
  recents grid, search and covers from `cover`; the splash; the open transition - intro 460 ms,
  loading, reveal 520 ms, starfield, the flying wordmark and the card that grows from the clicked
  recent - and the return), `editor.js` (TopBar 29.25 / LeftRail 196 eased, folding below 780 /
  CenterStage / RightColumn 324), `topbar.js` (MenuStrip, every menu and item), `leftrail.js`
  (PresetTree from `presets`), `stage.js` (fit, the 160 ms linear dissolve, Before / Split / After
  from the per-client `before` blob with the split seam, zoom and pan, the WB pick, the overlay
  seam), `breadcrumb.js`, `filmstrip.js` (the group's cells, sliding ring, multi-select, pending and
  failed plates, eased scroll one cell per notch), `contextmenu.js`, `history.js` (HistoryView from
  `history`, `history jump`), `rightcol.js` (HistogramWidget from the 256-bin meta, EditStackTabs,
  the pinned ActionBar) and `overlays.js` (MaskOverlay and CropOverlay on the photo, the crop from the
  per-client `uncropped` blob).
- **Pages** (`js/panels/*`): Basic/Detail (SliderRow from `controls`, readouts in track units,
  double-click reset to track 0, the green stacked reach from `ownParams`, the pipette), Mask,
  Mixer/Curve, Grade, Xform; `geometry.js` ports CropGeometry, the curve sampler, the path flattener
  and UnitConversions.
- **Dialogs** (`js/dialogs/*`, `js/ui/modal.js`): Export, Settings (UI scale is the page's own; the
  rest `settings set`), Confirm, Info (`metadata`), Preset, and `picker.js` - the board's file browser
  over `browse` for open / save / import / export folder.
- **Touch** (`js/touch/*`): PhoneApp's shell - home and loading, the top bar, the photo box that
  shrinks as the tray rises (R-TOUCH-2), Before / Split / After, filmstrip, the tool bar, the tray
  with its detents and section chips, the drawer, the more menu, landscape two-pane (R-TOUCH-3), the
  fullscreen curve editor with a loupe (R-TOUCH-4), pinch / double-tap zoom; the thirteen native touch
  defects the port found are fixed rather than copied.
Every change leaves as one command line (`vm.setFields` -> `set`, drags as notifies between
`gesture on|off`); every value arriving from the model eases (CSS transitions on `--t-*` / `--ease-*`,
or `Tween` for drawn values); `prefers-reduced-motion` zeroes them.
- **Borrowed by other apps** (added 2026-10-27): `js/core/*` and `js/ui/*` import nothing of Cosmo's
  editor, so Interstellar's and Solaris's web faces copy them in at `ntwb install` (each app's
  `web/BORROW`) instead of forking them. For them, three cosmo_v2 widgets they compile in natively
  gained generic ports here: `ui/menu.js` (ContextMenu: `openMenu`, `openRename` with the rename
  morph, `relabel`), `ui/menustrip.js` (MenuStrip: titles, dropdowns, the highlight slide, click to
  switch as the native does) and `ui/confirm.js` (ConfirmDialog: Esc = the cancel button, Enter = the
  primary), with `css/ui-kit.css`. They draw labels as SVG text and bodies as SVG rects (Chrome snaps
  an HTML box to whole pixels; SVG rounds like Cairo) and measure within rasterizer noise of the
  native PNGs (mean |d| 1.3–2.9 per channel, text centroids within 0.1 px). Cosmo's own
  `desktop/contextmenu.js`, `desktop/topbar.js` and `dialogs/confirm.js` are unchanged (D-67).

### DR-NTWB-6 Install and the API description (R-NTWB-6)
`cmdNtwbFiles` (`cli/main.cpp`): `ntwb api` prints `NtwbAdapter::apiDescription()` (methods with
params, the 22 event names, state `model`, streams `preview`/`thumb`); `ntwb install` copies the web
UI and the fonts from `COSMO_SOURCE_DIR` and writes `ntwb.json` (exec = this binary + `ntwb serve`)
and `api.json`; `ntwb uninstall` removes the directory. The manifest says `"single": false`
(`cli/main.cpp:1666`): each Arstro Remote session is its own `ntwb serve` (NTWB 1.1). ctest `cosmo_ntwb_api_current` diffs
`cosmo-cc ntwb api` against `docs/ntwb-api.json`.

### DR-NTWB-7 The view-model: shared vs each page's own (R-NTWB-7)
`js/model/session.js` (`CosmoSession`): signals for state `model` (with params parsed by
`js/model/params.js` - the EditParamsIO codec, precision-7 numbers - and re-parsed only when their
text changed), `controls`, the newest `preview` frame, thumbnails by node (asked once per decoded
slot, dropped on `project.opening`), status and presence; `command` / `notify` / `call` / `on`.
`js/vm/editor.js` (`createViewModel`): the shared, derived signals (`nodes`, `params`, `ownParams`,
`history`, `load`, `settings`, `presets`, `metadata`, `hasEditTarget`, `source` ...), `view.*` - the
page's own state (`layout, group, tab, compare, seam, zoom, railWanted, wbArmed, menu, contextMenu,
dialog, maskIndex, uiScale`), drafts for a drag in flight, and the intents, each one command line.
The screen a page shows is the SESSION's (`AppModel::screen`): `goHome` sends `screen home` and
`backToEditor` `screen editor` (the project stays loaded, as in the window), so every page of the
session follows and a page opened later starts where the session is (D-65: it was a per-page flag,
and a page closed on Home reopened in the editor).
Group navigation is view state too (`view.group`, cells and breadcrumb derived from `nodes`' parent
ids), so two pages can browse two groups of one project. `js/core/signal.js`: a computed with
listeners recomputes when a dependency changes and notifies only if its value changed - without
that, one model push re-ran every effect of the page (it reset zooms and rebuilt controls mid-drag).
Proof: `tests/web/mvvm_test.mjs` (two pages of one session - desktop and phone shells, edits both
ways, view state per page, presence 2; going Home takes the session - a page opened after it starts
on Home - and back to the editor likewise; a page in another session isolated and uncounted).

### DR-NTWB-8 Sessions and presence (R-NTWB-8)
`NTWB.connect()` joins the session named by `?session=` (none = `main`); `vm.presence` = {session,
clients} follows `status.clients`. `cosmo-cc ntwb install` writes `"single": false`.

### DR-NTWB-9 Tokens from Theme.h (R-NTWB-9)
`cli/webTokens.cpp` -> target `cosmo_web_tokens` (links only `artboard_core`) prints every `palette::`,
`radius::`, `font::` and `metrics::` token of Theme.h as CSS custom properties, with `--*-rgb`
triples for the parametric ones (`whiteAlpha`, `primaryAlpha`, `successAlpha`); `web/css/tokens.css`
is its committed output and ctest `cosmo_web_tokens_current` diffs the two. `web/css/base.css`
registers the vendored faces under the C++'s family names ("Roboto Medium" is a family) and carries
the motion durations with the widget each comes from.

### DR-GRADE-1 `analyze`: a photo measured into the model (R-GRADE-1)

`analyze [<node>] [before]` parses at `core/service/Command.cpp:189` (`Command::Kind::Analyze`,
`index` = node, `flag` = before) and dispatches at `core/service/CosmoService.cpp:972` to
`CosmoService::analyze` (`CosmoService.cpp:645`). A named node other than the selection is SELECTED
first through the ordinary `select` path, because what is measured is a render of the current slot.
A group, or a photo with no resident pixels, fails with the reason (`analyze: a group has no pixels
of its own …`). **AMENDED (R-ASSIST-8):** the frame is queued with `RenderService::queryPreview` — as shot
(`EditSession::beforeParams`, geometry only) or with every edit — and rendered AND measured on the render
worker; `pumpQueries` publishes it (DR-ASSIST-8). Measured by `measureImage` (`core/ImageProcessing/src/analysis/ImageStats.cpp:58`) into
`AppModel::analysis` with `analysisNode` / `analysisName` / `analysisBefore`. It emits one line:

    [evt] info analyze DSCF5186.RAF before key=-5.89 p50=0.031 p99=0.973 warmth=-0.010 tint=0.150 sat=0.610

`formatModel` prints the answer once something was measured (`AppModelCodec.cpp:255`): text rows
`analysisNode=` … `  analysis zone midtones …`, JSON `"analysis": {"width", "keyEv", "rangeStops",
"lumMean", "lumStdDev", "lumPct"[7], "clipShadows", "clipHighlights", "meanSaturation",
"colourfulness", "castWarmth", "castTint", "castFromNeutrals", "neutralFraction", "zones":
{shadows|midtones|highlights: {fraction, warmth, tint, saturation}}, "hues"[12], "colouredFraction",
"skinFraction", "skyFraction", "foliageFraction", "neonFraction"}`. The cast is `warmth = log2(R/B)`,
`tint = log2(G/sqrt(RB))` in linear light, from the near-neutral pixels (HSV saturation < 0.25,
display L 0.1–0.95) when they are at least 2 % of the frame, else the grey-world mean of every
unclipped pixel below saturation 0.7. Guarded by `test_analyze_measures_the_photo_before_and_after_the_edit`
(`core/tests/sessionTests.cpp:1994`: a blue-cast grey measures cool as shot, warming it with `set temp=11000`
moves the measured cast toward amber, `before` is unchanged by the edit, a group is refused) and by
`ImageStats_measures_tone_cast_and_content_of_known_pictures` (`core/ImageProcessing/unittest/engineTests.cpp:2037`).

### DR-GRADE-2 `renderCurrent`: the edit, rendered now (R-GRADE-2)

`CosmoService::renderCurrent` (`core/service/CosmoService.cpp:286`) renders the current slot with
`effectiveParams` through `RenderService::renderPreviewSync` at the preview edge, and returns false
when no photo is current. It changes nothing and emits nothing — a query, beside `renderBefore` and
`renderUncropped`. `cosmo-cc mcp`'s `cosmo_preview` and `analyze` are its callers.

### DR-MCP-1 `cosmo-cc mcp` (R-MCP-1..4)

`cmdMcp` (`cli/main.cpp:1960`) gives the five tools (named, described and schema'd once, in `serveCosmoMcp`, `main.cpp:1854`) a backend over the ordinary `Host` and serves them with
`arstro::mcp::serveStdio` (`core/Mcp/src/Stdio.cpp:51`, which dups the real stdout for the protocol and
points descriptor 1 at stderr). `cosmo_run` runs each line through `runLine` — `cosmo-cc run`'s own —
with `std::cout`/`std::cerr` captured (`captured`, `main.cpp:1808`) and the events of the call
collected by a subscription; after a line that started a load it pumps until idle. `cosmo_api`'s
`params` come from `serializeParams(EditParams{})` annotated by `editControls()` (`paramCatalogue`,
`main.cpp:1822`): exposure −5..5 EV, contrast −100..100, temp 2000..19500 K … `cosmo_preview`
box-fits the frame to `edge` (default 1024; `CosmoService::fitFrame`, `CosmoService.cpp:684` — the one downscale `snapshot` uses too) and encodes JPEG with the host's
encoder. Argument checking is the library's (`Server::validate`, `core/Mcp/src/Server.cpp:87`):
`cosmo_run {"scrpt": …}` returns `cosmo_run: unknown argument: scrpt (accepted: script)`. Worked:

    printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}' \
                   '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"cosmo_run","arguments":{"script":"project open tokyo.cmp"}}}' \
      | build/apps/cosmo/cli/cosmo-cc mcp

Verified live on the 18-RAW Tokyo project: open in 4.5 s, `analyze` + `metadata` + a 900 px preview
per photo, and a whole grade driven through these tools (`.claude/skills/arstro.color.grading`).



### DR-ASSIST-1 The agent conversation in the service (R-ASSIST-1, -6)

`assist start` · `assist send <free text>` · `assist stop` (`Command.cpp:410`). `assist send` is read RAW
before the comment strip and the tokenizer (`Command.cpp:101`): a `#` is the user's, one pair of surrounding
quotes is dropped, and `\n` is a line break — the grammar's one escape, because a message may span lines
and a command may not; `formatCommand` writes it back the same way. `CosmoService::assistStart`
(`CosmoService.cpp:771`) builds an `AssistLaunch` from the settings (`agent`, `agentArgs`, `agentSkills`
split on `:`) and the open project, asks the injected `AssistantFactory` for an `IAssistant`
(`core/assist/Assistant.h`) and starts it: `starting`, or `failed` with the reason as an `error` message and
in `lastError`. No factory (`cosmo-cc run`) → `assist: this front end cannot run an agent - the window and
`cosmo-cc serve` can`; one already running → refused. `assistSend` (`:803`) starts one first if none runs,
appends the `user` message and goes `busy`. `pump` polls the assistant first thing (`:397`, never blocking,
R-SVC-6) and `pumpAssistant` (`:823`) maps what it said: `Ready` → `ready` (plus an `info` line naming the
agent), `Text` → `agent`, `Tool` → `tool`, `Done` → an `info` line ("done in 12 s - $0.040") and `ready`,
`Failed` → `error`, `Exited` → the assistant is dropped, `off` (asked to stop) or `failed` (with why).
`assistStop` (`:813`) stops it and says `stopped`. The model's `assist {state, agent, messages[{role,
text}]}` is in both dumps (`AppModelCodec.cpp:319`; text form `assistState=` / `assistAgent=` /
`assistMessages=` then `  assist <role>: <text>` with `\n`), stable; the events are
`[evt] assist.state ready agent=Claude Code` and `[evt] assist.message <role> <text>`, a line break printed
as `\n` (`Event.cpp:86`) so an event stays one line on every channel. The service owns the assistant
(`unique_ptr`), so destroying it stops the agent (R-ASSIST-6). Guard: `cosmo_core_tests`
`the_agent_conversation_is_application_state` (a fake `IAssistant`; fails with `pumpAssistant` removed).

### DR-ASSIST-2 The user's agent as a process (R-ASSIST-2, -4, -5, -6)

`cosmo_v2::ProcessAssistant` (`apps/cosmo/AssistProcess.{h,cpp}`, host, POSIX), made by the window's
factory (`linux_main.cpp:1568` — which first opens the control socket at `$XDG_RUNTIME_DIR/cosmo-<pid>.sock`
if `--control` did not; the event broadcast is now subscribed unconditionally) and by `cosmo-cc serve`'s
(`cli/main.cpp:2354`). `configFor(socket)` (`AssistProcess.cpp:206`): `cosmo-cc` beside the executable
(`<dir>/cosmo-cc`, `<dir>/cli/cosmo-cc`, else PATH), the workspace `<config>/agent`, and the default skills —
`arstro.color.grading` and every `arstro.color.grading.<part>` beside it (the skills the entry point loads —
`.style`; the entry first, the rest sorted; `defaultSkills`, `AssistProcess.cpp:178`) under `$COSMO_SKILLS_DIR`, else
the `COSMO_SKILLS_DIR` the build was configured with (the repository's `.claude/skills` in a developer build).
AGENTS.md lists each with what it is for (`agentsMd`). Guard: `cosmo_assist` and `cosmo_assist_acp` assert the
`.style` sub-skill is linked and listed (both fail with only the entry skill linked). `start` refuses an agent not on PATH by name
("Claude Code is not installed (`claude` was not found on PATH) - install it, or choose another agent in
Settings"), then `prepareWorkspace` (`:420`) links each skill directory into `<workspace>/.claude/skills/`
and writes `<workspace>/cosmo-mcp.json` = `{"mcpServers": {"cosmo": {"command": <cosmo-cc>, "args": ["mcp",
"--attach", <socket>]}}}`.

- **Claude Code** (`agent`'s program is `claude`): one process per conversation —
  `claude -p --input-format stream-json --output-format stream-json --verbose --mcp-config
  <workspace>/cosmo-mcp.json --append-system-prompt <systemPrompt> --allowedTools <kAllowedTools>
  <agentArgs…>`. `kAllowedTools` (`:28`) = `mcp__cosmo,Skill,Read,Glob,Grep,Write,Edit,TodoWrite,
  Bash(python3:*),Bash(ls:*),Bash(mkdir:*)` (R-ASSIST-5). `systemPrompt` (`:323`) says it is inside
  Cosmo, names the open project and its photo count, that edits are live and undoable, to use the
  colour-grading skill for grading, to look before and after, and to answer briefly. A message is
  `{"type":"user","message":{"role":"user","content":…}}` on its stdin. `parseClaudeLine` (`:375`):
  `system/init` → `Ready` ("Claude Code 2.1.316 - claude-…"), `assistant` text → `Text`, `tool_use` →
  `Tool` ("cosmo_run: select 2;set temp=5600", the first meaningful argument, 140 chars), `result` →
  `Done` (plus `Failed` when `is_error`).
- **Any other command**: run once per message as `sh -c <agent> <agentArgs>`, `{prompt}` replaced by the
  single-quoted message, or the message on stdin when there is no `{prompt}`; the whole stdout is one
  `Text`, a non-zero exit a `Failed` with the stderr tail, then `Done`. A second message while one runs
  is refused ("still answering").

`spawn` (`:344`) builds argv and the environment BEFORE `fork` (a threaded parent's child may only make
async-signal-safe calls), puts the child in its own process group, closes descriptors ≥ 3 (the window's
sockets, the GPU), `chdir`s to the workspace and `execve`s with `COSMO_CONTROL`, `COSMO_CC`, `COSMO_PROJECT`
added. The pipes are non-blocking; a message is written as the pipe takes it. `stop` (`:519`) closes stdin,
SIGTERMs the group, waits at most 500 ms, then SIGKILLs it. Proven with no network by ctest `cosmo_assist`
(`tests/assist/agent_test.sh`): a fake `claude` on PATH checks the MCP config, the socket, the workspace
skill and the system prompt, starts the configured `cosmo-cc mcp --attach` and edits through it — two turns
in one process, both edits read back from the served project — then a one-shot agent answering from stdin
with `COSMO_PROJECT` set, and a missing agent refused:

    printf 'assist send warm it up\nwait assist.state ready\nstate print\n' | cosmo-cc attach $S

The real Claude Code was checked by hand (2.1.316): the workspace's `.claude/skills/arstro.color.grading`
appears in its `init` skill list beside the user's own.

### DR-ASSIST-9 Any agent: ACP, a local model, a plain command (R-ASSIST-9, -5)

`ProcessAssistant::start` (`AssistProcess.cpp:454`) reads the kind from the setting: `acp:<command>` (an ACP
agent; `agentArgs` appended), `local:<url>|<model>` (an ACP agent too: `<cosmo-cc> agent --endpoint <url>
--model <model>`), `cmd:<command>` (one-shot), anything else Claude Code if its program is `claude`, else
one-shot. A missing program is refused with the detector's install hint. **The ACP client**
(`handleAcpLine`, `:577`): newline-delimited JSON-RPC 2.0 on the agent's stdio; `initialize` with
`protocolVersion 1`, `clientCapabilities {fs: {readTextFile: false, writeTextFile: false}, terminal: false}`,
`clientInfo {name "cosmo"}`; on its answer the agent's `agentInfo.title` names it, and `session/new` goes out
with `cwd` = the workspace and `mcpServers: [{name "cosmo", command <absolute cosmo-cc>, args ["mcp",
"--attach", <socket>], env []}]` — so no agent needs a configuration file. Its `sessionId` is `Ready`
("Fake ACP - connected over ACP"); messages sent before it, or while a prompt runs, queue and go one per
turn (`acpPrompt`, `:528`, the first carrying the AGENTS.md text). `session/update`: `agent_message_chunk`
text → `TextDelta`, `tool_call` → `Tool` (its title), `tool_call_update` status `failed` → `Failed`.
`session/request_permission` is answered by `permitted` (`:551`): allowed — `agentAllowAll`, a title naming
cosmo, kind read/search/think/fetch, `execute` starting `python3 `/`python `/`ls`/`mkdir `/`cat `/`head `/`tail `,
`edit` whose every location is in the workspace or the project's folder; the answer is the first
`allow_once`/`allow_always` (else `reject_once`/`reject_always`, else `cancelled`), and a refusal is an error line
naming it and `settings set agentAllowAll=1`. Any other request from the agent is answered -32601. An error on
`initialize`/`session/new` (-32000 = sign in first) ends it as `failed` with why; on a prompt it is `Failed` +
`Done`. **Streamed text** (`CosmoService.cpp:896`): `TextDelta`s grow ONE agent message (model revision per
chunk, no event); anything else closes it with one `assist.message` event. Claude Code is `Ready` as soon as it
is spawned (`:873`) — it prints nothing before its first message, so the tab sat at "starting" forever (the
user's report). **`cosmo-cc agent`** (`cli/main.cpp:2405`) is the ACP agent for a local model: `session/new`
connects to the socket named in the `--attach` of the cosmo server it was handed (else `COSMO_CONTROL`) and
uses `remoteBackend` (`:2240`, the same tools as `mcp --attach`); a prompt is up to 16 `POST
<endpoint>/chat/completions` (`HttpLite`, plain http, 10 min) with `cosmo_grade`, `cosmo_state`,
`cosmo_analyze`, `cosmo_run`, `cosmo_api` as functions; each call is a `tool_call` + `tool_call_update`, results
cut to 6000 chars; `cosmo_grade` runs `python3 <skill>/scripts/edit.py run $COSMO_PROJECT --out
<project>-graded [--mood] [--names]` with `COSMO_CONTROL` set. **Detection** (`detect`, `:228`; `assist agents`,
`CosmoService.cpp:1400`): Claude Code, Gemini CLI (`acp:gemini --experimental-acp`), OpenCode (`acp:opencode
acp`), Goose (`acp:goose acp`), Qwen Code (`acp:qwen --experimental-acp`), Codex (`acp:codex-acp`) by PATH;
Ollama (`/api/tags`) and LM Studio (`/v1/models`) probed at 127.0.0.1 with a 250 ms timeout, up to six models each
(`local:http://127.0.0.1:11434/v1|<model>`); a "Custom agent" keeps a setting that is none of these. On this
machine: `assist agents 2 of 8 found` (Claude Code, Custom). Guard: ctest `cosmo_assist_acp`
(`tests/assist/acp_test.sh`) — a fake ACP agent checks initialize, the MCP server in `session/new`, AGENTS.md and the
first prompt's context, gets a `python3` permission granted and an `rm -rf` refused, streams three chunks into one
message and edits the served project; a fake OpenAI-compatible server drives the real `cosmo-cc agent` to an edit
and an answer. `cosmo_core_tests` `the_agent_conversation_is_application_state` covers TextDelta and `assist agents`.

### DR-ASSIST-10 The skill for every agent (R-ASSIST-10)

`prepareWorkspace` (`AssistProcess.cpp:400`) links each skill directory as `.claude/skills/<name>` AND
`skills/<name>` and writes `AGENTS.md`, `GEMINI.md` and `QWEN.md` from `agentsMd` (`:200`): inside Cosmo, the
open project and its photo count, the five tools and what each does, each skill's `skills/<name>/SKILL.md` (the
grading one described), and to answer briefly. The skill's SKILL.md "Inside Cosmo" section says how each kind of
agent reaches it.

### DR-ASSIST-11 Choose an agent, connect, chat (R-ASSIST-11)

`AgentPanel::pickerShown` (`AgentPanel.cpp:232`) — no agent running and nothing said, or the user asked for
the choices (header **Agents**). Its `advance` cross-fades the chat and the choices (`mPick`, 180 ms), swaps
what the field holds (the chat draft is kept; the field shows the selected choice's setting, editable), and asks
for detection (`onDetect` → `assist agents`) the first time the list is empty ("Looking for agents…" until it
comes). Rows (39 px) show a radio, the name (dimmed when missing) and the note ellipsized once per width; a click
selects; the list scrolls (R6). Send is **Connect** there (`connect`, `:242`): `RightColumn` sends `settings set
agent=<field>` and `assist start` (`RightColumn.cpp:265`); the window saves an agent setting change to
settings.txt (`linux_main.cpp:558`). The header title cross-fades to "Choose your agent". Send is Stop only while
the agent is BUSY — during "starting" it sends (the runner queues it). Guards: `cosmo_ui_tests`
`theAgentTabTalksThroughTheService` (choices first; a click selects and shows the setting; Connect stores it and
starts the agent; a frame mid cross-fade; then the chat), shots `agent-choices`, `agent-connecting`.

### DR-ASSIST-12 An agent's reply as formatting (R-ASSIST-12)

`widgets/MarkdownText.{h,cpp}` (namespace `md`), three steps. `md::parse(text)` (`MarkdownText.cpp:541`)
normalises (`\r` dropped, ANSI CSI/OSC escapes removed, tab → four spaces), removes a closed `<think>…</think>`
(and anything before a lone `</think>`), turns an open one into a trailing `Thinking` block, then reads lines into
blocks: fenced code (``` or ~~~, unclosed = to the end), ATX headings, rules, pipe tables (a `|` line followed by a
delimiter row; `:-:` alignment), quotes (nesting flattened), bullets / ordered (`1.` or `1)`) / tasks (`- [x]`)
with depth = indent / 2 (≤ 3) and indented continuation lines, else paragraphs; each line of a block is a hard
break. `md::parseInline` tokenises code spans (an unclosed run = code to the end), links / images (label kept),
autolinks and bare `http(s)://` URLs, a whitelist of inline HTML tags (`<br>` = break, `<b>`, `<code>`… dropped;
`<model>` stays text), backslash escapes, and `*` `_` `~~` delimiter runs, then matches emphasis with
CommonMark's flanking rules and rule of three (`snake_case` and `2**3` stay text); an unmatched opener of two
that cannot close styles to the end (a reply mid-stream). Codepoints: ✓ ✔ ✅ ☑ → a `Tick`, ✗ ✘ ❌ → a `Cross`
(vector marks), arrows / box drawing / maths Roboto lacks → `Symbol` (JetBrains Mono), emoji and other
pictographs dropped. `md::layout(target, blocks, width)` fills styled words greedily with the target's real
metrics, merging a line's same-style words into one run; bold = Roboto SemiBold, italic = Roboto Italic, code
and symbols = mono a size down, code on a `secondary()` chip padded 3.25; a word wider than the line is cut at
a codepoint; a code-block line is cut by width; a table keeps narrow columns natural and shares the rest,
wrapping in the cell. Spacing: 6.5 between blocks, 3.25 between list items, 9.75 above a heading; headings 13 /
12 / 11 SemiBold. `md::paint` draws decorations (code box `background()` + border, quote bar, rules, bullets —
filled at depth 0 — task boxes) and runs with the message's fade, culled to the clip. `AgentPanel` lays out an
agent's reply once per width and per streamed change (`Shown::layout`, `AgentPanel.cpp:484`); tool titles pass
through `md::plain`; the user's and error messages are wrapped as plain text. The italic face is the sixth
embedded face (`CMakeLists.txt` `COSMO_FONT_LIST`, `font::sansItalic()`). Guards: `cosmo_ui_tests`
`anAgentsMarkdownBecomesFormatting` (styles; markers gone; streaming `**`; unclosed fence; every block kind;
breaks; `<think>`; ANSI / emoji / tick / arrow; `plain`; every run within the width; SemiBold and Italic faces)
and `theAgentTabTalksThroughTheService` (no `**` or backtick in any drawn text; fails with the formatting off),
shots `agent-markdown-streaming`, `agent-markdown`.

### DR-ASSIST-8 Agent queries off the UI thread (R-ASSIST-8)

`RenderService::queryPreview(slot, params, work)` (`core/ImageProcessing/src/engine/RenderService.h`) queues a
preview-size, level-0 render and returns a ticket; the worker takes ONE query per pass, after the pass's
pending preview, renders it (`renderQuery`), runs `work(frame)` on the worker, and parks the frame for
`takeQuery(ticket, &frame)` — non-blocking, answered once. Unthreaded builds render inline and are still
collected with `takeQuery`. `CosmoService::analyze` queues the edit (or `beforeParams`) with a `work` that
fills a shared `ImageStats`; `snapshot` queues one that fits (`fitFrame`) and calls the injected
`JpegWriter` (both hosts' writers are pure functions of their pixels, so they run on the worker).
`pumpQueries`, called from `pump` after `pumpAssistant`, publishes finished ones in order: the analysis
into the model with the same `info analyze …` line, or `snapshot.written`; a failure is
`command.rejected` + `lastError`, late. `queriesPending()` lets an in-order front end wait: `cosmo-cc`'s
`runLine` pumps until it is false (and fails the line on a late rejection); `cosmo-cc mcp --attach` waits,
after the pong, for `[evt] info analyze` / `[evt] snapshot.written` / `[evt] command.rejected`. Measured
with `cosmo-cc serve` on the dichoi project over the socket:

    analyze 2                            accepted in   8.1 ms | answer after   1950 ms | 239 pings meanwhile, slowest   9.8 ms
    snapshot /tmp/x.jpg 2 --edge 900     accepted in   8.1 ms | answer after    962 ms | 117 pings meanwhile, slowest   8.2 ms

(before: 2067 ms and 1085 ms with the app answering nothing). Guards: `cosmo_core_tests`
`analyze_measures_the_photo_before_and_after_the_edit` and `snapshot_and_ping_answer_a_client_on_the_far_side`
(now waiting through `queriesPending`), ctest `cosmo_mcp_attach` and `cosmo_assist`.

### DR-ASSIST-7 The Agent tab (R-ASSIST-7)

`AgentPanel` (`widgets/AgentPanel.{h,cpp}`) is the right column's sixth page (`RightColumn.cpp:262`,
`kTabAgent = 5`). `App::bindViewToModel` pushes `AppModel::assist` into it on every model revision
(`App.cpp:676`) — `setConversation` (`AgentPanel.cpp:179`) appends the model's new tail; each new message's
180 ms fade starts in `advance` (`:236`), which also cross-fades the state dot, eases the scroll toward the
newest message while the user has not scrolled up, and dims Send (0.45, not clickable) while the field is
empty. The conversation is laid out in `onPaint` (`:280`), wrapped with `measureText` (a word wider than
the line is cut at a codepoint), clipped to `messagesRect()`; the measured height is what the scroll clamps
against, and the indicator is drawn only when there is more. The empty state is a sentence naming the
agent, the loaded skill and that edits land as undoable steps; while starting/busy an "is working…" line
pulses (1400 ms) and `App::needsRedraw` stays true (`App.cpp:951`). Send/Enter (`PromptBox`, `:100`;
`send`, `:160`), Start and Stop call `onSend` / `onStart` / `onStop`, which `RightColumn` turns into
`assist send | start | stop` through `emitCommand`. The wheel reaches it through `scrollActivePanel`
(`RightColumn.cpp:429`, `scrollBy`, `:395`). While its field has the keyboard, `App::isTextEditing` is true
(`App.cpp:1224`), so typing "o" or "s" to the agent does not open or save. `EditStackTabs::tabCenterX(i)`
publishes where each tab is; the tests and shots that assumed five equal tabs now aim at it.
Guards: `cosmo_ui_tests` `theAgentTabTalksThroughTheService` (12 checks — reached by clicking its tab;
empty; Send → the agent got the message; a mid-fade frame with the live alpha < 1; an eased scroll frame
with the live offset short of its target; a reader scrolled up stays put; Stop); `cosmo_shots`
`agent-empty`, `agent-working`, `agent-message-arriving`, `agent-conversation`, `agent-overflow` at 1600×1000
and 1280×800.

### DR-ASSIST-13 One agent module, parameterised by an AssistProfile (R-ASSIST-13)
- `AssistProfile.h`: the struct (names, the CLI and its `attachArgs`, `localAgentArgs` or empty when
  the app ships no local-model loop, `envPrefix`, skills and blurbs, `agentsMd` / `systemPrompt`
  builders, `allowedTools`, `workspace`). `CosmoAssistProfile.{h,cpp}`: Cosmo's values.
- `AssistProcess.{h,cpp}`: `ProcessAssistant(profile, config)`; every former literal reads the
  profile (`mcpServerJson`, `claudeArgv`, `permitted`, `agentsMd`, `detect`, `findCc`,
  `defaultSkills`, `configFor`). It includes nothing of `cosmo_core` but `core/assist/Assistant.h`.
- `core/assist/Assistant.h` now also holds `AssistModel` / `AssistMessageModel`; `AppModel.h` uses
  them from there. `core/assist/AssistConversation.{h,cpp}`: the state machine and messages that
  were `CosmoService`'s own code, given the service's `AssistModel` and `Hooks` (emit the two
  events, build the launch, the refusal sentence). `CosmoService` owns one and forwards.
- `widgets/AgentPanel.{h,cpp}` includes the seam header only and takes its intro sentence and
  default agent name through setters whose defaults are Cosmo's words.
- **What a sibling app compiles and supplies:** `AssistProcess.cpp`, `core/assist/AssistConversation.cpp`,
  `widgets/AgentPanel.cpp`, `widgets/MarkdownText.cpp` (+ Roboto Italic); an `AssistProfile`; in its
  service an `AssistModel` in the model, the four commands, the two events and the four settings;
  in its host a factory making a `ProcessAssistant`, and a control socket for `mcp --attach`.
- Proof: `cosmo_assist_profile` builds the workspace, MCP config, allowed tools and AGENTS.md for a
  fake app "demo" and finds the profile's names and none of Cosmo's; `cosmo_assist`,
  `cosmo_assist_acp`, `cosmo_mcp_attach`, `cosmo_core`, `cosmo_ui` unchanged and green (74 of 74).
- Known drift, not fixed here: R-ASSIST-9 says Stop sends `session/cancel`; the code stops the
  process instead.

### DR-ASSIST-3 The agent's tools, in the running application (R-ASSIST-3)

**`snapshot`** (`CosmoService::snapshot`) selects the node like `analyze`, queues the edit or the as-shot
render to the worker (DR-ASSIST-8), fits it with `fitFrame` (`--edge`, default 1024) and writes EXACTLY
`path` through the injected `JpegWriter` (`setJpegWriter`, `CosmoService.h:72`; quality clamped 40..95,
default 85) — the window's is `exporter::write` with no source EXIF (`linux_main.cpp:1558`), `cosmo-cc`'s
the MCP preview's GdkPixbuf encoder (`cli/main.cpp:321`). No encoder, a group, or pixels not resident are
refused with why. It answers `[evt] snapshot.written node=3 size=1024x683 path=/tmp/a.jpg` (path last: the
one field that may hold a space). **`ping <token>`** emits `[evt] pong <token>` from `dispatch`
(`CosmoService.cpp:1216`) — synchronously, so on a socket the pong follows every event the client's earlier
lines caused.

**`cosmo-cc mcp --attach <socket>`** (`cmdMcpAttach`, `cli/main.cpp:2185`) builds no `Host`: its backend is a
`ControlClient` (`main.cpp:2061`) on the application's control socket. `roundTrip` sends a batch plus
`ping mcp<pid>-<n>` and takes everything up to the pong as the batch's answer; a line is parsed HERE first
(the one parser), so a typo never reaches the user's session. `cosmo_run` waits after `project open` /
`import` / `add` for `load.finished`; `wait` asks the model (`loadActive` / `exportActive` in `state print
--json`), because a load that ended before the client connected has no event left to wait for.
`cosmo_state` is the framed `state print --json`; `cosmo_preview` is a `snapshot` into
`$XDG_RUNTIME_DIR/cosmo-mcp-<pid>-<n>.jpg`, read back and deleted; `cosmo_analyze` is `analyze` +
`metadata`, then the model's JSON. The in-process `cosmo_analyze` now reads the same JSON (`formatModel`),
so both modes answer the same object. Events are broadcast to every client, so a reply may carry the
window's own `frame.ready` lines too.

**`cosmo-cc serve --control <socket> [--project f.cmp]`** (`cmdServe`, `main.cpp:2328`) is the window's
`pollControl` without the window: same parsing, `state print` framed, `ui dump` answered `(absent)`, an
8 ms loop as the clock. It is what `cosmo_mcp_attach` (ctest; `tests/assist/relay_test.sh`) runs the relay
against — six checks, ending with the edit read back from the SERVED session with `cosmo-cc attach`:

    build/apps/cosmo/cli/cosmo-cc serve --control $XDG_RUNTIME_DIR/c.sock --project p.cmp &
    build/apps/cosmo/cli/cosmo-cc mcp --attach $XDG_RUNTIME_DIR/c.sock      # what the agent runs

A socket path is limited to 107 bytes (`sun_path`); the session scratch dirs are longer, hence
`$XDG_RUNTIME_DIR`.


## 22. The 2026-11-17 UI/UX audit (R-UX)

### DR-UX-1 One modal gate (R-UX-1, D-73)
`App::modalOpen()` (`App.cpp`) is true while any of `mConfirmDialog`, `mInfoDialog`, `mExportDialog`,
`mPresetDialog`, `mSettingsDialog`, `mHistoryView` is open. `App::key` asks it first (after the
loading-screen swallow): the key goes to the topmost open modal's key handler - `ConfirmDialog::handleKey`,
`InfoDialog::handleKey`, `ExportDialog::modalKey` (its `handleKey`: text fields, Escape), and the new
`PresetDialog::modalKey` (Escape cancels, Enter confirms the ticked categories), `SettingsDialog::modalKey`
(Escape or Enter = Done) and `HistoryView::modalKey` (Escape or Enter closes) - and `key` returns true
whatever the modal did with it. The two shared widgets' `modalKey` are additive inline methods; an app
that does not call them is unchanged. The host (`linux_main.cpp` `onKey`) asks `app.modalOpen()` before
its accelerators, sends Escape / Enter (or key code 0) to `app.key` and returns, replacing the block that
named only the confirm dialog. Guard: `cosmo_ui_tests` `aModalOwnsTheKeyboard`.

### DR-UX-2 File ▸ Close Project (R-UX-2, D-74)
`App::buildMenus` (the Settings menu is gone since DR-FAMILY-8; Settings… is under File): File has "Close Project" →
`App::requestCloseProject()`. Clean → `closeProject()`; dirty → the R-HOME-1c confirm (Cancel /
Don't save / Save, DR-FAMILY-12) whose Save and Discard end in `closeProject()`. `closeProject()` sets
`mCloseOnReturn` and calls `showHome()`; `renderReturn` consumes the flag when the return transition
reaches `Phase::ReturnLoad` (the editor is fully covered): it dispatches `project close` (direct
`resetWorkspace()` with no service), clears the editor's visible state (`App::resetWorkspace`), the
top bar's project name and the histogram (`HistogramWidget::clear()`, additive), and re-syncs.
Guard: `cosmo_ui_tests` `closingAProjectAsksFirstAndClearsTheChrome`.

### DR-UX-3 Delete asks first (R-UX-3, D-75)
`App::requestDeleteSelected()` shows the confirm dialog (title "Remove <n> item(s) from this project?",
message "This cannot be undone. The file(s) on disk are kept." - one line, because the dialog does not
wrap) with Cancel and a destructive Remove that calls `deleteSelected()`. The Delete key (`linux_main.cpp`) and the filmstrip context menu's Delete call it;
`deleteSelected()` and the `delete` command are unchanged. `EditSession::deleteSelected`
(`core/EditSession.cpp:286`) erases the nodes outright and no History records it, which is why it asks.
Guard: `cosmo_ui_tests` `deleteAsksBeforeRemovingAPhoto`.

### DR-UX-4 The photo's Export button (R-UX-4, D-76)
`TopBar` (`widgets/TopBar.cpp`) draws an accent-filled **Export** button (download glyph + label,
61.75 x 20.5) at the right end of the bar; the rail toggle sits to its left and the filename readout
to the left of that. `onExport` -> `App::openExportDialog()`. `setExportEnabled(bool)` records intent
and `advance` eases `mExportEnable` (180 ms): disabled it is drawn at 35 % and neither hovers nor
fires. `App::refreshLibrary` enables it when the tree holds a leaf with a slot. `exportRect()` and
`exportEnabledAmount()` are public for a test. Guard: `cosmo_ui_tests`
`thePresetRowIsLabelledAndExportHasAButton` (labels drawn; dimmed click opens nothing; the dim is
mid-tween a frame after it changes; the click opens `ExportDialog`).

### DR-UX-5 No dead controls (R-UX-5, D-77)
`XformPanel::setUnbuiltControlsShown(false)` (opt-in, default shown) hides the Flip Horizontal /
Vertical and Auto Horizon / Geometry buttons (`visible = false` in `layout()`) and skips their two
headers in `onPaint`; `RightColumn` calls it. Interstellar's inspector never calls it and draws the
panel as before. Home: DR-HOME-6. Guards: `cosmo_ui_tests` `theEditStackIsConsistent`,
`cosmo_widget_tests` `homeHasNoDeadLinksAndShowsTheBuildsVersion`.

### DR-UX-6 Text fits (R-UX-6, D-78)
`widgets/TextFit.h`: `fitTextEnd` / `fitTextFront(target, text, maxW, px, family)` ellipsize with
`IRenderTarget::measureText`, cutting on UTF-8 code points. `TopBar::onPaint` draws the right-hand
group first (filename capped at 220 px and measured), then the project name: the span is from the
menu strip's right edge + 9.75 to the right group's left edge - 9.75; the name is ellipsized to the
span and drawn at the span's LEFT (DR-FAMILY-9; it was centred); under
26 px it is not drawn. `titleRect()` / `titleDrawn()` report what the last paint drew.
`PresetTree::onPaint` ellipsizes each row to `width - labelX - 6.5`. Guard: `cosmo_ui_tests`
`aLongProjectNameAndPresetNameAreFitted`.

### DR-UX-7 Empty and missing states (R-UX-7, D-79)
`PhotoCanvas::setNotice(None|Empty|Missing, detail)` records intent; `advance` eases `mNoticeAmt`
(in 180 ms, out 120 ms; a change of notice fades out, swaps, fades in; the first frame sets) and
`onOverlay` draws a 92 % stage-coloured cover, a 13 px title, two 11 px lines and - Empty only - an
accent **Add photos** button (`noticeButtonRect()`, `onAddPhotos` -> the host's `onOpenRequested`).
Missing shows the path front-ellipsized in mono. `App::updateStageNotice()` decides every frame from
`EditSession::nodes()`: Empty when the root has no children; Missing when the last selected node is a
leaf with no slot and nothing is still pending. `Filmstrip::Cell::missing` (opt-in, default false)
draws a plate, a struck-through frame mark and the ellipsized name; `App::refreshLibrary` sets it for
a slotless leaf that is not loading and names it from the node's `sourcePath` when the project stored
no name. The same function now makes a selected slotless leaf the PRIMARY cell (it used to match
every slotless leaf by `slot == -1`). `PresetTree` draws "No presets yet" and two muted lines while it
has no rows (`emptyAmount()`, eased 180 ms, faded with the rail's width). Guards: `cosmo_ui_tests`
`anEmptyProjectAndAMissingPhotoSayWhatTheyAre`; shots `editor-empty`, `editor-missing{,-mid}`.

### DR-UX-8 Readouts in real units (R-UX-8, D-80)
`EditControls.h`: `formatEditControl(control, track)` returns "+0.40 EV" (rows whose conversion is
`toEv`), "6200 K" (`toKelvin`, nearest 10), "1.0 px" (`toRadiusPx`), an unsigned integer for a range
starting at 0 or above, a signed integer otherwise; `kEditReadoutWidth = 48.75`. `RightColumn`'s
constructor walks `editControls()` beside `ParamPanel::row(i)`, sets every row's value width to it and
assigns `SliderRow::formatValue` where the labels match. Interstellar does not include
`EditControls.h` (only a comment in `core/ParamRegistry.cpp` names it) and its rows keep the default
readout. Not covered: the Mask and Grade tabs' own sliders. Guard: `cosmo_ui_tests`
`sliderReadoutsAreInRealUnits`.

### DR-UX-9 Header case, the Mask hint, the scroll indicator (R-UX-9, D-81)
(a) `sectionHeaderUpper()` (`widgets/SectionHeader.h`, additive) uppercases ASCII; `CurvePanel`,
`GradePanel` and `XformPanel` gain an opt-in `upperHeaders` (default false) that `RightColumn` sets;
`MaskPanel` (cosmo only) writes its headers in capitals. (b) `MaskPanel` draws two muted 10 px lines
under the add chips while `mMasks` is empty, eased by `mEmptyAmt` (`emptyAmount()`). (c)
`RightColumn::onOverlay` draws a 3.25 px pill 4.875 px from the page's right edge - AgentPanel's
indicator, copied - from `activeScroll()` (the active page's `contentHeight()` / `scrollOffset()`,
read-only accessors added to `ParamPanel`, `MaskPanel`, `StackPanel`, `GradePanel`); its presence is
eased by `mScrollInd` (180 ms) and the last thumb drawn is what fades out. `scrollThumbRect()` and
`scrollIndicatorAmount()` are public. The Xform page has no scroll at all (unchanged) and the Agent
tab keeps its own indicator. Guard: `cosmo_ui_tests` `theEditStackIsConsistent`.

## DR-BRAND — The logos and their animations (R-BRAND)

### DR-BRAND-1 The module (R-BRAND-1, R-BRAND-6)
`widgets/BrandMark.{h,cpp}`, namespace `arstro::cosmo_v2::brand`. `poseAt(mark, phase, ms)` is a pure
function returning a `Pose` — per part: translations, the moon's angle, one uniform ring scale, and
alphas; the defaults are the rest pose. `draw(target, box, mark, pose, structureColour, alpha)` maps
the 96 grid into the largest centred square of `box`. Tracks are keyframes whose easings are the
brand pages' cubic-beziers, solved by bisection (`Out .2,.8,.2,1`, `In .6,0,.9,.4`,
`InOut .7,0,.3,1`, `Sine .42,0,.58,1`). The two-tone is one `setLinearFill` across the whole mark,
(8,92)→(88,4). What the HAL lacks is built by hand and said so in place: round stroke ends are discs,
the ship's round corners are a traced outline, the moon's streak is eight short strokes of rising
alpha, a passing streak is two two-stop fills. The Solaris sun is clipped by a fixed `clipRect` at
y = 49.5 and only translates behind it. Compiled into cosmo by its source glob, and listed in
`apps/interstellar/app/CMakeLists.txt` and `apps/solaris/app/CMakeLists.txt`.

### DR-BRAND-2 On Home (R-BRAND-2)
`HomeScreen` (all three apps) owns a `brand::Player`, calls `showUp(now, false)` on its first
`advance`, and draws the mark at `Rect{kPad − 2, 18, 36, 36}` in `palette::foreground()`, above the
wordmark.

### DR-BRAND-3 The three animations, measured (R-BRAND-3, -4, -5, -7)
`cosmo_widget_tests` → `test_brand_marks_obey_the_animation_law` asserts, for each mark: show up
starts with nothing and ends at rest and differs from rest mid-way; disappear starts at rest and ends
with nothing; the body is partly transparent AND in two different places at 70% and 82% of the exit;
the largest opacity change in any 8 ms of the exit is under 0.06; a quarter of the way into the
flight the body has covered under 20% of the distance; the loop is at rest at 0 and identical after
one period; Interstellar's ship never moves sideways in the loop.
`test_brand_player_leaves_the_loop_only_at_a_boundary` asserts the Player keeps flying until the
latched boundary, dates the exit from the boundary, and under reduced motion fades with no travel.
**Two defects those tests found before anything shipped:** exit fades eased `In` ended in a pop
(0.10 of alpha in one 8 ms step — fades are `Sine` now, and `In` is for position only); and the loop
boundary was recomputed every frame as "the next one" and never reached (it is latched when asked).

## DR-FAMILY — One family, one behaviour (R-FAMILY)

The shared building blocks of the three apps' common UI, as built on 2026-11-17 (step 1), and
**Cosmo's adoption of them (DR-FAMILY-8…14, the same day)**. Interstellar's and Solaris's adoption
is in their own documents. Each block is opt-in; DR-FAMILY-7 is the one
that changes pixels. The standard itself (R-FAMILY-0) is recorded for the family in
`.claude/skills/arstro.rule.design/SKILL.md` §2.7.

### DR-FAMILY-1 Menu rows: shortcut, separator, disabled, keyboard (R-FAMILY-1)
`MenuStrip::Item` (`widgets/MenuStrip.h:42`) and `ContextMenu::Item` (`widgets/ContextMenu.h:27`) are
`{label, action, shortcut, enabled = true, separator = false}` — the three new fields come after
`action` with defaults, so `{label, action}` initialises one unchanged — plus `Item::sep()` (a
separator row) and `selectable()` (`enabled && !separator`).
- **Rows.** A row is 24 px; a separator row is 9.75 px (`space::u(3)`) with a 1 px
  `palette::border()` rule across its middle, inset 3 px like the hover wash. `itemTop` sums the row
  heights, so a menu with no separator is `i × 24` exactly as before. `itemRect`, `itemAt` and the
  new `itemIndexAt(point)` count every row: **a separator has an index and a rect.**
- **Shortcut column.** Drawn at 10 px `font::mono()` in `palette::mutedForeground()`, its right edge
  on `menu right − 11`, placed by `measureText` of that shortcut. A menu with at least one shortcut
  is `max(152 | 150, widest label + 26 + widest shortcut + 22)` wide, both measured in the paint
  (`MenuStrip::onOverlay`, `MenuStrip.cpp:331`; `ContextMenu::onOverlay`, `ContextMenu.cpp:300`) and
  kept for the hit-test; before the first paint `dropdownRect` (`MenuStrip.cpp:95`) / `menuRect`
  (`ContextMenu.cpp:153`) answer with the estimate. **A menu with no shortcut keeps the estimated
  width it always had** — that is what leaves every existing menu pixel-identical.
  `shortcutRect(...)` publishes where each was drawn.
- **Disabled.** Label in `mutedForeground`, shortcut at 0.55 of its alpha; `Move` never stands on
  it, so it has no wash; a click on it (or on a separator) is consumed and does nothing — the menu
  stays open.
- **Keyboard.** `menuKey(KeyEvent)` (`MenuStrip.cpp:139`, `ContextMenu.cpp:126`) — public, called by
  a host that routes keys to an open menu; nothing calls it yet. Down / Up step to the next
  `selectable()` row, wrapping; Home / End; Enter runs the row and closes; Escape closes; on the
  strip, Left / Right open the neighbouring menu on its first selectable row. The cursor is
  `cursorItem()` and is washed through the same `HoverFade` the pointer drives
  (`itemHoverAmount(i)`, live), and survives the pointer being elsewhere; the pointer takes it back
  only by standing on a row.
- Test: `cosmo_widget_tests` → `test_family_menu_strip_rows`, `test_family_context_menu_rows`
  (`widgets/tests/widgetTests.cpp:1826`, `:1968`). Shots: `family-menu-{shortcuts,shortcuts-mid,
  disabled-hover,keyboard,plain}`, `family-context-menu`.

### DR-FAMILY-2 Toast (R-FAMILY-2)
`widgets/Toast.{h,cpp}`, a `Segment` painted in `onOverlay`, input-transparent. `enum class Kind
{Info, Warning, Error}`; `show(kind, text, nowMs)` starts at once, `show(kind, text)` on the next
`advance`. Height 28, text 12 px `font::sans()`, 16 px side padding, popover fill + `border()` for
every kind; Warning / Error add a 3 px bar (`kBarW`) at the left and a 12 px glyph (triangle /
crossed circle) in `palette::warning()` / `palette::destructive()`. `mAmount` 0→1 in
`motion::kToastInMs` (150, EaseOut), held `kToastHoldMs` (3200) from the last `show`, 1→0 in
`kToastOutMs` (300, EaseInOut); it is drawn `(1 − amount) × 12` px above its resting place, so it
slides as it fades. A `show` while `amount > 0` with other words or another kind keeps the old
words and runs `mSwap` 0→1 in `kCrossFadeMs` (200, EaseInOut): old at `amount × (1 − swap)`, new at
`amount × swap`. The words are cut by `fitTextEnd` to `min(640, width − 64) − glyph`. The caller
sets `x`, `y` (the resting top) and `width` (the band it is centred in). Published: `rect()` (as last
drawn, local), `amount()`, `swapAmount()`, `kind()`, `text()`, `isShowing()`; `translate` is an
opt-in hook for a host that draws in its language. These are Solaris's toast's numbers
(`apps/solaris/app/App.cpp`, R-UI-15). Compiled into Cosmo by its source glob and used by nothing;
**Interstellar and Solaris list Cosmo's sources explicitly and must add `widgets/Toast.cpp`.**
Test: `test_family_toast` (`widgetTests.cpp:2026`). Shots: `family-toast-{info,warning,error,in-mid,
out-mid,swap-mid,long}`.

### DR-FAMILY-3 ConfirmDialog's destructive style (R-FAMILY-3)
`ConfirmDialog::DestructiveStyle {Filled, Outlined, Auto}` (`widgets/ConfirmDialog.h:48`),
`setDestructiveStyle` / `destructiveStyle`, default `Filled`. `drawsOutlined(i)`
(`ConfirmDialog.cpp:87`) resolves it for a button: never for a non-destructive or a primary button;
`Outlined` always; `Auto` when any button of the dialog is primary. An outlined button is a 1 px
`destructive()` stroke with `destructive()` words; a filled one is as before. `setOutlinedDestructive
(bool)` and `outlinedDestructive()` remain (Solaris calls the first, its tests the second) and map
to `Outlined` / `Filled`. Test: `test_family_confirm_destructive_style` (`widgetTests.cpp:2136`).
Shots: `family-confirm-{auto,auto-single,default}`.

### DR-FAMILY-4 Tokens (R-FAMILY-4)
`Theme.h`: `palette::warning()` = #E3B341 (`:115`), not derived from the accent slot; `namespace
space` (`:168`) — `u(n) = 3.25 n`, `padX` 9.75, `gap` 6.5, `rowH` 22.75, `barH` 29.25, `modal8/16/32`;
`namespace motion` (`:183`) — `kHoverMs` 120, `kModalOpenMs` 150, `kModalCloseMs` 120, `kDropdownMs`
160, `kDissolveMs` 160, `kScrollMs` 180, `kCrossFadeMs` 200, `kSelectMs` 200, `kSlideMs` 220,
`kCatchUpMs` 220, `kReflowMs` 260, `kScreenFadeMs` 260, `kToastInMs` 150, `kToastOutMs` 300,
`kToastHoldMs` 3200. Interstellar's and Solaris's own `space::` / `motion::` are untouched and still
win inside their namespaces. Cosmo's existing widgets keep their literals. `cli/webTokens.cpp`
prints `--warning`; `web/css/tokens.css` is regenerated (`cosmo_web_tokens_current`).
Test: `test_family_tokens` (`widgetTests.cpp:2197`).

### DR-FAMILY-5 Wordmark and DirtyDot (R-FAMILY-5)
`widgets/Wordmark.h` (header-only): `Wordmark::draw(target, name, x, baselineY, sizePx, alpha = 1)`
draws `name` in `foreground()` and `.` in `primary()`, both `font::sansSemiBold()` tracked
`−0.03 × size`, the dot at `x + measureText(name)`; returns the width; `Wordmark::width(...)` is the
same number without drawing. `widgets/DirtyDot.h` (header-only, a value, not a Segment):
`set(bool)` / `setImmediate(bool)`, `advance(nowMs)` (the first one places it; a change eases over
`motion::kCrossFadeMs`, EaseOut), `amount()` (live), `draw(target, centre, alpha = 1)` — a circle of
radius 3 in `foreground()`; `kGap = 8` is the family's distance from the name's end to the dot's
centre. **Wired into nothing**: that was step 1; Cosmo's top bar draws both since DR-FAMILY-9.
Test: `test_family_wordmark_and_dirty_dot` (`widgetTests.cpp:2215`). Shot: `family-wordmark-dirtydot`.

### DR-FAMILY-6 SegmentedControl::highlightPos (R-FAMILY-6)
`double highlightPos() const` (`widgets/SegmentedControl.h:39`) returns `mHiPos.value()` — the
continuous slot index the highlight is drawn at. Test: `test_family_segmented_highlight_pos`
(`widgetTests.cpp:2264`).

### DR-FAMILY-7 The History card's title and radius (R-FAMILY-7)
`HistoryView::title` defaults to `"History"`; it is drawn at 14 px (`kTitlePx`)
`font::sansSemiBold()` with no tracking (`widgets/HistoryView.cpp:246`; it was 12 px, tracked
`0.12 × 12`), and the card is `radius::control()` (`:240`; it was a literal 6). **Pixels change in
Cosmo's History card and in Solaris's** (Solaris sets `title` to its own uppercase word, so there
only the size, the tracking and the corner change until Solaris adopts the standard). The web
port (`web/js/desktop/history.js`) still draws the old card — PARITY W22.
Test: `test_family_history_title` (`widgetTests.cpp:2285`). Shot: `family-history`.

### DR-FAMILY-8 Cosmo's menus (R-FAMILY-8)
`App::buildMenus` adds five menus - File · Edit · Develop · Preset · View - whose rows come from
`App::menuItems(menu)` (`App.cpp:526`):
- **File**: Home (→ `requestHome`, so it asks) · New Project… `Ctrl+N` (→ `requestNewProject`) ·
  Open… `Ctrl+O` ‖ Save `Ctrl+S` · Save As… `Ctrl+Shift+S` ‖ Export… ‖ Settings… `Ctrl+,` ‖ Close Project.
- **Edit**: Undo `Ctrl+Z` (labelled `Undo <label>` from `model().history.entries[current].label`
  when `canUndo`) · Redo `Ctrl+Shift+Z` ‖ History…. Redo is not labelled: the model does not say
  which branch a redo takes.
- **Develop**: Copy Settings · Paste to Selected · Paste to All Images ‖ Group Selection · Ungroup Selection.
- **Preset**: Save Preset… · Import Preset….  **View**: Show/Hide Presets (`toggleRail`) · Show/Hide Agent.

Disabled rows: Save / Save As… / Export… / Save Preset… with no photo in the tree; Undo / Redo by
`canUndo` / `canRedo`; History… with no history; Copy with no edit target; the Pastes with nothing
copied; Group with an empty selection; Ungroup with no group selected. `menuStateKey()`
(`App.cpp:500`) packs everything `menuItems` reads into one string; `refreshMenus()` (`:585`),
called every editor frame, calls `MenuStrip::setItems` for each menu only when that key changed
AND no menu is open. `setAgentShown` (`:597`) calls the new `RightColumn::setActiveTab` and
remembers the tab to return to. Keys: `App::key`, after the modal gate, gives every key to
`MenuStrip::menuKey` while `openIndex() >= 0` and returns true; the host forwards Up / Down / Home /
End as well as Left / Right (`linux_main.cpp:1421`). The right-click menu's "Add Photo…" has U+2026
and its Group / Ungroup rows are disabled the same way.
Test: `cosmo_ui_tests` → `theMenusAreTheFamilys` (`tests/ui/uiTests.cpp:1049`). Shots: `fam-menu-{file,
file-mid,file-keyboard,file-keyboard-mid,edit,develop,preset,view}`, `fam-view-hide-agent`.

### DR-FAMILY-9 Cosmo's top bar and window title (R-FAMILY-9)
`TopBar::onPaint`: the wordmark is `Wordmark::draw(t, "cosmo", …, 13)` (`widgets/TopBar.cpp:221`).
The project name is drawn at `menus right + 9.75`, 12 px `sansMedium`, `fitTextEnd` to the span that
ends `9.75 + kDotRoom` (14.25) before the right-hand group; under 26 px it is not drawn. The
`DirtyDot` (`mDirty`) is drawn at `name end + DirtyDot::kGap` on the bar's centre line (`:289`);
`setDirty(bool)` records the target and `advance` eases it (200 ms); `dirtyAmount()` and
`dirtyDotCentre()` are published. **The filename gives way first:** with a project name the
readout is capped to what is left after `min(120, name width)` + the dot's room (`:247`); under
36 px only `(i/n)` is drawn. The save icon (`icon::save`, 12 px in a 20.5 box, `saveRect()` `:144`,
left of Export; the rail toggle moved left by 27) is `lerpColor(muted@45%, foreground,
dirtyAmount())` with the hover wash scaled by the same amount; a click calls `onSave` only while
the target is dirty. `App::renderEditor` calls `mTopBar->setDirty(model().dirty)` every frame;
`onSave` is `saveWorkspace()`. `App::windowTitle()` (`App.cpp:2121`) returns `Cosmo` on Home and
during the return, else `[*]<name> — Cosmo` from the top bar's name (the load's name during the
open transition) and `model().dirty`; the host's `onTick` sets the GTK title when the string
changes (`linux_main.cpp:1317`).
Test: `theTopBarSaysWhatIsUnsaved` (`uiTests.cpp:1164`). Shots: `fam-topbar-{clean,dirty-mid,dirty}`
at 1600x1000, 1024x640 and 584x466.

### DR-FAMILY-10 What marks a project unsaved (R-FAMILY-10, D-63)
`EditSession::recordHistory()` returns whether a step was recorded (`core/EditSession.cpp:479`;
seeding an empty timeline is not one) and `submitWith` sets `mDirty` only then (`:526`).
`applyHistoryParams` (undo / redo / jump), `recordSlotEdit` when it records, `createGroupFromSelection`,
`ungroupSelected`, `renameGroup` (a different name) and `deleteSelected` (something removed) set it
themselves; `setBypassed` already did. Test: `cosmo_core_tests`
`the_model_carries_what_a_second_view_draws` (select, select next / prev and a re-render stay clean;
undo, group, rename, ungroup, delete each make it dirty).

### DR-FAMILY-11 Cosmo's toast (R-FAMILY-11)
`App` owns one `Toast` (`mToast`), in neither screen's tree: `App::render` draws the screen
(`renderScreen`), then sets the toast's `x = 0`, `y = TopBar::kHeight + 4`, `width = mW`, advances it
and calls `renderOverlay(target, rootTransform())` (`App.cpp:1142`); `needsRedraw` is true while
`isShowing()`. Sources: `saveProjectAs` → Info `Saved` / Error `Could not save <file>` (`:2271`;
`saveWorkspace` and the host's Save As dialog go through it, `saveWorkspaceAs` stays silent for
New Project); `exportFinished(written, failed, why)` (`:618`) → Info `Exported N photo(s)` or Error
`F of T photos could not be exported: <why>` / `Export failed: <why>`, called by the host's batch
(`linux_main.cpp:943`, with the first failure's reason) and for the service's `ExportFinished`;
`onServiceEvent` (`:632`, subscribed in the constructor through a weak token) → Error with the
text of every `CommandRejected` / `Error` event except the agent's (`assist…`), which its tab
already shows. Test: `theToastSaysWhatHappened` (`uiTests.cpp:1250`). Shots: `fam-toast-{error-in-mid,
error,swap-mid,exported,saved-mid,saved,out-mid}`.

### DR-FAMILY-12 Cosmo's unsaved-changes dialog (R-FAMILY-12)
`App::askUnsaved(proceed, forget = true)` (`App.cpp:2036`) is the one question; `requestHome`,
`requestCloseProject`, `requestQuit` and `requestNewProject` call it. Title `Save changes to "<name>"?`
(the name cut on UTF-8 boundaries and ended with U+2026 until the title's estimate fits 360 px),
body `Your changes will be lost if you don't save them.`, buttons `Cancel`, `Don't save`
(destructive; marks the session clean when `forget`), `Save` (primary; `saveWorkspace()` then
`proceed`). The dialog is constructed with `setDestructiveStyle(Auto)`. `requestNewProject` passes
`forget = false`. Test: `theUnsavedDialogIsTheFamilys` (`uiTests.cpp:1309`). Shots:
`fam-unsaved-dialog{,-mid,-hover-dont-save}`, `fam-remove-confirm`.

### DR-FAMILY-13 Cosmo's keys (R-FAMILY-13)
`App::shortcutFor(key, ctrl, shift)` (`App.cpp:2132`) maps a lowercase ASCII letter, `,`,
`kKeyDelete` (127) or `kKeyBackspace` (8) to `Shortcut::{Open, NewProject, Save, SaveAs, Settings,
Undo, Redo, Delete}`; without Ctrl only Delete / Backspace mean anything. `App::shortcut` (`:2148`)
runs it: swallowed (true, nothing run) during `Screen::Loading`, behind `modalOpen()`, while
`isTextEditing()` or a menu is open; on Home only Open (→ `onOpenProjectRequested`), NewProject and
Settings act. The host's `onKey` translates GDK's key and calls it (`linux_main.cpp:1471`); its own
`o` / `s` / Ctrl branches are gone. `saveDialog` (the quick export) is still wired to
`onExportRequested` and has no caller. Test: `theKeysAreTheFamilys` (`uiTests.cpp:1374`).
**Not run:** the GDK translation itself needs a window.

### DR-FAMILY-14 Cosmo's words and Home's empty state (R-FAMILY-14)
`HomeScreen`: actions `New project` / `Open project…` / `Import catalog…`, header `Recent projects`,
the dashed card `New project`. With `mCards.empty()` (`showsEmptyState()`): `relayoutGrid` gives the
dashed card no rect, and `onPaint` (`widgets/HomeScreen.cpp:656`) draws, centred in the grid
viewport, `No recent projects` (13 px SemiBold), the hint (11 px muted; `Create or open a project.`
when the long form does not fit; `fitTextEnd` as the backstop) and an outline button `New project`
(34 high, `emptyButtonRect()` `:374`), which shares the dashed card's hover id and click
(`onNewProject`). The touch shell's buttons and titles follow (`New project`, `Open project`,
`Import catalog`, `Recent projects`, `Open image`, `Import folder`, U+2026 for its path).
Test: `homeSpeaksInSentenceCaseAndSaysWhenItIsEmpty` (`uiTests.cpp:1448`). Shots:
`fam-home-empty{,-hover-mid,-hover}` at three sizes.
