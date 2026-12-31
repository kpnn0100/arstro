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
  **AMENDED (R-CAM-23, 2026-12-28)** The picture covers the whole screen, so "whole, letterboxed, never cropped" is now one
  of two ways to see it (R-CAM-24). What stays: one scale for both directions, never stretched, no work on a pixel.
- **R-CAM-4** The source runs only while the picture is looked at. In the gallery, or behind another app, Camera does not
  keep it open.
  **AMENDED (R-CAM-23, 2026-12-28)** The gallery is a sheet over the live picture, so the picture is looked at there too and
  the source goes on. Behind another app it still closes.
- **R-CAM-5** Three modes: **Photo, Video, Raw**, and one large button that does the mode's work. A mode cannot be changed
  while a take is recorded.
- **R-CAM-6** **Nobody can miss that it records:** a red frame around the picture, the time of the take and its timecode, the
  button red. This also when somebody else started it. Room left on the disk and lost frames are always in sight.
  **AMENDED (R-CAM-23, 2026-12-28)** The red frame goes around the whole screen and a dot blinks. When a person has hidden the
  controls (R-CAM-25), room and lost frames are hidden with them; the frame, the time, the timecode and the button are not.
- **R-CAM-7** **While a take is recorded the app asks the shell for nothing that could interrupt**: no dialog, no toast, no
  notification. What must be said is said in the app's own page. What needs a question is not offered.
- **R-CAM-8** The side panel has **Settings** (source, format, coding, lossless copy, sound, slate, timecode, disk), **Look**
  (LUT with `.cube` files, exposure, contrast, saturation, temperature, tint, "recording too") and **Monitor** (frame
  guides, safe areas, grid, zebras, false colour, peaking, histogram, waveform, sound level).
  A choice the source or the machine does not have is not offered, or is dimmed with the reason.
  **AMENDED (R-CAM-23, 2026-12-28)** There is no side panel: the three are sheets over the picture (R-CAM-26), with the same
  rows. Sound levels show by themselves when there is a sound source, as in the proposal, and can be switched off.
- **R-CAM-9** The Look page says in words that **a raw and its lossless copy are never altered**.
- **R-CAM-10** A control shows the service's value. After a touch it shows what was asked, until the service answers; refused,
  it goes back.
- **R-CAM-11** **A refusal or a fault is shown in the service's own words, whole**, never shortened and never reworded.
- **R-CAM-12** **The gallery** lists the takes, newest first, each with its versions, their sizes and which was compared with the
  raw ("checked"); a running job with what it does and how far it is; a job that failed with why, which attempt,
  and a way to run it again.
  **AMENDED (R-CAM-23, 2026-12-28)** It is a sheet of the same width as the others, opened by the thumbnail of the newest take.
- **R-CAM-13** Per take: rename, note, good mark, check, convert, export, remove. **Removing always asks first**, names what
  goes, and never adds the service's `--force` by itself.
- **R-CAM-14** Slate (scene, shot, take number) is set before a take; a marker is one tap while recording.
- **R-CAM-15** The service not running gives a calm page that says so, and the page fills by itself when it appears.
- **R-CAM-16** Nothing the app asks for may hold a frame. A gallery nobody touches and where nothing changes draws nothing.
  **AMENDED (R-CAM-23, 2026-12-28)** With the live picture behind it the gallery is drawn once for each new picture, like
  everything over the picture; its own content is still worked out only when it changes.
- **R-CAM-17** Everything the page shows and does is testable without a window: a model that takes the service's lines and
  gives the page, and takes a touch and gives the command line. Where each control stands can be read from
  outside, so a test touches a control and not a coordinate.
- **R-CAM-18** Every change on the page is a motion (`arstro.rule.animation`). All of it fits and can be reached at
  1280×800, 1024×600 and 800×480; the button that stops a take never scrolls away.
  **AMENDED (R-CAM-23, 2026-12-28)** 800×480 (5 inch) and 1024×600 (7 inch) are what it is designed for; 1280×800 works.

## Open

