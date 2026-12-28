# Camera — requirements (intent tier)

The system app for pictures: photo, video and raw, with a gallery. Normative: *shall / must / may not*. Ids are
stable, never renumbered, never reused. What the code does today is in
[`docs/requirements.md`](docs/requirements.md) (`DR-CAM-n`). The ledger is
[`../../docs/PROGRESS.md`](../../docs/PROGRESS.md) (item S2.3).

Serves **R-SYNOS-5** with its MagicYUV amendment, R-SYNOS-7 and R-SYNOS-9. The look, the words and the motion are the
Camera of [`../../docs/synos/design.html`](../../docs/synos/design.html). Everything it does is done by `synos-video`
(`../../video`, R-VIDEO-1…22); what that service can do is in its [API document](../../video/docs/API.md).

## R-CAM — 2026-12-28

- **R-CAM-1** The app is a **front end only**. What it shows is what the service reports. What it changes is one of the
  service's command lines, the same one a person or an agent types. It writes no media, opens no device and
  decides no limit.
- **R-CAM-2** It never chooses a camera by itself: the source is the service's, and changes only by a tap on its name.
- **R-CAM-3** **The live picture** is the largest thing on the screen, whole, in its own proportions: letterboxed, never
  stretched or cropped. The service's frame is drawn as it is: the app does no work of its own on a
  pixel, and copies a frame once, when there is a new one.
- **R-CAM-4** The source runs only while the picture is looked at. In the gallery, or behind another app, Camera does not
  keep it open.
- **R-CAM-5** Three modes: **Photo, Video, Raw**, and one large button that does the mode's work. A mode cannot be changed
  while a take is recorded.
- **R-CAM-6** **Nobody can miss that it records:** a red frame around the picture, the time of the take and its timecode, the
  button red. This also when somebody else started it. Room left on the disk and lost frames are always in sight.
- **R-CAM-7** **While a take is recorded the app asks the shell for nothing that could interrupt**: no dialog, no toast, no
  notification. What must be said is said in the app's own page. What needs a question is not offered.
- **R-CAM-8** The side panel has **Settings** (source, format, coding, lossless copy, sound, slate, timecode, disk), **Look**
  (LUT with `.cube` files, exposure, contrast, saturation, temperature, tint, "recording too") and **Monitor** (frame
  guides, safe areas, grid, zebras, false colour, peaking, histogram, waveform, sound level).
  A choice the source or the machine does not have is not offered, or is dimmed with the reason.
- **R-CAM-9** The Look page says in words that **a raw and its lossless copy are never altered**.
- **R-CAM-10** A control shows the service's value. After a touch it shows what was asked, until the service answers; refused,
  it goes back.
- **R-CAM-11** **A refusal or a fault is shown in the service's own words, whole**, never shortened and never reworded.
- **R-CAM-12** **The gallery** lists the takes, newest first, each with its versions, their sizes and which was compared with the
  raw ("checked"); a running job with what it does and how far it is; a job that failed with why, which attempt,
  and a way to run it again.
- **R-CAM-13** Per take: rename, note, good mark, check, convert, export, remove. **Removing always asks first**, names what
  goes, and never adds the service's `--force` by itself.
- **R-CAM-14** Slate (scene, shot, take number) is set before a take; a marker is one tap while recording.
- **R-CAM-15** The service not running gives a calm page that says so, and the page fills by itself when it appears.
- **R-CAM-16** Nothing the app asks for may hold a frame. A gallery nobody touches and where nothing changes draws nothing.
- **R-CAM-17** Everything the page shows and does is testable without a window: a model that takes the service's lines and
  gives the page, and takes a touch and gives the command line. Where each control stands can be read from
  outside, so a test touches a control and not a coordinate.
- **R-CAM-18** Every change on the page is a motion (`arstro.rule.animation`). All of it fits and can be reached at
  1280×800, 1024×600 and 800×480; the button that stops a take never scrolls away.

## Open

- **R-CAM-19** *(open)* **Focus loupe** (design: a magnifying glass at 3×). It needs a full-resolution part of the picture from
  the service (R-VIDEO gap, REC-14).
- **R-CAM-20** *(open)* **Playing a take** in the gallery. The service has no decode path to the preview.
- **R-CAM-21** *(open)* Choosing a `.cube` file or an export folder by touch waits for the Files app; until then the path is typed.
- **R-CAM-22** *(open)* Remembering the app's own monitoring choices (guides, histogram) between starts.

## R-CAM-23 — The picture takes the whole screen — 📝 PROPOSED (2026-12-28), nothing built

- **R-CAM-23** The founder: *"propose me a full screen camera app design"*. Three options are
  proposed as one working page, `apps/synos/docs/synos/camera-full.html` (A Glass, B Cine, C Thumb):
  the picture covers the screen, never stretched (fill = scaled evenly until covered; whole frame =
  scaled evenly until all of it shows), and the controls float on it; one tap on the picture hides
  them all but the record button and the recording marks. Nothing new is asked of `synos-video`.
  **AMENDED (the founder, 2026-12-28: "remember this is small display only about 5 to 7 inch"):** the
  proposal is drawn for 800×480 (5-inch) and 1024×600 (7-inch) only, nothing to press is under
  56 px (about 7.5 mm there), and the page can show the panel at about its real size.
  **Not in force until the founder chooses**: the option, fill or whole frame as the default, and
  whether it replaces today's layout (R-CAM-1…18 stay as built until then).
