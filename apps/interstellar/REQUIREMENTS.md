# Interstellar — Requirements (intent tier)

**What Interstellar is asked to do, why, and what happened to each request.** `R-<AREA>-<n>`; status
in the section heading. Read before any code; conflict-check before accepting a new one
(`arstro.rule` §2). As-built is [`docs/requirements.md`](docs/requirements.md) (`DR-`).

> **This is the SECOND specification.** The first (commit `903b121`, built at `69b91eb`) is withdrawn
> whole. It was not wrong in its parts — the address space, the automation model and the binding
> language were sound and some return here — it was wrong in its **centre**: it made the timeline the
> app and colour an embed, so two builds shipped a cutting tool whose colour authority was a test
> fake. **Interstellar is a colour tool that can cut**, not a cutting tool that can grade. Every
> requirement below is ordered by that sentence, and `R-RACK` comes before `R-TL` on purpose.

**Status legend:** `📋 SPECIFIED` · `🚧 IN PROGRESS` · `✅ IMPLEMENTED` · `⚠️ REOPENED (D-n)` ·
`❌ WITHDRAWN`.

---

## Global rules — 📋 SPECIFIED

- **R-G-1 The design law binds this app by reference.** `.claude/skills/arstro.rule.design` — every
  visible change animates, tokens only, R1–R6. **No value from it is restated here**; cosmo's own
  `R-G-1` predates the shared law and now duplicates it, and a third copy is how a rule becomes
  three rules.
- **R-G-2 Cosmo is the reference implementation, and the divergence is ONE token.** Interstellar
  *aliases* cosmo's radii, fonts, spacing and every neutral colour, and declares only the **accent**
  itself (R-UI-2). A forked token file is a divergence with a delay fuse; a forked *accessor* is a
  deliberate, auditable four lines.
- **R-G-3 One authority per fact.** A source's colour exists once. A clip's position exists once. A
  derived timeline stores a *delta*, never a copy of what it derived from.
- **R-G-4 Nothing is reachable only by clicking.** Every behaviour is a `Command`, observable in the
  `AppModel` or the `Event` stream, assertable from a shell with no display.

---

## R-SCOPE — what this is — ✅ IMPLEMENTED (Home + Edit{Grade, Cut, Deliver}; core UI-free)

- **R-SCOPE-1** Interstellar is a **video colour tool with an editor attached**. Its subject is
  grouping and blending colour across the footage of a production; its timeline exists so a graded
  look can be cut, versioned and delivered.
- **R-SCOPE-2 Four surfaces, and no more in v1:** a **Home** page of projects, and an **Edit** page
  of three tabs — **Grade** (grouping + colour), **Cut** (arrangement), **Deliver** (render).
  (**AMENDED (R-SONG-7), 2026-11-18:** and a fourth Edit tab, **Song** — not a surface of
  Interstellar's own: it is Solaris's window, hosted, for a song the project places.)
- **R-SCOPE-3** `interstellar_core` is UI-free: no Artboard, no GTK, no codec, no OS paths. The CLI,
  the GUI and the tests are peers over one service.
- **R-SCOPE-4 Not in v1**, stated so it is not silently attempted: node-graph compositing, motion
  tracking, stabilisation, optical-flow retiming, subtitles, multi-user editing, and any audio
  capability beyond placing and gain-staging a clip (R-AUD-5).
  (**AMENDED 2026-10-05, user request "implement all the features you suggest" for film work:** a
  grading node graph (R-CLR-3), window tracking (R-CLR-2), captions (R-DLV-1), and audio playback,
  waveforms, meters and a mix in renders (R-AUD-6..9) are now in scope. Stabilisation, optical-flow
  retiming and multi-user editing stay out.)
- **R-SCOPE-5** v1 platform is Linux. Windows follows cosmo's MSYS2 path.

---

## R-RACK — grouping and colour: the centre of the app — ✅ IMPLEMENTED (DR-RACK-1..8, DR-RACK-3b/3c; limits D-1, D-2)

**This is the requirement the first version failed. It is first, and nothing else is accepted as
done while its authority is a fake.**

- **R-RACK-1 The rack is Cosmo's group tree, hosted — not re-implemented.** Interstellar owns a real
  `cosmo::CosmoService` in-process. Sources and groups are its nodes; a group's parameters compose
  onto its descendants through Cosmo's own `composeParams`. Interstellar stores **no `EditParams`,
  no curve, no mixer, no mask and no LUT reference**, ever.