- **R-CAM-19** *(open)* **Focus loupe** (design: a magnifying glass at 3×). It needs a full-resolution part of the picture from
  the service (R-VIDEO gap, REC-14).
- **R-CAM-20** **Playing a take** in the gallery. **DONE (2026-12-30)** as R-CAM-29…32.
- **R-CAM-21** *(open)* Choosing a `.cube` file or an export folder by touch waits for the Files app; until then the path is typed.
- **R-CAM-22** *(open)* Remembering the app's own monitoring choices (guides, histogram) between starts.

## R-CAM-23 — The picture takes the whole screen — ✅ ACCEPTED (2026-12-28)

- **R-CAM-23** The founder: *"propose me a full screen camera app design"*, then *"remember this is small display only
  about 5 to 7 inch"*. Three options were shown as one working page,
  [`../../docs/synos/camera-full.html`](../../docs/synos/camera-full.html) (A Glass, B Cine, C Thumb). The founder:
  *"nice, implement it"*, **without naming one**, which is taken as accepting the three recommendations of the page:
  1. **Option A · Glass**: the live picture covers the screen, the controls float on it.
  2. **Fill the screen, except the whole frame while the mode is Raw** (R-CAM-24).
  3. It **replaces** the layout with the picture on the left and a panel on the right; there is no switch between them.

  The page is the specification. At the top: source and format; the time and the timecode of a take; the time left and the lost
  frames. Left: Look, Monitor, Settings, fill or whole. Right: Photo, Video, Raw, the large button, the gallery. Scopes at the
  lower left, sound levels at the lower right. Nothing new is asked of `synos-video`.
- **R-CAM-24** **Fill or whole frame.** Both scale the picture by one factor: until the screen is covered, or until all of it shows.
  Photo and Video begin with fill and share one choice. Entering Raw shows the whole frame: what is seen is what is kept. A choice
  made in Raw holds until Raw is left; then what the person had before comes back. Changing it is a move, not a jump.
- **R-CAM-25** **One tap on the bare picture hides every control** except the large button and, while a take is recorded, the red frame,
  the time and the timecode. Another tap brings them back. The large button works while they are hidden, and a refusal is still
  shown. A tap that lands on a control, also on one that is locked now, never counts as a tap on the picture.
- **R-CAM-26** **Look, Monitor, Settings and Gallery are see-through sheets** from the left, one at a time. They slide a short way
  and fade; leaving, they fade while they move. A tap on the picture or Back closes the sheet and hides nothing. Recording can
  be started and stopped beside an open sheet, and the time of the take, the scopes and the sound levels step aside for it.
  Starting a take closes it. While a take is recorded what cannot change then is locked and says why.
- **R-CAM-27** **Nothing that can be pressed is under 56 dp** in either direction at 800×480 and 1024×600, none covers another, none
  leaves the screen or stands under the shell's own bars. A row that holds something to press is at least 64 dp high.
- **R-CAM-28** **Words stay readable over a white picture:** at least 4.5 : 1 against the glass they stand on, with pure white behind
  it. The glass is a dark fill; it does not pretend to blur.

## R-CAM-29 — Playing a take (2026-12-30)

The user: *"can you add playback for camera, even with raw and magicyuv"*.

- **R-CAM-29** **A touch on a take's little picture, or its Play button, plays it** over the whole screen, whatever it is kept as: raw,
  MagicYUV, FFV1, H.264 or H.265, with its sound. A photo is shown. Nothing of the live page is there meanwhile. A tap on the picture
  hides the controls. The arrow or Back returns to the gallery. It is not offered while a take is recorded.
- **R-CAM-30** **A bar shows the place and a finger moves it;** the picture follows the finger, and playing goes on afterwards if it did before.
  Play, pause, one picture back and one on are buttons of 56 dp or more, also on a screen that is higher than wide.
- **R-CAM-31** With more than one version of the take, its name is a button that changes to another one at the same place.
- **R-CAM-32** When the app is left, the take stops being heard at once. What does not play as it was recorded (fewer pictures, slower, no
  sound) is said on the page, with the reason.
