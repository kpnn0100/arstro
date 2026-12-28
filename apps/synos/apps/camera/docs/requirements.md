# Camera — requirements (as built)

Numbered facts, `DR-CAM-n`, about what the code does today. The intent is in [`../REQUIREMENTS.md`](../REQUIREMENTS.md).

## Structure

- **DR-CAM-1** (R-CAM-1, 17) Three layers. `CameraModel` takes the service's lines and gives the page, takes a touch and
  gives command lines, and has no window, socket or clock of its own (`model/CameraModel.h:104`).
  The views draw it (`view/LivePicture.h:67`, `view/Controls.h:509`,
  `view/Gallery.h:331`). `CameraApp` puts the two together (`main.cpp:192`).
- **DR-CAM-2** (R-CAM-16) The service's socket is read in `App::tick()` by `feed::ServiceFeed`, shared with Patchbay
  (`../patchbay/shared/ServiceFeed.h`). Nothing waits for an answer.
- **DR-CAM-3** (R-CAM-1, 10) The state is `state --full`, read when the service appears, after an event, after an
  answer, and once more 250 ms later (`model/CameraModel.cpp:129`). `setting.changed` and `job.progress` are used
  at once. File sizes and markers come from `take show`, four at a time, the newest take first
  (`model/CameraModel.cpp:319`).
- **DR-CAM-4** (R-CAM-10) One `set` for each key is out at a time; of what a finger does in between only the last is sent
  (`model/CameraModel.cpp:215`). Until the answer the row shows what was asked; refused, the service's value.

## The live page

- **DR-CAM-5** (R-CAM-3) The preview is copied out of shared memory once for each new frame and drawn with Cairo from
  that copy: B G R A is Cairo's own order, so no pixel is converted. One scale factor for both directions, bilinear
  (`view/LivePicture.h:221`, `view/LivePicture.h:174`). Artboard's `registerImage` takes R G B A and converts each pixel; the kit has no
  other way to draw memory, so this one view asks for the Cairo context.
- **DR-CAM-6** (R-CAM-4) `tick()` runs every 8 ms while the live page is in front, looks for a new frame and refreshes the viewer mark
  that keeps the source open (`main.cpp:336`). In the gallery and behind another app it does not; the service closes the
  source 5 s later.
- **DR-CAM-7** (R-CAM-16) The SDK draws for 700 ms after every `invalidate()`, which with 25 pictures a second is always. So the
  root paints only when something travels, a finger is down, a picture is new or the buffer is
  (`main.cpp:133`); the buffer keeps the rest. Running numbers do not wake the page: they count in
  `ticks()`, not in `revision()` (`model/CameraModel.h:117`).
- **DR-CAM-8** Measured 2026-12-28 at 1280×800, test pattern, preview 960×540, `-O2 -g`, on a Ryzen 9 9900X that was busy with
  other work: **2.2 ms** a drawn frame from 640×360 at 25 a second,
  **2.5 ms** from 1920×1080 at 30 (2.2 and 2.7 ms with all monitor tools), single frames up to 17 ms, 9 to 12 % of one core. Not measured on a board.
- **DR-CAM-9** (R-CAM-5, 6) The mode is `mode` for Video and Raw; Photo is the app's own. The large button sends `photo`,
  `record start mode=…` or `record stop`, once until it is answered (`model/CameraModel.cpp:418`). While a take runs, also one
  that somebody else started, the modes are locked, the picture has its red frame, time and timecode, and Marker stands beside
  the button (`marker add`).
- **DR-CAM-10** (R-CAM-6) Frames a second, dropped, data rate and room left stand under the button; on screens lower than 700 dp
  they stand on the picture. `timecode`, `elapsed_s`, `drops` and `buffer_percent` are read five times a second, the room left once
  (`model/CameraModel.cpp:297`).
- **DR-CAM-11** (R-CAM-18) Mode, button and tabs are fixed; only the rows of the panel scroll. The panel is 320 dp wide, 280 up to
  1100 dp, 248 on screens lower than 520 dp, where "Stop recording" is "Stop".

## The panel

- **DR-CAM-12** (R-CAM-8) **Settings** (`model/CameraModel.cpp:471`): `source`, `size`, `rate`, `pixels`, `codec`, `coder`, `bitrate`, `container`, `audio`, the
  slate (`scene`, `shot`, `take_number`, `slate_auto`), `timecode_mode`, `disk test`; in Raw `lossless`, `lossless_when`, deleting the
  checked raw and the write buffer. Only combinations of `source show` can be touched; when a size or a pixel format no
  longer allows the rate or the size, that goes back to `auto` in the same line (`model/CameraModel.cpp:665`).
- **DR-CAM-13** (R-CAM-8, 9) **Look** (`model/CameraModel.cpp:621`): `lut` (built in, or `lut add` with a typed path, chosen as soon as it is added),
  `exposure`, `temperature`, `tint`, `contrast`, `saturation`, `look_burn` with the sentence that a raw and its lossless copy
  are never altered, and a reset.
- **DR-CAM-14** (R-CAM-8) **Monitor** (`model/CameraModel.cpp:649`): `overlay` (off, false colour, zebra, peaking) and `zebra_level` are the service's. Frame guide, safe areas,
  grid, histogram, waveform, sound level and tally are drawn by the app and forgotten when it closes (R-CAM-22 is open).
- **DR-CAM-15** (R-CAM-11) A refusal, an `error` event, a failed job, photo or recording stands on the page in the service's words, wrapped and
  whole, for 9 s or until it is touched (`model/CameraModel.cpp:356`). Good news is a shell toast, or the same strip for 3.2 s while a take runs.
  After a take the state is read; an `audio_reason` with a sound source chosen is said as "… has no sound: …".

## The gallery

- **DR-CAM-16** (R-CAM-12) One row for each take under its day: thumbnail, format, length, drops, versions with size, "checked" in green.
  Jobs that are not done stand under it with progress, or the reason and the attempt, and Stop or Try again
  (`model/CameraModel.cpp:717`). In the gallery the state is read again every 3 s, because the service has no event for a job that begins
  to wait; the same state again draws nothing.
- **DR-CAM-17** (R-CAM-13) A touch opens a row: Rename, Note, Good, Check again, Lossless copy, Convert, Export, Remove
  (`model/CameraModel.cpp:827`). Questions are the shell's, with its text field. Remove asks which version, then again, and never sends `--force`.
- **DR-CAM-18** (R-CAM-7) While a take is recorded no question is asked and no toast sent (`model/CameraModel.cpp:811`).

## Tests

- **DR-CAM-19** (R-CAM-17) `SYNOS_CAMERA_TRACE=<file>` makes the app write where each control stands, what the page says and what a frame costs
  (`main.cpp:475`). ctest: `synos_camera_model` (the model against dumps of the real service, `tests/dumps`),
  `synos_camera_view` (the picture's proportions and bytes, and motion frame by frame), `synos_camera_live` (the real app, shell and
  service on the test pattern, by touch). `tests/shots.py` renders every state for a person to look at.