- **R-RACK-1a A Cosmo project opens directly.** (**Added 2026-11-17**, the founder: *"interstellar
  can open both solaris and cosmo project"*.) `project open <path.cmp>` makes a project **around**
  that `.cmp`: it is the rack, there is one empty `main` timeline, and the `.isp` is
  `<stem>.isp` beside it, **in memory only**: opening a photographer's project writes no file, and
  the project reads as unsaved until `project save`. What a file is comes from what it says
  (`cosmoworkspace=`), not from its extension. If `<stem>.isp` already exists and its rack is this
  `.cmp`, that project opens instead (two `.isp` files writing one `.cmp` must not happen by
  accident); if it exists and is something else, the open is refused and names it.
  `project.opened` says which with `from=isp|cmp`. The file picker offers `.isp` and `.cmp`.
- **R-RACK-2 A colour edit from Interstellar IS an edit to the Cosmo project.** It enters Cosmo's
  history and is saved into the `.cmp`. Opening that `.cmp` in Cosmo afterwards shows it. There is
  no import, no export and no synchronisation step, because there is nothing to synchronise.
- **R-RACK-3 A video source is graded on a reference frame.** It appears in the rack as an image
  node whose pixels are one extracted frame; the frame is selectable and changing it alters no
  parameter. **Cosmo grows no concept of time** — the extraction happens on Interstellar's side of
  Cosmo's own decoder seam, so Cosmo needs no change at all.
  (**AMENDED 2026-10-02, user request:** the frame is chosen with a **fast-seek slider over the whole
  source** — dragging previews the graded frame live in the monitor without committing, releasing
  commits it — plus **frame steps** (one frame back / forward) for the exact frame. The preview
  is "for choosing the correct frame"; the thumbnail strip stays as the slider's track.)
- **R-RACK-4 Grouping is the blending mechanism.** A group's offsets stack onto every descendant;
  nesting is the user's way of saying "these shots share a look". A node carries a continuous
  **grade weight** (0..1) — a scalable `bypass` — which is Interstellar's, not Cosmo's.
  (**AMENDED 2026-10-05, user request "remove the weight slider in Grade":** the weight is no longer
  a bar on every rack row — it is the **Mix** of the node's Cosmo plugin in its image-processing
  stack (R-FX-5), where every plugin has an on/off and a mix. The address `<node>.weight` and its
  rendering are unchanged, so a project that set it renders the same.)
- **R-RACK-5 A variant is a duplicated rack node**, not a per-clip override. One shot needing two
  looks is two nodes on one file. A per-clip grade would put colour in two places (R-G-3).
  (**AMENDED 2026-10-02, user request "duplicate source — same source but a different blending,
  taking no space, treated as its own object":** a variant references the **same file** — nothing
  is copied — and the cut decodes that file through **one** decoder and cache however many variants
  use it (Cosmo keeps one reference still per node, its own). It is its own object everywhere: its
  own bind name, grade, weight, bypass and group, its own clips, its own row in the rack, the strip
  and the source bin. It is offered wherever a source is — the rack, the strip and the source bin's
  right-click menus, Edit › Duplicate as Variant, Ctrl+D — and is selected once made, so it is in
  view. A row says **shared file** when another node uses the same file. It starts at the top of
  the rack: Cosmo has no "move into a group" yet (D-8), so it is grouped like any node.)
- **R-RACK-6 Rack identity is Interstellar's.** A bind name (`gr1`, `s_day01`) — legal, unique,
  stable once assigned — plus the media path and reference-frame time. Cosmo names a node after its
  file or after what the user typed, and neither is addressable.
- **R-RACK-8 Select like Cosmo** (added 2026-10-02, user request): Shift-click selects a range,
  Ctrl-click toggles, in the rack tree and the filmstrip; **Group Selection** (Ctrl+G, the Edit menu,
  the right-click menu) groups it; a source no clip uses can be removed from the rack.
- **R-RACK-7 An offline source reads as missing, never as a stall**, and the project stays openable.

---

## R-VER — a timeline is a version — ✅ IMPLEMENTED (DR-VER-1..3, DR-FMT-1)

The headline of this specification, and the reason it is not the first one.

- **R-VER-1 A project holds many timelines; a timeline may declare a `base`.** `main` is the root. A
  derived timeline is *"my base, plus my changes"* — it stores a **delta**, never a copy.
- **R-VER-2 One inheritance model: inherit live, override to diverge, pin to stop, rebase to
  reconcile.** A version is *"my base, resolved live, with my deltas on top"* — and **colour and
  arrangement behave identically**, which is the whole reason the model is learnable. A regrade or a
  re-cut on the base reaches every open version the moment it lands, except where that version
  overrides, and an override always wins.
  (**AMENDED while writing [`docs/project-format.md`](docs/project-format.md) §3.2, 2026-10-01.**
  This first said colour inherits live while arrangement inherits by a delta *replayed on demand*,
  to protect the idea that a cut "must not change under the editor's hands". Writing the resolution
  rules showed that to be two models where one does: **a delta resolved live against its base IS
  inheritance**, and naming the same mechanism twice bought nothing but a second set of rules. The
  editorial worry is real and is answered by `cut=frozen` — now the same lever as `colour=pin`
  rather than a different one.)
- **R-VER-3 A version may PIN its base's colour and FREEZE its arrangement**, which is what a
  delivery needs: both stop inheriting, deliberately and visibly, through the same lever. A pinned
  version is read-only for colour, refused with the commit named — a pin that yields is not a pin.
- **R-VER-4 `rebase` reconciles and advances.** Because resolution is live, a version is already
  current — so rebase does the two things liveness cannot: **prune or report deltas whose target the
  base has deleted** (dangling), and **advance a pin or thaw a freeze** to the base's present state.
  It never discards a delta silently; a dangling one is named.
- **R-VER-5 Every version is renderable and selectable by name** (R-RENDER-1). `main` is not
  privileged except by being the default base.
- **R-VER-6 Versioning is per-timeline, not per-project.** A project is one body of footage with one
  rack; its versions are cuts of that footage. (**This replaces the first specification's
  project-level Nebula branching**, which put the version boundary around the colour authority and
  so made "rebase to get the base's colour" impossible to express.)

---

## R-TL — the timeline — ✅ IMPLEMENTED (DR-VER-1, DR-TL-4, DR-TL-6); every op reachable in the Cut tab (DR-UI-14)

- **R-TL-1 Node types: `track`, `clip`, `transition`, `marker`.** A track is `video | audio`. A clip
  references a **rack node** and carries its source range, timeline position, speed, geometry,
  opacity and blend.
- **R-TL-2 A clip carries no colour**, of any spelling. Such a field is a validation **error**, not
  an ignored key: ignoring it would silently discard a user's edit.
- **R-TL-3 The cut operations**, each a `Command`: add, trim, split, move, roll, slip, ripple delete,
  set speed, snap.
- **R-TL-4 A transition HOLDS the outgoing clip past its out-point** for its duration, reading its
  handles, with the two weights summing to 1. Two adjacent clips leave nothing to dissolve *from* —
  the first version shipped that and the picture went dark through every cut (D-6, carried forward
  as a requirement rather than relearned).
- **R-TL-5 Frames are the authority**; a cut that lands between frames is a bug.
- **R-TL-6 A clip can be copied and pasted** (added 2026-10-02, user request "all edit features"):
  `clip copy <clip>` keeps the clip's source range, speed, geometry, opacity and blend in the
  service; `clip paste [--at <t>] [--track <trk>]` places a new clip from it (default: the playhead,
  the copied clip's track) — so cut-then-paste works after the original is gone.

---

## R-VOL — video is a volume — ✅ IMPLEMENTED (DR-VOL-1..3; every timeline frame is read through it, DR-RENDER-2a)

- **R-VOL-1 A clip's source is a VOLUME — (x, y, t) — and the volume is lazy.** It is an interface,
  not storage: frames materialise on demand behind it. A 10-second 1080p clip is 6 GB in linear
  float and a 4K one is 24 GB, so a resident volume is not a thing that can exist.
- **R-VOL-2 The accessor is a WINDOW, never a point.** `window(t0, t1)` materialises a range and
  hands back a view; there is no `at(x, y, t)` scalar accessor. A per-pixel `t` lookup hides an
  unbounded decode behind an innocent call, which is lazy evaluation's classic trap.
- **R-VOL-3 A view is raw memory.** Resolved once per window, hoisted once per row, plain pointer
  arithmetic per pixel — the style `Sharpen` already uses, not the per-pixel virtual
  `PointProcessor` uses. At 2.07 M pixels a frame, a per-pixel virtual call is ~4 ms per stage per
  frame and ~670 ms/s of dispatch across seven stages: fine for one photo, fatal at 24 fps.
- **R-VOL-4 A processor declares its temporal footprint** — radius 0 (all seventeen of today's
  stages, unchanged), radius *k*, or whole-clip. The engine unions the chain's footprints and
  materialises one window, so **residency is bounded by the largest radius, not by the clip
  length**.
- **R-VOL-5 The volume is over SOURCE frames, ungraded.** Source frames because a 2× clip's timeline
  neighbours are two source frames apart, which is wrong for anything temporal; ungraded because a
  cached graded neighbour would make the answer depend on the grade and force every neighbour's
  parameters into the cache key.
- **R-VOL-6 A photo is the T=1 case**, so Cosmo is untouched and the shared engine is strengthened
  rather than threatened.
- **R-VOL-7 Residency is invisible.** Same `t`, same pixels, whatever the access order — a render
  stays a pure function of (project, timeline, range, spec), which is what every golden test rests
  on.

---

## R-FX — basic video effects — 🚧 IN PROGRESS (DR-FX-2, DR-FX-3, DR-RENDER-2; R-FX-5, R-FX-6 in progress)

- **R-FX-1 The seventeen Cosmo stages apply per frame**, unchanged, because they are radius 0.
  Exposure, contrast, tone regions, curve, white balance, vibrance, mixer, grade, dehaze, grain,
  texture, clarity, sharpen, noise reduction, crop, rotate, lens.
- **R-FX-2 v1 adds exactly three temporal effects**, chosen because each is inexpressible per frame
  and each proves a different part of R-VOL: **temporal denoise** (radius *k*, the quality lever
  that matters most on real footage), **frame blend / shutter** (radius *k*, proves windowing), and
  **freeze** (radius 0 with a remapped `t`, proves the time axis is addressable).
- **R-FX-3 Geometry and composite per clip**: position, scale, rotation, anchor, crop, opacity,
  blend mode, fit.
- **R-FX-5 Every rack node has an image-processing STACK of plugins** (added 2026-10-05, user
  request). Selecting a source or a group shows its stack: **Cosmo** is plugin one — the colour,
  always first, on/off = the node's bypass, Mix = its weight — and effects follow in order, each
  with its own **unique, stable id** (`ef_<n>`, kept for the effect's whole life and never
  renumbered, so a project under version control diffs as "this effect changed"), an on/off, a
  mix, and its parameters as
  addresses (`ef_3.radius`). Effects can be added, removed and reordered. A group's effects apply
  to every source under it, after the source's own (inner first, the way a group's grade stacks).
  An effect belongs to the rack like a grade does: the same in every version; a version that needs
  a different one duplicates the source (R-RACK-5), the rule law 2 already gives curves.
  (**AMENDED 2026-10-05, user request "the effect panel should be able to collapse an item":** the
  effect panel shows every effect of the node as a COLLAPSIBLE section — a header with its name, its
  on/off and a disclosure arrow, its parameters under it — the selected one open; opening and
  closing is eased and is presentation, never a command.)
- **R-FX-6 Blur, in kinds** (added 2026-10-05, user request): Gaussian, Box, Directional (motion:
  length + angle), Zoom (amount + centre) and Spin (angle + centre). Sizes are in SOURCE pixels and
  scale with the proxy, so a preview and a render blur alike.
- **R-FX-4 A clip's `geom.crop` and a source's `xform.crop` are different things.** The source's is
  its framing — one per source, part of the look. The clip's is a reframe of the graded result, per
  shot. They sit on opposite sides of the colour stage, which is why they are not one address.

---

## R-ANIM — keyframes — ✅ IMPLEMENTED (added 2026-10-05, user request; DR-ANIM-1 the curves, DR-ANIM-2 the key lane, DR-ANIM-3 shapes, DR-ANIM-4 the graph and the lane's size, DR-ANIM-5 the properties under the clip's track, DR-ANIM-6 marking and the two modes, DR-ANIM-7 Grade's marks and the ANIMATION section; R-ANIM-3/4 amended and R-ANIM-6..8 added the same day; R-ANIM-3/4/8 amended again 2026-10-07; R-ANIM-3/5 amended a third time, R-ANIM-9/10 added and R-ANIM-3/4/8 amended for the ANIMATION section 2026-10-07)

- **R-ANIM-1 Every numeric parameter can be animated**: a colour key of a rack node, an effect's
  parameter, a clip's opacity and geometry. An animation is a curve of keyframes stored with its
  own unique id against the NODE's id (rename-safe) and the key. A rack node's and an effect's
  curves run in SOURCE time — the footage's own clock, shared by every clip of it; a clip's run on
  the CLIP's own footage clock (its in-point plus the offset times its speed, as Premiere and Resolve
  key a clip), so moving a clip moves its animation and trimming or splitting it leaves every key on
  the frame it was set on.
- **R-ANIM-2 Interpolation is a spline you can shape**: each keyframe is linear, bezier or hold;
  a bezier keyframe has an incoming and an outgoing SPEED (units per second) and INFLUENCE (% of
  the segment) — After Effects' model, so "ease in 33 %" means what an editor expects. Presets:
  Linear, Ease, Ease In, Ease Out, Hold.
- **R-ANIM-3 Setting an animated parameter keys it**: once a parameter has a curve, a `set` (a
  slider) writes a keyframe at the current time instead of the static value. A diamond beside each
  parameter adds or removes a keyframe at the current time.
  (**AMENDED 2026-10-05, user request "the animation for a property should only happen in the
  timeline, not Grade":** animation is AUTHORED in the timeline only. Grade sets a still look and
  shows no diamond and no curve; its sliders edit an animated value where Grade stands (the
  reference frame), which is editing, not animating. The diamonds live in the Cut tab's key lane,
  beside every property of the selected clip — its own (opacity, geometry), its source's colour keys
  and its source's effects — and key at the PLAYHEAD, on the clip's footage clock. A source's colour
  and effect curves stay the source's (R-ANIM-1, law 1): the lane shows them under the clip, keys
  under the frames they key, so every clip of that source shows the same curve.)
  (**AMENDED 2026-10-07, user request "animation for a property should be in Cut so it sits with the
  timeline":** the properties sit IN the timeline, as rows directly under the selected clip's track,
  not in a lane at the bottom of the timeline. A ▸ on that track's header opens it (the ruler's ◇
  still does). The tracks below move down to make room. Each row is a lane of the timeline: its
  keyframes sit as diamonds on the clip's span under the frames they key, where a key can be dragged
  in time, double-clicked into being, or right-clicked for its menu. When another clip is chosen, the
  open rows travel to its track.)
  (**AMENDED 2026-10-07 again, user request "the UX is not friendly — only properties marked animated
  should show in the timeline, not all of them":** a row exists only for a property that is ANIMATED.
  The rest are not listed (the CLIP/GRADE/EFFECTS sections of every property are gone).
  - A property is marked animated from "Animate…", the first line under the track. It offers only what
    is not animated yet: the clip's own properties at once, then Grade's panels (Light, Colour,
    Presence, Detail, Curves & Wheels, Crop) and each effect as a second step, so no list outgrows a
    640-px window. Choosing one keys it at the playhead, and its row eases in with its curve open.
  - A row's menu "Remove Animation" clears its curve (`key clear`), and the row eases out. A curve that
    loses its last key goes the same way.
  - While nothing is animated, the track opens to Animate… and one line saying what it is for.)
  (**AMENDED 2026-10-07 a third time, user request "fixed: the value set at Grade is the initial value,
  so changing it in Grade doesn't affect the animated value; offset: the value set at Grade is the
  base value, so changing it affects all":** this contradicted the 2026-10-05 reading that Grade's
  sliders "edit an animated value where Grade stands". Now a `set` (a Grade slider) writes the
  parameter's OWN value and never a key, animated or not, and Grade's sliders show that own value.
  What the own value does is the curve's mode (R-ANIM-10). Keys are written only by `key …` in the
  timeline. A curve that loses its last key stays MARKED, with no keys, and what it showed stays as
  the parameter's own value. Only Remove Animation (`key clear`) unmarks it.)
  (**AMENDED 2026-10-07, with R-ANIM-9:** the rows under the selected clip's track gave way to the
  timeline's ANIMATION section below all the tracks, one lane per marked property of the timeline.
  Grade carries a MARK beside each parameter again: it marks a parameter to animate and does not key
  it.)
- **R-ANIM-4 A graph editor**: every animated parameter of the selection can be shown as its value
  curve over time, keyframes dragged in time and value, bezier handles dragged to shape speed and
  influence, and a right-click on a keyframe types the incoming / outgoing speed and influence or
  picks a preset. The graph runs on the same time axis the reference-frame slider uses (source
  time) for rack nodes and effects, and inside the clip for a clip.
  (**AMENDED 2026-10-05, with R-ANIM-3:** the graph lives in the timeline's key lane only, under the
  selected clip, for every animated property of it — the Grade deck has no curves face.)
  (**AMENDED 2026-10-07, with R-ANIM-3:** a property's curve opens INLINE, in a band under its row,
  when the row is chosen. Choosing that row again closes it, and Ctrl/Shift adds curves to the same
  band.)
  (**AMENDED 2026-10-07 again, with R-ANIM-9:** the band opens under the property's lane in the
  ANIMATION section. It is plotted over the clip of its object under the playhead, else the chosen
  clip, else the first.)
- **R-ANIM-6 Shapes animate too** (added 2026-10-05, user request; ✅ DR-ANIM-3): a tone curve, a colour wheel
  (hue, saturation, luminance — hue takes the short way round) and the crop are keyed like numbers;
  between two keys a curve's points are interpolated point by point (resampled when their counts
  differ). A shape key is still the rack's (law 2): a version cannot carry its own.
- **R-ANIM-7 The graph edits like an editor's** (added 2026-10-05, user request; ✅ DR-ANIM-4): several curves at
  once (each normalised to its own range, the selected one in front), box-select of keys across
  them, moving a selection together, and copy/paste of keys to the playhead or another property.
- **R-ANIM-8 The key lane is usable at 1024×640** (added 2026-10-05, user request; ✅ DR-ANIM-4): its height is
  dragged at its top edge (remembered), its property list scrolls, and it never hides the tracks
  completely.
  (**AMENDED 2026-10-07, with R-ANIM-3:** the rows sit under the clip's track, so their height is
  dragged at their BOTTOM edge (remembered). They never take more than leaves the clip's track
  showing above them. Opening scrolls the timeline so the track and its properties are in view.)
  (**AMENDED 2026-10-07 again, with R-ANIM-9:** the ANIMATION section sits below the tracks, so it is
  dragged at its TOP edge (remembered). It never takes more than leaves one track showing above it.
  Its header folds it, and its lanes scroll inside it.)
- **R-ANIM-5 Animation is the rack's, like colour** (law 2): a curve is not a scalar, so a derived
  version cannot carry its own — it inherits the base's curves live, and a scalar `#tlgrade` delta
  still adds on top of the animated value.
  (**AMENDED 2026-10-07, with R-ANIM-3/10:** the delta is measured against the parameter's OWN value,
  which is what Grade's slider shows, not against the animated value at the reference frame. A slider
  dragged on a version stays where it was dragged. The delta still adds on top of the animated value.)
- **R-ANIM-9 A property is marked to animate in Grade, and the timeline lists what is marked** (added
  2026-10-07, user request "user can mark which property in the Grade tab will be animated and it will
  show directly in the timeline in a separate section: Animation; all animate-marked properties show
  there with the automation's name made of property name, object name and group name"):
  - each Grade parameter (and each effect's) has a mark. Marking it (`key mark <address>`) makes it
    animated in the default mode (R-ANIM-10) and lists it in the timeline;
  - the timeline's ANIMATION section sits below all its tracks. It holds one lane per marked
    property, named "<property> · <object> · <group>" with its mode beside. The group is where Grade
    shows it: a Basic/Detail section (Tone, Colour, Presence, Effects, Sharpening, Noise Reduction,
    Lens), or the Curve, Mixer, Wheels or Xform tab. For an effect's parameter it is the effect's
    name, and for a clip's own property it is "Clip". (The panel names first offered — Light, Detail,
    Curves & Wheels, Crop — are not what Grade shows, so Grade's own words were used.);
  - a source's curve shows under EVERY clip of it in the timeline, each key under the frame it keys;
  - it replaces the rows under the selected clip's track (R-ANIM-3's second amendment);
  - unmarking is Remove Animation (`key clear`).
  — ✅ DR-ANIM-6 (`key mark`), DR-ANIM-7 (Grade's marks, the section).
- **R-ANIM-10 Two modes: fixed or offset** (added 2026-10-07, user request "there will be 2 modes
  for an animated property, fixed or offset"; ✅ DR-ANIM-6):
  - **fixed**: the keys ARE the value. The value Grade sets is where the curve starts: marking fixed
    keys it at the current time, and changing it in Grade afterwards does not change the animated
    value.
  - **offset**: the keys are ADDED to the value Grade sets (the base), clamped to the parameter's
    range, so changing the base moves the whole animation. A key's value is ± the parameter's span.
  - **default**: a new mark is an offset with no keys (a zero offset), so marking changes nothing on
    screen (the user's choice). `key add` on an unmarked parameter marks it the same way.
  - **switching**: `key mode <address> fixed|offset` turns the keys against the base, so the picture
    does not move.
  - **fixed only**: a shape (a tone curve, a wheel, the crop) and a clip's own property (opacity,
    geometry, speed). Those have no Grade value to offset, and a speed's stored value is its ramp's
    average (R-EDT-3).
  - **tracking**: a track is a path, so a curve the tracker starts is fixed. On an offset centre,
    each key is the path less the base.
  - **in files**: the `.isp` writes `mode=offset` on an `#anim` only when it is one, so every
    earlier file reads as fixed. A pin's curves keep their mode.

---

## R-PLAY — smooth preview — ✅ IMPLEMENTED (added 2026-10-05, user request "playback directly is a disaster"; DR-PLAY-1..3)

- **R-PLAY-1 A preview cache of GRADED frames** — (**AMENDED 2026-10-05, the same day, after
  measuring:** the request suggested pre-encoded H.264 *proxies* of the sources. Measured on this
  machine with `interstellar_play_bench`: decoding a frame costs 4 ms (1080p) and 11 ms (4K), the
  grade 170–220 ms at a 1600-px preview. A source proxy would speed up the 4 ms. So the pre-encoded
  H.264 is of the frames that are expensive to make — the GRADED preview.) The current timeline can
  be cached in the background as H.264 at the preview size, and playback reads a frame from the
  cache — at decode speed — whenever that frame has not changed since it was cached (each frame is
  checked by its plan key, so an edit invalidates only the frames it touches). A cache never
  reaches a render or an export.
- **R-PLAY-2 Playback reads ahead**: while playing, the frames after the playhead are decoded and
  graded on workers into a small ring, and the monitor shows the frame due NOW — dropping, never
  stalling, when the machine falls behind. The playing picture is graded at the size the machine keeps up
  with — stepped down (1280 → 960 → 640) when the read-ahead falls behind, up when it has headroom,
  said on the monitor's caption — and the paused frame is graded at the full preview size. Play
  pre-rolls (at most half a second) so the first frames are ready.
- **R-PLAY-3 Hardware video, as a setting**: Engine Settings gains **Hardware video** (off / on):
  the preview cache (R-PLAY-1) and H.264/H.265 renders encode on the GPU's video unit (VA-API) when it
  is on and one is present, falling back to software with a note when it is not — never failing a
  render because a device is missing. A render may override the setting (`--encoder`); ProRes, DNxHR
  and PNG have no hardware encoder and are refused one. (Wording follows R-PLAY-1's amendment: the
  request's "proxies" are the graded preview cache.)

---

## R-AUD — the audio project format — ✅ IMPLEMENTED (schema + placement: DR-AUD-1; the mix in renders: DR-AUD-2; heard, drawn, metered: DR-AUD-3)

Designed now, for Solaris to adopt whole. Interstellar implements the subset it needs; the schema
reserves the rest so adopting it is not a migration.

- **R-AUD-1 One schema, two apps**, specified in [`../../docs/audio-format.md`](../../docs/audio-format.md)
  at suite level rather than inside this app — a format two apps read is not one app's property.
- **R-AUD-2 Node types:** `atrack` (`audio | instrument | bus`), `aclip` (sample: `src`/`in`/`out`/
  `at`/`gain`/`fade`; note: `at`/`length` + `note` children), `note`, `arack` (an ordered processor
  chain), `aeffect`, `aauto` (a parameter curve), `asend`. Interstellar implements `atrack
  kind=audio`, `aclip` sample form, `gain`, `fade` and the master sum; the rest **parse, round-trip
  and are preserved** so a Solaris project opens here without loss.
  (**AMENDED (D-19), 2026-11-17:** "preserved" is about Solaris nodes *inside an `.isp`*. A `.slp`
  itself is **not** an `.isp` and is no longer opened as one: `project open song.slp` used to
  succeed, show nothing of the song, and a `project save` then rewrote the song in Interstellar's
  node order with five video header keys added, a write into another app's file that no
  requirement governed. It is now refused, by what the file says (`app = solaris`), and the file is
  left byte-identical. Placing, editing and saving a song is **R-SONG**: a hosted `SolarisService`,
  as the rack hosts Cosmo; edits are Solaris commands; saved to the song's own file.)
- **R-AUD-3 Time is shared with video and stated per project.** Seconds on a frame boundary in
  Interstellar; Solaris adds `bpm`/`sig` and beats, and the schema carries both without either app
  guessing.
- **R-AUD-4 Audio is referenced, never embedded** — `res:<hash>` plus a path hint, relinkable,
  offline-flagged rather than fatal.
- **R-AUD-5 Interstellar does not mix, record or process audio.** It places clips, stages gain and
  sums to a master so a cut can be watched and delivered with its bed. Sound design is Solaris's,
  and the format is the seam between them.
  (**AMENDED 2026-10-05, user request "no sound" in the film review:** it MIXES — clip gain and
  fades, track gain, mute and solo summed to a stereo master — and plays it, draws it, meters it and
  delivers it (R-AUD-6..9). It still does not record, and processing beyond gain and fades
  (EQ, dynamics, plugins) stays Solaris's.)
- **R-AUD-6 Playback is heard, in sync** (added 2026-10-05): the master plays through the host's
  audio device while the timeline plays; the audio clock drives the picture when it plays, and a
  scrub plays a short grain. — ✅ (DR-AUD-3; PulseAudio/PipeWire in the GTK host). Without a sound
  server, or with nothing to hear, playback is picture only on the wall clock, as before.
- **R-AUD-7 Waveforms** on audio clips (added 2026-10-05): peak envelopes computed once per file and
  kept beside the project. — ✅ (DR-AUD-3; `<stem>.peaks/`, 100 peaks a second, linear in
  amplitude).
- **R-AUD-8 Meters** (added 2026-10-05): the master's peak and RMS per channel while playing, with a
  held peak and a clip indicator. — ✅ (DR-AUD-3; in the transport, −48…0 dB, what is heard rather
  than what was last mixed).
- **R-AUD-9 Renders carry the mix** (added 2026-10-05): every video render muxes the master (AAC for
  H.264/H.265, 24-bit PCM for ProRes/DNxHR), sample-accurate to the picture. — ✅ (DR-AUD-2). Said:
  a timeline with nothing sounding renders picture only; a PNG sequence carries no sound (no `.wav`
  beside it yet); varispeed sound follows the clip's speed in pitch, as tape does; buses, sends and
  instruments of the suite schema sum straight to the master; a mono file sounds at its own level in
  both channels.

---

## R-SONG — a Solaris song as a whole DAW project inside Interstellar, edited and saved where it lives — ✅ IMPLEMENTED (DR-SONG-1, DR-SONG-2, DR-SONG-3; the live GTK window not yet looked at)

The founder (2026-11-18): *"interstellar shall be able to import solaris project and select
arrangement plus version as an audio track and can edit directly + save directly"*. Built as the
2026-11-17 plan said (PROGRESS, R-SONG): the song is a **hosted `SolarisService`**, as the rack is a
hosted `CosmoService` (R-RACK-1) — never a second serializer of `.slp` (D-19 stands: `project open
x.slp` is still refused; a song is placed, not opened as an Interstellar project).

**AMENDED (the founder, 2026-11-18, on the first build):** *"it not import as a wave, it should be
import as entire daw project, like a mini solaris inside interstellar"*. The first build placed the
song as Solaris's render of it, made in the background and played as a wave — the project was there
but nothing showed it, and an edit was heard only after a re-render. What replaces it: the clip plays
the song **live through Solaris's engine** (R-SONG-2 below, rewritten), the song is **edited in
Solaris's own window inside Interstellar** (R-SONG-7, new), and the clip **shows the song's lanes**
(R-SONG-8, new). `wait song.rendered`, the `song.rendered` event, `songs[].rendering` and
`clips[].songWaiting` are gone with the render they described.

- **R-SONG-1 Import.** `song import <file.slp> [--version <v>] [--section <marker>] [--track <atrk>]
  [--at <t>] [--gain <dB>] [--fade <s>]` places the song as one audio clip — a **song clip** — on an
  audio track (a new `#atrack` named after the song when `--track` is not given). The clip names the
  song (`src`, the `.slp`), its **version** (`version=`, absent = `main`) and its **arrangement**
  section (`section=`, a marker's name; absent = the whole song). Its length is the section's, or the
  song's to its last clip's end; the tail the song rings on with past its end is there to drag the
  clip's end into. "Arrangement" means the song's sections — Solaris's markers, each running to its
  section's end (Solaris R-ARR-1).
- **R-SONG-2 The sound is Solaris's, played live.** (**AMENDED 2026-11-18**, above: was "what the
  hosted service's `render` makes, captured in memory, rendered off the window's thread".) The clip
  plays the song through **Solaris's own engine**, block by block as Interstellar reads it — the
  playback, a scrub grain, a delivery render — compiled by Solaris from the song **as it stands**
  (what `render --version` compiles, Solaris R-HOST-1) for that version and section. No render, no
  file, no wave in between: an edit is heard from the next block read; nothing waits. Read in any block
  size, the samples are the ones `solaris-cc render --bits 32f` writes for the same song, version and
  range at the song's rate; a project at another rate hears them resampled. A version or section that
  cannot be compiled any more (deleted in Solaris) leaves the clip silent and hatched, said once
  (`song.failed`) with Solaris's reason.
- **R-SONG-3 Select.** `set <aclip>.version=<name|main>` and `set <aclip>.section=<marker|"">` change
  what a song clip plays — refused, naming what the song has, when it lacks it; a version that does
  not stand as a song is refused with Solaris's reason. `song open <file.slp>` hosts a song without
  placing it, so a front end can offer its versions and sections first. The model's `songs[]` lists
  every hosted song: path, name, dirty, versions, sections (with seconds).
- **R-SONG-4 Edit directly.** `song run <song> <solaris line>` runs one Solaris command line on the
  hosted song: Solaris's grammar, its refusals, one step of the song's own history (`song run <song>
  undo`). `<song>` is the song's file, its name, or one of its clips. A save of the same file from a
  Solaris window lands here too: the hosted song watches its file as a Solaris window does (Solaris
  R-COLLAB-1). The lines that would swap the song for another (`project open|new|close`), write it
  somewhere else (`project save <path>`), write a file (`render`, `export` — Interstellar plays the
  song; it delivers it with the picture) or leave the app (`quit`) are refused, each saying why.
- **R-SONG-5 Save directly.** `song save <song>` — and `song run <song> project save`, Solaris's own
  save, so its window's Ctrl+S works — writes the `.slp` through Solaris's `project save`: the user's
  file, in place. `project save` writes every edited song with the `.isp`. An edited song makes the
  project unsaved (the dot, the title's `*`, the close prompt — R-UI-21b/c), because closing without
  saving would lose that edit.
- **R-SONG-6 The window's ways in.** File ▸ Import Song… picks a `.slp` and places its whole song on
  `main` at the playhead. A song clip's context menu chooses its version and its section (the current
  ones marked), saves the song when it is edited, opens it on the Song page (Edit Song, R-SONG-7), and
  opens it in the Solaris app itself (Open in Solaris) — whose save comes back through R-SONG-4's watch.
- **R-SONG-7 The Song page — Solaris inside Interstellar** (added 2026-11-18). Edit has a fourth tab,
  **Song** (key 4, View ▸ Song), after Deliver so 1–3 keep their keys. It shows a hosted song as the
  whole DAW project in **Solaris's own window** — its song bar and transport, its browser, its lanes,
  its mixer, its devices, its piano roll, its menus and keymap — the real Solaris front end, linked not
  copied, below Interstellar's top bar and covering the monitor. Double-clicking a song clip, or Edit
  Song on its menu, opens its song there; with no song shown it opens the first the project hosts; with
  none it says how to import one, and offers to. Every intent of that window goes out as
  `song run <song> <line>` — Solaris's grammar, one step of the song's history, what an agent could
  have sent (Law 4). Inside the page's frame the pointer, the wheel and the keys are the window's (a
  press that begins there stays its until released); Interstellar's top bar stays Interstellar's.
  Solaris's Home is the way back to Cut. The song's transport plays the song alone (Interstellar's
  rests while the page opens) and stops when the page is left. Each app keeps its accent: Solaris's
  orange inside the frame, Interstellar's teal outside it.
- **R-SONG-8 The clip shows the project** (added 2026-11-18). A song clip draws the song's lanes —
  each lane a row, each of its clips a block, over the span the clip plays — instead of a waveform.
  When an edit moves them, the new picture cross-fades over the old (never a cut). The model carries
  them (`clips[].songLanes`).
- **R-SONG-9 One time, Cut's and the song's** (added 2026-11-18, the founder: *"at least sync the time
  on cut and time on song"*). Cut keeps time with one song clip — the one its song was opened from on
  the Song page, `song follow <aclip>`, else the current timeline's first song clip. Through that clip
  (its place, its in point, its section), Cut's playhead and the song's time bar are one time: moving
  either moves the other, at once (a click, a scrub, `playhead`, Cut's own playback; the song's window,
  `song run <song> transport seek`), and while the song plays on the Song page Cut's playhead — and its
  monitor — travel with it. Moving the time bar is not an edit of the song.
- **R-SONG-10 Cut on the song's beat** (added 2026-11-18, the founder: *"can change time on cut to
  match the beat of the song"*). The followed song's bars and beats are Cut's grid, over the span its
  clip plays, through the song's tempo map: drawn through the lanes and numbered by bar on the ruler,
  and snap points for every drag on Cut (a clip moved, trimmed, rolled; a source dropped), as clip
  edges, markers and the playhead are. A command names a beat too: `playhead next-beat | prev-beat |
  next-bar | prev-bar | @<bar>[.<beat>]`, and `--at @<bar>[.<beat>]` for `clip add | split | move`
  (`@9.3` = bar 9, beat 3 of the song). The model carries the grid (`songGrid`). A grid that changes
  (a tempo edit, the clip moved) cross-fades. A timeline with no song has no grid, and the beat forms
  say so.

---

## R-RENDER — delivery — ✅ IMPLEMENTED (DR-RENDER-1, -2a, -5, -6; the mix muxed: DR-AUD-2)

- **R-RENDER-1 A render names its TIMELINE.** `render --timeline social-30s --out …`. There is no
  implicit "current" timeline in a render, because a delivery that depended on which tab was open
  would be a delivery nobody can reproduce.
- **R-RENDER-2 A render is a pure function** of (project, timeline, range, output spec). No
  wall-clock, no unseeded randomness; grain seeded from (source, frame).
- **R-RENDER-3 Real codecs at the host**: H.264/MP4 and ProRes/MOV, plus a **PNG/PPM sequence**,
  which is kept deliberately because it is the only output a golden test can compare byte for byte.
  (**AMENDED 2026-10-02:** plus **H.265/HEVC** in MP4/MKV and **DNxHR** in MOV — R-RENDER-6.)
- **R-RENDER-4 A render runs a frame at a time and yields**, so it is cancellable and does not block
  a window.
- **R-RENDER-5 A still exported from Interstellar and the same frame exported from Cosmo are
  byte-identical.** The cheapest possible proof that R-RACK-2 actually holds.
  (**AMENDED 2026-10-05:** for a node with no effects after Cosmo and no animated parameter —
  Cosmo has neither, so a frame that uses them cannot equal a Cosmo still; the identity still binds
  everything else, and the test keeps proving it.)
- **R-RENDER-6 Deliver states the whole output spec** (added 2026-10-02, user request "Deliver needs
  detail options for render"). Every choice is a flag of `render`, shown in Deliver and named in the
  queue row: **codec** (H.264, H.265, ProRes Proxy/LT/422/HQ/4444, DNxHR LB/SQ/HQ/HQX/444, PNG
  sequence), **resolution** (the project's, or a fraction of it — never larger, never another
  aspect: a render does not upscale or reframe in v1), **frame rate** (the project's, or a standard
  rate, the NTSC ones as exact fractions; the timeline is SAMPLED at the output rate, so a render
  stays a pure function, R-RENDER-2), **quality** (a constant-quality level for H.264/H.265;
  the profile is the quality for ProRes/DNxHR), **encoder speed**, **bit depth** where the codec
  offers a choice (H.265 8/10), and **range** (the whole timeline, or an in/out set from the
  playhead). A combination the encoder cannot make is refused, naming why, before anything is
  queued. Audio is not muxed (R-AUD-5) and Deliver says so rather than leaving it to be discovered.
  Every video file is BT.709, video range, and tagged so (D-9).

---

## R-SVC / R-API — the service and its document — ✅ IMPLEMENTED (DR-SVC-1..4, DR-API-1) — rung 4

- **R-SVC-1** `InterstellarService`: `dispatch(Command)` / `pump(nowMs)` / `model()` / an `Event`
  sink. The GUI has no privileged path.
- **R-SVC-2 One way in, one way out, one codec.** A tagged `Command` with a generated text form; an
  `AppModel` of plain data plus an `Event` stream. `formatEvent()` output **is** the log line.
- **R-SVC-3 An unknown input is REJECTED, naming it**, with the nearest candidates. A command that
  accepts a key it does not understand and reports success is worse than one that crashes.
- **R-SVC-4 A web face: Interstellar is an Arstro Remote app over NTWB.** *(Added 2026-10-26: "Update
  Interstellar and Solaris to supported app of ntwb".)* `interstellar-cc ntwb serve | install |
  uninstall | api` (Solaris's R-SVC-7 and cosmo's R-NTWB are the pattern): `install` writes the
  manifest, the API description and the web UI where Arstro Remote lists apps; `serve` is THE service
  with the CLI's host, on the bridge. The service is the model, every page its own view (MVVM,
  NTWB-11): a page draws `state print --json` (state `model`), follows the playhead and the meters
  (state `transport`) and the events, and sends the same command lines the window and the CLI send —
  nothing a browser can do that `interstellar-cc` cannot. What the monitor shows is the PAGE's tab
  (Cut: the timeline at the playhead; Grade: the target's reference frame), so a page asks for its
  own picture (`frame`) and gets it alone, as a JPEG. `wait` and `quit` are refused with the reason;
  sessions are separate projects (`single: false`). The page's tokens are generated from `app/Theme.h`,
  its reactive core and faces are cosmo's, copied beside it (borrowed, not forked); it works at 360 px.
  **The web face is THE SAME APP as the window** *(amended 2026-10-26: "have to make it like cosmo, port
  full UI of solaris and interstellar to web")*: every screen, panel, menu, dialog and control of
  `app/` — Home, Loading, the Edit screen's top bar, monitor, transport and the Grade / Cut / Deliver
  pages with every widget in them — is ported widget by widget, as cosmo's web face ports its App
  (cosmo R-NTWB-5): the same logical-px geometry under a per-page UI scale, the generated tokens, the
  window's faces, every visible change eased (R-G-1), and every control sending the command line the
  native widget sends. What the window gets through `AppHooks` beyond the model (thumbnails, audio
  peaks, stills, a source's picture) the page asks the adapter for, for itself alone; the board's
  files are browsed through the adapter where the window opens a native picker. A page smaller than
  the window's minimum is scaled down to fit (a phone sees the whole app).
- **R-API-1 The API document is GENERATED, COMMITTED and DRIFT-TESTED.** `interstellar-cc api
  [--json]` prints every command with its grammar and argument hints, every event with its fields,
  every `AppModel` field, and the whole parameter address space with units, ranges and owners —
  from the same tables the parser and the registry use. `docs/api.json` and `docs/API.md` are
  committed, and **a test regenerates and diffs them**.
  **This is rung 4 of `arstro.rule` §5's ladder and no app in the suite has reached it.** The first
  version generated the document and never committed it, which is the half that does not count: a
  document an agent cannot read without building the app is a document an agent will not read.
- **R-API-2 An agent drives the app through the document.** Discover via `api --json`, reach via one
  `Command`, observe via an `AppModel` field or an `Event`, assert via a stable dump or `eval`.
- **R-MCP-1 An agent's client drives it over the Model Context Protocol** (**Added 2026-10-30**; the
  user: *"apply mcp for solaris, interstellar and cosmo"*). `interstellar-cc mcp` serves the service on
  stdio as `interstellar_api` / `interstellar_run` / `interstellar_state` (core/Mcp's text-service
  tools: the same `dispatchText` + `pumpUntilIdle` an argv line takes) and `interstellar_frame` (a
  graded frame as a PNG — the grammar's own `export-still`, the current timeline unless named). A
  front end, holding no behaviour; an undeclared argument is refused by name.

---

## R-UI — the two screens — ✅ IMPLEMENTED (DR-UI-1..18, DR-UI-3c, DR-UI-11a/b; the family standard R-UI-21 = DR-UI-7, DR-UI-18; gap: drag-to-regroup, needs a Cosmo move — D-8)

- **R-UI-1 Home.** Recent projects as cards, newest first, with name, footage count and size; new,
  open, and a settings dialog. Cosmo's `HomeScreen` rhythm — this is the surface where "exactly the
  same design as cosmo" is most visible and least excusable to get wrong.
- **R-UI-2 The accent is teal, and it is the ONLY forked token.** `primary = #159387`.
  (**AMENDED (founder, 2026-11-17):** *"interstellar is teal"*. Purple-pink went to Arstro itself —
  it is the colour of the Arstro mark (`arstro.rule.brand`) — and Interstellar's logo, Warp, is teal
  to blue. `#159387` is that teal at cosmo blue's LUMINANCE (0.228): white text on it reads at
  3.8:1. It is the exact value Solaris measured for its own accent on 2026-10-08, reused because the
  measurement is the argument. The derivation below is the accent's HISTORY, kept because it says why
  hue alone is not enough; the value in force is `#159387`.) It was purple-pink, `primary = #CF5AED`,
  derived by taking cosmo's `#4F7EF7` into HSL (H 222°, S 91%, L 64%), rotating the hue to **288°**
  and easing saturation to 80% — so it carries the *same perceptual weight* and every alpha token
  built on it (`ring`, `primaryAlpha`, the 22% highlight wash) keeps working untouched. Everything
  else — background, card, foreground, muted, border, destructive, success, radii, fonts, the
  spacing ladder, the type ramp — is **aliased from cosmo, not copied**.
- **R-UI-3 Edit is three tabs over one monitor:** **Grade** (rack tree + Cosmo's own parameter
  panels), **Cut** (timeline + version switcher), **Deliver** (render queue + output spec). The
  monitor never leaves and never reloads on a tab change — a frame that looks different in two tabs
  is a defect.
  (**AMENDED 2026-10-02, user request "in Grade, remove the play/time bar — it is not necessary in
  grading":** Grade has **no transport**; its monitor shows the **Grade target's reference frame,
  graded** — the frame being graded, as in Cosmo — and takes the transport's room. Cut and Deliver
  show the current timeline at the playhead with the transport. The monitor is still one widget that
  never moves or reloads its layout; what changed is that Grade's subject is a source, not the cut.)
  (**AMENDED (R-SONG-7), 2026-11-18, the founder: "like a mini solaris inside interstellar":** a fourth
  tab, **Song**, after Deliver, shows a hosted song in Solaris's own window and covers the monitor —
  a song's window needs the room, and the song has its own transport. The monitor is still never moved
  or reloaded by it; it is under the page, as it is under any modal.)
- **R-UI-4 The version switcher is chrome, not a panel.** Which version you are editing is as
  present as which project you are in, and switching it is one click from anywhere in Edit.
- **R-UI-5 Cosmo's widgets are reused as libraries**: `SliderRow`, `ParamPanel`, `MixerPanel`,
  `CurvePanel`, `GradePanel`, `XformPanel`, `HistogramWidget`, `Filmstrip`, `SegmentedControl`,
  `PillButton`, `IconButton`, `ConfirmDialog`. A copied widget is a divergence with a delay fuse.
  (**AMENDED 2026-10-05:** the histogram became one mode of the SCOPES panel (R-UI-15), which draws
  it to fill the scope body — cosmo's `HistogramWidget` has a fixed plot height. It is the same
  data in the same channel colours; nothing of cosmo's was copied.)
- **R-UI-6 Every state is drawn and shot**, empty and loading included, at two window sizes, and
  mid-transition as well as at rest.

- **R-UI-7 Cosmo's menu bar, in Interstellar's words** (added 2026-10-01, user request "file, edit,
  setting, workspace like cosmo"). Cosmo's `MenuStrip` after the wordmark: **File** (Home, Open,
  Save, Save As, Add Footage, Export Still, Render), **Edit** (Undo, Redo, Copy Grade, Paste Grade
  to Selected / to All, Group, Ungroup, Duplicate as Variant — cosmo's Develop + History),
  **Settings** (Engine Settings), **Workspace** (Grade / Cut / Deliver, Reset Workspace — the
  view, never data), **Preset** (Save, Import, and Apply for every preset in the library). Cosmo's
  accelerators: Ctrl+Z, Ctrl+Y / Ctrl+Shift+Z, Ctrl+S, Ctrl+Shift+S, Ctrl+O, Ctrl+C / Ctrl+V. Every
  item is a command line or a host picker — the menus add no behaviour of their own (R-G-4).
  (**AMENDED 2026-11-17, UI audit:** (1) Undo and Redo say WHAT they will undo — "Undo clip move
  shotA", from the model's `undoLabel` / `redoLabel` — and are drawn disabled, and do nothing, while
  `canUndo` / `canRedo` is false; they were always enabled and unlabelled. (2) File gains **New
  Project…** (the host's picker, then `project new <path>`, behind the unsaved-edits dialog like
  Home), which only Home had. (3) Reset Workspace no longer changes the tab — R-UI-19d.)
  (**AMENDED (the family standard, cosmo R-FAMILY-0a/b/f, 2026-11-17):** the three apps answered
  "where is Settings" three ways; the family's one answer replaces this menu bar's order and words.
  The menus are **File · Edit · Preset · Colour · View**. The Settings menu is gone: Engine Settings
  is **File ▸ Settings…** (Ctrl+,), and the autosave interval (R-DLV-5) sits under it in File.
  Workspace is renamed **View** and is last; its items are unchanged. File's "Render…" is
  **Export…** (it still opens the Deliver tab, whose button stays "Render"). A shortcut is shown in
  the row's right-aligned column, never padded into the label; groups are divided by separators;
  an item that cannot act now is DISABLED — Undo / Redo with nothing to undo (labelled plainly
  "Undo" / "Redo"; "Nothing to Undo" is retired), Paste Grade with nothing copied, Copy / Paste /
  Ungroup / Duplicate with no fitting Grade target, Mark In / Mark Out / Clear In / Out / Insert /
  Overwrite on the Grade tab (which has no playhead, R-UI-3 amended), Export Captions with none,
  Relink Media with nothing offline. Because a disabled row must not have a live key, the keys I,
  O, comma and period do nothing on the Grade tab. Redo shows Ctrl+Shift+Z (Ctrl+Y still works).
  New accelerators: Ctrl+N (New Project…) and Ctrl+, (Settings…), on Home as well as in Edit. Menu
  items are Title Case and every ellipsis is U+2026. While a menu is open the keyboard is the
  menu's: arrows, Home / End, Enter, Escape (cosmo R-FAMILY-1). Interstellar has no agent panel, so
  View has no Show Agent item yet.)
- **R-UI-9 Cosmo's right-click menu on rack items** (added 2026-10-02, user request) — rack rows and
  filmstrip cells: Add Footage, Group / Group Selection, Ungroup, Enable/Disable Filter, Rename
  (inline, cosmo's morph), Duplicate as Variant, Copy Grade, Paste Grade (to Selection), Remove from
  Rack. Right-clicking outside the selection selects that node first; inside it, the selection
  stays — cosmo's rule. The grade-weight bar names itself on hover ("weight 80%").
- **R-UI-11 Capture the frame** (added 2026-10-02, user request). A capture button beside the
  transport's "next" button opens a menu — **Copy Frame** (the system clipboard) and **Save Frame…**
  (a PNG) — of the frame the monitor shows, at full resolution. Grade has no transport (R-UI-3), so
  there the same button sits on the monitor's caption: the request asked for it "on the playback
  bar" and also for that bar to leave Grade; this keeps both. The save is a command (`capture`).
- **R-UI-12 Browse groups like Cosmo** (added 2026-10-02, user request "grouping feels weird"). Grouped
  items go INSIDE their group: the rack tree collapses a group (a chevron opens and closes it,
  eased); the SOURCES strip shows the OPEN group's contents; double-clicking a group (chip or row)
  opens it; Cosmo's breadcrumb above the strip names the path and a click on a name goes back up.
- **R-UI-13 Zoom the monitor like Cosmo** (added 2026-10-02, user request "zoom in using Ctrl +
  scroll like cosmo"). Cosmo's R-ZOOM, on the monitor: Ctrl + wheel zooms about the pointer
  (wheel up = in), 1×–8×; drag pans while zoomed, clamped so the picture covers the monitor;
  double-click (or View › Reset Workspace) returns to fit. The zoom EASES (cosmo's R-ZOOM-5,
  which cosmo itself has not built), a chip names the magnification while zoomed, and the monitor
  asks for a frame sharp enough for the magnification — within Engine Settings' preview cap, which
  still bounds the monitor (R-SET-3; raise Preview quality for full detail). Plain wheel over the
  monitor does nothing, as in Cosmo; Ctrl + wheel over the timeline keeps zooming time.
- **R-UI-14 Cut like an editor** (added 2026-10-02, user request "drag and drop source to timeline
  and all edit features"). Every R-TL-3 operation is reachable in the Cut tab, each a command line:
  **drag a source** from the source bin onto a lane (`clip add` — the whole source, snapped like a
  move; onto an empty timeline it first adds a video track); move and trim (as built); **roll**
  (Alt-drag the cut between two touching clips); **slip** (Alt-drag a clip's body); split at the
  playhead (S); delete and **ripple delete** (Delete / Shift+Delete); **speed**; a **dissolve** into
  the next touching clip; a **marker** at the playhead (M); **add a track**; **copy / cut / paste**
  a clip (Ctrl+C / Ctrl+X / Ctrl+V, R-TL-6). A right-click on a clip offers all of them. A
  modifier-drag says what it will do while it is held.
- **R-UI-15 Scopes, like Resolve's** (added 2026-10-05, user request "data visual graphs for
  checking the quality — clipping, bit depth"). Beside the monitor in Grade: **Histogram**,
  **Waveform** (luma), **Parade** (R G B), **Vectorscope** (with skin-tone line), computed from the
  frame the monitor shows. Each says what is wrong in words: the share of pixels CLIPPED at black
  and white per channel, and the **levels used** — how many of the 256 code values occur — so
  banding from a crushed or 8-bit-starved range is visible as a number, not only as gaps. A
  **clip warning** overlay on the monitor marks clipped pixels.
  (**AMENDED 2026-10-05, user request "the waveform should have a colour-split option":** the
  waveform has a **Luma | RGB** switch; RGB overlays the three channels' waveforms in one plot, each
  in its channel colour, additive — white where they agree, a colour where one channel runs away.)
- **R-UI-16 At the smallest window every control is still reachable** (added 2026-11-17, UI audit at
  1440×900, 1024×640 and 918×560: at 1024×640 Grade showed three sliders and at 918×560 none; Deliver's
  Render button was below the fold at both). A column gives way before its controls do
  (`arstro.rule.design` R4, R6):
  - **(a) Grade's right column.** The scopes take a share of the column — about 28 % of its height,
    never under 84 px, never over the 168 px they have in a tall window. When the column cannot show
    the IMAGE PROCESSING list and still leave room for the sliders, the list folds to its selected
    row; a count beside "+ Add" opens it again, and choosing a row folds it. Every page of Cosmo's
    tabs scrolls, Xform included. At 918×560 a slider is on screen and the last one can be reached.
  - **(b) Deliver's right column.** The OUTPUT block — burn-ins, the path, Render and the summary —
    is pinned to the bottom of the column and never scrolls away; only the spec above it scrolls.
  - **(c) The transport.** When the bar is short the level meter gives way first, then the
    duration; the scrubber never shrinks to nothing.
  Each of these changes is eased (R-G: nothing snaps).
- **R-UI-17 Closing the window never loses work silently, and the window says what it holds** (added
  2026-11-17, UI audit: the window's close button quit at once with unsaved edits, and the window
  title was the constant "Interstellar" while the top bar drops the project name under ~1100 px).
  - **(a)** Closing the window with unsaved edits raises the SAME dialog the Home path raises
    (R-UI-7's File › Home: Cancel / Don't save / Save). Cancel keeps the window. Don't save closes
    the project and the window. Save saves, and closes the window only if the save succeeded — a
    refused save keeps the window and says why. With nothing unsaved the window closes at once.
  - **(b)** The window's title is `<project> — Interstellar`, with a `*` before the name while there
    are unsaved edits, and plain `Interstellar` with no project open. (A window title is the window
    manager's text: it is replaced, not eased — the one visible change the app does not draw.)
  The decision and the title text are the app's (`App::requestQuit`, `App::windowTitle`), so a test
  reaches them without a window; the host only asks and obeys.
- **R-UI-18 A pinned colour and a frozen cut are states you can see, with the way out beside them**
  (added 2026-11-17, UI audit: neither Grade nor the timeline read `colourPinned` / `cutFrozen`; a
  pinned version looked fully editable and the user learned otherwise from a 2.6 s refusal). R-VER-3
  says both stop inheriting "deliberately and visibly"; this is the visibly.
  - **(a) Colour pinned.** While the version being edited is pinned, Cosmo's pages in Grade's right
    column are under the same scrim-and-pill a bypassed node gets (R-BYPASS-4's look): the pill reads
    `COLOUR PINNED @<commit> · Unpin`, the pages take no input (the tab bar still switches, so a
    pinned grade can be read), and the pill is the button — `timeline unpin <version>`. Bypassed AND
    pinned shows both pills, one under the other.
  - **(b) Cut frozen.** While the version being edited is frozen, a strip between the ruler and the
    tracks reads `CUT FROZEN · no longer follows <base>` with a `Thaw` button — `timeline thaw
    <version>`. **The tracks stay editable**: a frozen cut is the version's own copy of the
    arrangement, which is exactly what R-VER-3 means by freezing — only a PIN is read-only. (The
    audit asked for the timeline's input to be disabled; that would have refused edits the service
    accepts, so the strip says what the state is and does not lock anything.)
  Scrim, pill and strip ease in and out; the tracks give way to the strip through its live height.
- **R-UI-19 The Cut deck reads at a glance** (added 2026-11-17, UI audit of the timeline):
  - **(a)** The ANIMATION section starts FOLDED while nothing is animated (its header alone, not
    ~55 px of empty lane), opens by itself when the first curve is marked, and folds again when the
    last one goes; the header's fold button overrides either until the next such change.
    (R-ANIM-9 does not say which way the section starts; it was built open — DR-ANIM-7 — and
    that as-built entry is rewritten. Remembering the user's fold across sessions needs a
    settings key beside `keyLaneHeight`, which is the service's to add — not built; the fold is
    presentation state for now.)
  - **(b)** A ruler label means one thing. A whole second is always `m:ss` (or `h:mm:ss`); a tick
    between seconds, shown when zoomed in, is its frame offset `+NNf`. The same text never means
    six seconds at one zoom and frame six at another.
  - **(c)** A transition's bowtie does not cover the incoming clip's name: the label starts after
    the transition's right edge.
  - **(d)** Zoom: a **fit** button beside − and +, and the readout is the DURATION the lanes show
    ("12.4 s", "1:05"), not pixels per second. View › Reset Workspace fits the timeline and the
    monitor and **stays on the tab you are in** (it changed the tab to Grade; R-UI-7 amended).
- **R-UI-20 An empty state says which empty it is** (added 2026-11-17, UI audit; `arstro.rule.design`
  §7). With no footage in the rack the monitor says so and what to do ("no footage yet — add some
  to the rack"), not "no clip at the playhead", which is true only when there IS footage and the
  playhead is in a gap. The Grade deck's SOURCES strip and STILLS strip each say why they are empty
  and how to fill them. Home's empty line names what its button does (a project is created, then
  footage is added), not "open some footage".
  (**AMENDED (the family standard, R-UI-21d/f, 2026-11-17):** with NO footage the project says so
  once, in the monitor — a sentence, a hint and the Add footage… button — and the rack, the source
  bin and the SOURCES strip stay quiet instead of each repeating it. The other empties are
  unchanged and are now sentences: "Nothing selected." with its hint, "No clip at the playhead.",
  the STILLS strip's own line.)
- **R-UI-21 One family, one behaviour** (added 2026-11-17, the family standard: cosmo R-FAMILY-0,
  `arstro.rule.design` §2.7 — Cosmo, Interstellar and Solaris answer these the same way, built from
  the same shared pieces in `apps/cosmo/widgets`). The menus are R-UI-7 (amended). The rest:
  - **(a) One toast.** What the app says in passing is the family's `Toast`: top-centre under the
    top bar, held 3200 ms, fading in while it slides down and out while it slides up; a second one
    cross-fades. A refused command is an **error** toast carrying the service's own sentence, with
    no "Refused:" before it; a note that something finished is an **info** toast. It is the App's,
    drawn over whichever screen is showing — so a refusal on Home or Loading is seen (D-15).
    (**AMENDS** the refused-command chip of R-G-4 / ui-brief §3: a pill at the monitor's bottom,
    red-bordered, 2600 ms, visible in Edit only.)
  - **(b) The unsaved-changes dialog** is `Save changes to "<name>"?`, a body that says what is
    lost, and **Cancel · Don't save · Save**; the destructive button is outlined beside a primary
    one and filled when it is the only action (`DestructiveStyle::Auto`). It is the same dialog for
    Home, New Project and closing the window (R-UI-17a).
  - **(c) Unsaved is a foreground dot** after the project name (`DirtyDot`, radius 3, eased) — not
    the accent, which means selection. The save icon that lights and the window title
    `*Name — Interstellar` (R-UI-17b) stay.
  - **(d) An empty project says so once**, in the main stage: one sentence with a capital and a
    full stop, one hint line, one filled primary button, "Add footage…". The rack, the source bin
    and the deck do not repeat it (**AMENDS R-UI-20**, which had the monitor, the rack and the
    SOURCES strip each say it).
  - **(e) An accent underline switches a page.** The deck's Sources · Stills · Nodes switch is an
    underline that travels, in sentence case — not tracked capitals with a tinted word.
  - **(f) Home.** The version shown comes from the build (`INTERSTELLAR_VERSION`, said once in the
    app's CMake), and Home with no projects is one sentence and one filled button.
  - **(g) Words.** Menu items Title Case; buttons and sentences sentence case; an ellipsis is
    U+2026 in everything the user reads.
- **R-UI-8 Screen scale, eased** — cosmo's R-SCALE: the shell draws at 75–200 %, the scale ZOOMS
  (260 ms) with the layout re-derived from the drawn scale every frame, input maps through it, and
  the window minimum follows the target scale.

---

## R-EDIT — Cosmo's editing conveniences — ✅ IMPLEMENTED (DR-EDIT-1..3)

- **R-EDIT-1 One undo history across the rack and the project.** A grade, a version override, a
  cut, a version change — undone and redone in order. A slider drag is one step. A change to the
  rack's node set (add, group, ungroup, duplicate, import) is not undoable and starts a fresh
  history — exactly as in Cosmo, whose history is per node. Undo writes colour back THROUGH Cosmo.
- **R-EDIT-2 Copy and paste a grade** between rack nodes (cosmo's Copy Settings / Paste to Selected
  / Paste to All Images). Root timeline only — on a version a paste would be a second copy of
  colour; there the addresses are the tool.
- **R-EDIT-3 Presets are Cosmo's `.apf`**: save a node's grade to the library, import an `.apf`,
  apply one to a source (Cosmo applies presets to an image, not a group).

## R-SET — engine settings — ✅ IMPLEMENTED (DR-SET-1..3, DR-PLAY-3)

- **R-SET-1 Cosmo's Engine Settings dialog, reused**: Screen scale, Preview quality, CPU threads,
  CPU limit, GPU acceleration (cosmo's Input row is hidden — Interstellar has no touch shell). Each
  chip is a `settings set` line; the service validates, applies and **persists** them.
- **R-SET-2 One CPU limit for the whole app.** The share of cores is one budget: the hosted Cosmo's
  decode pool and the engine threads Interstellar's own frame path runs on both come from it.
- **R-SET-3 Preview quality caps the monitor**, never a render or an export, and never upscales.
- **R-SET-4 Hardware video and Preview cache** (added 2026-10-05) — R-PLAY-3's and R-PLAY-1's switches,
  persisted like the others; rows Interstellar adds after cosmo's (cosmo's own dialog is unchanged).
  DR-PLAY-1, DR-PLAY-3.

---

## R-COLOR — colour science — ✅ IMPLEMENTED (added 2026-10-05, user request "implement all the features you suggest")

- **R-COLOR-1 Deliveries keep more than 8 bits.** A render decodes, grades, composites and encodes
  at 16 bits per channel, so a 10-bit ProRes, DNxHR or H.265 carries 10 bits of picture; the monitor
  and the preview cache may stay 8-bit. — ✅ (DR-COLOR-1). Stays 8-bit, said: a layer with a
  temporal effect (its frames come from the 8-bit volume; widened before the composite), a PNG
  sequence and a still export (8-bit PNG), an 8-bit codec (H.264, H.265 8-bit, DNxHR LB/SQ/HQ).
- **R-COLOR-2 Input transforms per source**: a source says what it is — Rec.709, sRGB, linear, ARRI
  LogC3/LogC4, Sony S-Log3 (S-Gamut3.Cine), Panasonic V-Log, Canon Log 3, RED Log3G10 (RWG),
  Blackmagic Film Gen 5 — and is converted to the working space before Cosmo grades it. — ✅
  (DR-COLOR-2). It is the media's interpretation (`<bind>.input`, saved on the `#rackobj`), never a
  grade: Cosmo still owns every colour value (law 1). A log curve reads the file as video-range
  YCbCr, as cameras write it.
- **R-COLOR-3 A working space**: Rec.709 (display-referred, the default and Cosmo's own) or ACEScct
  (scene-referred), chosen per project. — ✅ (DR-COLOR-2; `colour working`, the Colour menu). In
  ACEScct Cosmo grades ACEScct values as its encoded input, and the monitor shows the Rec.709 output.
  The tone map from scene to display is this program's (one function, stated in DR-COLOR-2), not
  ACES's RRT — OpenColorIO is not available on this build machine.
- **R-COLOR-4 Output transforms, HDR included**: Rec.709 (2.4), sRGB, P3-D65, Rec.2100 PQ and
  Rec.2100 HLG, chosen per render; an HDR render is 10-bit H.265 (or ProRes) tagged with its
  primaries, transfer and mastering metadata. — ✅ (DR-COLOR-3). AMENDED (2026-10-05, while building
  it): "Rec.709" is two outputs — `rec709`, the graded code values as the monitor showed them
  (today's renders, unchanged), and `rec709-2.4`, display light re-encoded with a pure 2.4 power for
  a BT.1886 master — because the family's monitor convention is sRGB-encoded and silently re-encoding
  every existing render would change it. Said, not hidden: PQ's MaxCLL/MaxFALL are written as 0
  ("unknown" — one pass cannot know them); ProRes HDR carries its Rec.2100 tags but no mastering box
  (FFmpeg 4.4's MOV muxer cannot write one) — the H.265 render carries it in the bitstream; an HDR
  render is encoded in software (the mastering SEI is libx265's).
- **R-COLOR-5 LUTs in**: a `.cube` (1D or 3D) as an input LUT on a source and as an effect in the
  image-processing stack. — ✅ (DR-COLOR-4). The input LUT follows the input transform; a file that
  does not read is refused, naming the line; an edited file on disk is read again.
- **R-COLOR-6 LUTs out**: the colour of a source's grade baked to a 33-point `.cube` (the spatial
  stages — clarity, sharpening, noise reduction, grain, lens — cannot live in a LUT and are left
  out, said in the file's header). — ✅ (DR-COLOR-4). Also left out and said: texture, dehaze, crop
  and rotation, masks; the colour mixer's neighbourhood spread is taken as 0. A LUT cannot hold a
  hard clip inside one lattice cell: measured on testsrc2, mean error 0.32 code values, 99.9 % within
  3, worst 27 where the grade drives a saturated colour into a clip in two channels (23 at 65 points).

## R-GPU — the grade on the GPU — ✅ IMPLEMENTED (added 2026-10-05; DR-GPU-1: every Cosmo stage on the GPU, masks finished on the CPU)

- **R-GPU-1 With Use GPU on, the grade runs on Cosmo's GPU backend** (OpenGL compute) for previews,
  playback, the preview cache and renders, falling back to the CPU when the backend declines a job;
  its output matches the CPU reference within a stated tolerance, measured by a test.

## R-XCH — interchange — ✅ IMPLEMENTED (added 2026-10-05; DR-XCH-1)

- **R-XCH-1 EDL** (CMX 3600) export and import of a timeline's video cut, with source reel names and
  record/source timecodes. — ✅ One video track per EDL (`--track`), drop-frame at 29.97/59.94,
  dissolves and M2 speed; FROM/TO clip comments as OTIO and Resolve write them.
- **R-XCH-2 FCPXML** (1.9) export and import — what Final Cut Pro, Premiere and Resolve read. — ✅
  Spine offsets count from the sequence's `tcStart` (Apple's model; OTIO's fcpx adapter ignores
  `tcStart` and so reads a 01:00:00:00 timeline with an hour of gap in front — said). Titles,
  generators and compound clips are not read in v1.
- **R-XCH-3 OpenTimelineIO** (`.otio`) export and import. — ✅ Verified against OpenTimelineIO
  0.18.1's own readers (cmx_3600, fcpx_xml, otio_json) and its writers.
- **R-XCH-4 AAF**: no AAF library exists on this platform's build; until one is chosen, AAF is
  reached through OTIO's converters outside the app, and the app says so. — ✅ (said: `interchange
  export --format aaf` refuses, naming `otioconvert` and the otio-aaf-adapter).
- **R-XCH-5 Source timecode and reel names** are read from the media (container/stream timecode,
  reel tags), shown, and used by every interchange format. — ✅ (the clip inspector's Reel and
  Source TC rows; `rack[].timecode`/`reel`).

## R-MEDIA — media management — ✅ DONE (added 2026-10-05; 1 ✅ DR-MEDIA-1, 2 ✅ DR-MEDIA-2, 3 ✅ DR-MEDIA-3)

- **R-MEDIA-1 Camera RAW**: CinemaDNG sequences through LibRaw. ARRIRAW, R3D and BRAW need their
  vendors' SDKs, which are licensed per user and not in this build: a decoder seam takes them when
  installed, and the app names the missing SDK instead of failing silently. — ✅ (DR-MEDIA-1). A CinemaDNG
  clip is added as its folder (or as `name_%06d.dng`), developed at 16 bits with the camera's white
  balance and colour matrix to Rec.709 and one exposure for the whole clip; its rate and timecode
  come from its tags (24 fps and none without them, said). A vendor RAW is refused at `rack add`
  naming its SDK — and a project that already names one shows it offline with that reason. RAW plays
  at the speed LibRaw develops a frame; a proxy (R-MEDIA-2) is the way to smooth playback (said).
- **R-MEDIA-2 Proxies, offline/online**: a proxy (ProRes Proxy or H.264 at a chosen size) is made
  per source; a project switch picks proxies or originals for the monitor; renders always use
  originals. — ✅ (DR-MEDIA-2). "The monitor" is everything that shows a picture to work by: playback,
  the preview cache, Grade, the source viewer, capture; export-still is a deliverable and decodes
  originals like a render. A proxy carries the original's code values, so its colour is the
  original's; it is referenced only once complete, and proxies sit outside undo, as renders do.
- **R-MEDIA-3 Relink**: offline media listed in one place, relinked one by one or by searching a
  folder for matching names. — ✅ (DR-MEDIA-3). The grade, this session's unsaved colour edits and
  every clip stay. A relink reloads the rack, so it is refused — saying why and what to do — if the
  rack's groups or names changed since its last save (Cosmo cannot save while a source is offline,
  D-2). Opened in Cosmo alone, a relinked source still names its old path (Cosmo cannot rename a slot;
  said).

## R-CLR — colourist tools — ✅ DONE (added 2026-10-05; 1 ✅ DR-CLR-1, 2 ✅ DR-CLR-1/DR-CLR-2, 3 ✅ DR-CLR-4, 4–5 ✅ DR-CLR-3)

- **R-CLR-1 Qualifiers**: an HSL key (hue, saturation, luminance ranges with softness) that limits a
  node's grade to what it selects, with a matte view. — ✅ (DR-CLR-1). A qualifier is a plugin in the node's stack
  (`qualifier.hsl`) that grades nothing: it keys where the node's grade reaches, read from the node's
  input; on a group it limits the group's own contribution. Colour stays Cosmo's. The matte view is
  Grade's monitor (`view matte`, Shift+H); a matted layer grades at source size (said).
- **R-CLR-2 Windows and tracking**: a node's circle/rectangle window can be tracked — its position
  follows a feature through the shot (forward and backward from the playhead), the track stored as
  keyframes (R-ANIM). — ✅ windows (DR-CLR-1): `window.shape`, a circle or a rectangle, feathered,
  inverted, animatable by keys like any plugin parameter; tracking (DR-CLR-2): from the playhead's
  frame of the source, forward or back, a window's centre keyed on every frame. A window on a group is
  not tracked (a group has no one source to follow, said); the patch is re-taken each frame, so a slow
  change of appearance is followed and a sudden one can drift (said).
- **R-CLR-3 A node graph**: the rack's serial structure (a group's grade over its members') shown as
  nodes and links, with serial and parallel nodes added and wired there; Cosmo stays the colour
  authority — a node is a Cosmo grade. — ✅ (DR-CLR-4). Serial nodes are groups (a new group around a node, made by
  Cosmo); a parallel node is a variant of a source grading its input beside it, its difference from the
  input added by its mix (Resolve's parallel mixer — a new one is empty, so adding it changes nothing).
  The graph shows one source's chain (the Grade target's, a parallel node's source, a group's first
  source); a group's parallel nodes and a layer mixer are not offered (said).
- **R-CLR-4 A stills gallery**: grab the monitor's graded frame with its grade; apply a still's
  grade to another source. — ✅ (DR-CLR-3). A still's grade is the node's own as the open version folds it, a
  snapshot beside the project (never an authority); applying it writes through Cosmo like Paste
  Grade, on the root timeline (a version stores overrides). Stills sit outside undo, as references.
- **R-CLR-5 Split-screen wipe**: the monitor compares the current frame with a still or another
  version, split horizontally or vertically, the split dragged. — ✅ (DR-CLR-3). Monitor only: renders, export-still and a still's
  own grab never wipe. Against another version, Cut compares that version's frame at the same time;
  Grade compares the same source as the other version grades it.

## R-EDT — editing — ✅ DONE (added 2026-10-05; 1–2 ✅ DR-EDT-1, 3 ✅ DR-EDT-2, 4 ✅ DR-EDT-3, 5 ✅ DR-EDT-4)

- **R-EDT-1 Three-point editing**: a source viewer with its own In/Out, timeline In/Out, and Insert
  (ripples) or Overwrite to the target track. — ✅ (DR-EDT-1). One monitor: in Cut the viewer shows
  the source (double-click it in the bin; Escape returns), scrubbed and stepped — it does not play
  on its own (said). Insert ripples every track and every placed sound, so sync holds.
- **R-EDT-2 J/K/L shuttle**: L plays forward, J backward, repeated presses speed up (1×, 2×, 4×), K
  pauses; K+J/L steps a frame. — ✅ (DR-EDT-1). Sound is heard at 1× forward only (said).
- **R-EDT-3 Speed ramps**: a clip's speed is animatable (R-ANIM); the source frame is the integral
  of the speed curve, so a ramp is continuous. — ✅ (DR-EDT-2). The speed is keyed on the clip's
  FOOTAGE clock like its other curves (v at source time s, so no circularity); the clip lasts ∫ ds/v,
  its stored speed the average that makes that length. With a ramp, a key's place in the key lane is
  its source frame's share of the clip, not its timeline instant (said).
- **R-EDT-4 Nested sequences**: a timeline used as a clip in another timeline. — ✅ (DR-EDT-3). The
  clip shows the nested timeline LIVE — an edit inside it reaches every timeline that places it — and
  trims, moves, speeds, fades and transforms like footage; its sound joins the outer mix through the
  clip's window. A timeline may never end up inside itself: placing one is refused when it is the
  timeline, a version of it, or contains either at any depth (a version inherits the clip). A
  timeline that another one places cannot be deleted from under its clip. Interchange export does not
  carry a nested clip — it says how many it left out (export the nested timeline on its own). A ramped
  nested clip's sound plays at the ramp's average speed (said).
- **R-EDT-5 Multicam**: sources synced by timecode (or by their in-points) form a multicam clip whose
  angle is switched at the playhead, each switch a cut. — ✅ (DR-EDT-4). A multicam is a timeline (a
  nested sequence, R-EDT-4) with one video track per source — the angles, in the order given — lined
  up by timecode or by in-points, carrying ONE source's sound (chosen; it does not follow the angle,
  said). Its clip shows one angle; switching at the playhead cuts the clip there (at its first frame
  it changes the whole clip). Switched from the monitor's angle bar in Cut or Alt+1…9 — while paused
  or playing; the bar names each angle by its source, without per-angle pictures (said).

## R-DLV — delivery and safety — ✅ (added 2026-10-05; 5–6 DR-DLV-1, 3 DR-DLV-2, 2 DR-DLV-3, 1 DR-DLV-4, 4 DR-DLV-5)

- **R-DLV-1 Captions**: SRT import, shown on the monitor, burned in or carried as a subtitle track
  (MP4 mov_text, MKV SRT) or written as a sidecar `.srt`. — ✅ (DR-DLV-4). A caption is a timeline node
  (a version inherits and overrides it by delta). The monitor shows the one under the playhead
  (View › Show Captions). A render carries them only when asked: burned in, as a track (MOV takes
  mov_text too) and/or as an .srt, in the render's own seconds and cut to its range. A stream shows one
  cue at a time, so overlapping cues are joined or shortened. SRT styling (italics, positions) is not
  kept. The Cut timeline has no caption lane yet: captions are edited by address (`cue3.text=…`) or by
  importing again.
- **R-DLV-2 Burn-ins**: timecode, clip name, source name and free text, positioned, on a render.
  — ✅ (DR-DLV-3). Record timecode starts at 01:00:00:00, and source timecode is the media's own. They
  are drawn over the finished frame (never graded), at graphics white in an HDR render (BT.2408), on
  renders only. They belong to one render, so a preset never holds them. A build that cannot draw text
  refuses them, and says why.
- **R-DLV-3 Render presets**: a render's whole spec saved by name and applied in one step; a few
  built in (YouTube 1080p, ProRes HQ master, Review H.264). — ✅ (DR-DLV-2). Saved beside the engine settings,
  so every project has them; a preset's size is a frame to fit in at the project's aspect (a 1080p
  preset on a 4:3 project is 1440×1080), never above the project; a flag given beside it wins.
- **R-DLV-4 DCP and IMF**: a DCP (JPEG 2000 XYZ in MXF with CPL, PKL and ASSETMAP) and an IMF App 2E
  package. Neither can be validated here (no cinema server, no DCP/IMF validator in this build) — the
  app says so on every package it writes. — ✅ (DR-DLV-5).
  - DCP: SMPTE; the picture is DCI X'Y'Z' 12-bit, fitted inside a 2K/4K Flat/Scope/Full container and
    never enlarged; 24/25/30/48 fps at 2K, 24 at 4K; the master on L/R of 5.1; a reel lasts at least a
    second.
  - IMF: App 2E 2020 at the project's size and colour, the master as stereo.
  - Captions are burned in only. Timed-text track files are not built.
  - The IMF picture's JPEG 2000 is ISO 15444-1, not an IMF profile: OpenJPEG 2.4 here cannot write one,
    and the package's note says so.
  - Checked during development (not in this build) with asdcplib, ClairMeta and Netflix Photon: they
    parse the DCP, the DCP passes, and the IMF passes but for that profile.
- **R-DLV-5 Autosave**: the project is saved beside itself every minute while it has unsaved changes.
  — ✅ (DR-DLV-1). "Saved beside itself" is the .isp and every rack node's grade (Cosmo's .cmp can only
  be saved over itself, and not at all while a source is offline, D-2); the interval is a setting
  (60 s; 0 = off). A save or a deliberate close removes it.
- **R-DLV-6 Crash recovery**: opening a project whose autosave is newer than its file offers the
  autosave. — ✅ (DR-DLV-1). Recovering leaves the project unsaved, so keeping it is a save; the undo
  history starts there.

---

## R-TEST — evidence — 🚧 IN PROGRESS (round trip, colour round trip, version table and Cosmo-equality are live; a golden timeline frame is not)

- **R-TEST-1** Every suite registers with the root `ctest`. A suite that cannot report red is not
  evidence — both suites undefine `NDEBUG` before `<cassert>` (cosmo's D-43, which bit this repo
  again on `gene_tests`' first run).
- **R-TEST-2 Pick the lowest level that proves it**, and prefer a measured assertion to an argued
  one. L2 — the real service, headless, with a fake decoder — is usually right.
- **R-TEST-3 The new behaviour needs a test that fails without the fix.** Checked, not assumed.
- **R-TEST-4 Four load-bearing suites:** the `.isp` round-trip fixed point; the **colour round trip
  through a real `.cmp`** (R-RACK-2's gate); the version/rebase table; and the golden frame.


## R-BRAND — The logo and its animations — ✅ IMPLEMENTED (DR-BRAND-1)

Founder, 2026-11-17: *"fix the color, logo and animation in those actual application every section."*

- **R-BRAND-1 The logo is Warp** — a white ship (a play button) with three teal-to-blue light streaks
  (three clips) behind it — drawn by cosmo's `BrandMark` module, compiled here, never copied. Cosmo's
  R-BRAND is the requirement for the drawing and the three animations; this section only places them.
- **R-BRAND-2 On Home**, above the wordmark; it shows up once, then rests.
- **R-BRAND-3 The opening splash** (cosmo R-SPLASH-6, R-SPLASH-7): cosmo's splash in Interstellar's
  brand — the logo shows up, flies, disappears, and then the window appears. Skipped when launched
  with a project path or with `INTERSTELLAR_NO_SPLASH` set. It costs about 2.0 s of launch.
- **R-BRAND-4 The web face's icon** (`web/icon.svg`) is the same logo.
