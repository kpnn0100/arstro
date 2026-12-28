# Camera — requirements (as built)

Numbered facts, `DR-CAM-n`, about what the code does today. The intent is in [`../REQUIREMENTS.md`](../REQUIREMENTS.md).

## Structure

- **DR-CAM-1** (R-CAM-1, 17) Three layers. `CameraModel` takes the service's lines and gives the page, takes a touch and
  gives command lines, and has no window, socket or clock of its own (`model/CameraModel.h:103`). What is seen
  in which state and where it stands is a pure function, `place(Screen)` (`model/Screen.cpp:9`). The views draw
  (`view/LivePicture.h:21`, `view/Glass.h:30`, `view/Controls.h:533`, `view/Gallery.h:340`).
  `CameraApp` puts them together (`main.cpp:137`).
- **DR-CAM-2** (R-CAM-16) The service's socket is read in `App::tick()` by `feed::ServiceFeed`, shared with Patchbay
  (`../patchbay/shared/ServiceFeed.h`). Nothing waits for an answer.
- **DR-CAM-3** (R-CAM-1, 10) The state is `state --full`, read when the service appears, after an event, after an
  answer, and once more 250 ms later (`model/CameraModel.cpp:129`). `setting.changed` and `job.progress` are used
  at once. File sizes and markers come from `take show`, four at a time, the newest take first
  (`model/CameraModel.cpp:318`).
- **DR-CAM-4** (R-CAM-10) One `set` for each key is out at a time; of what a finger does in between only the last is sent
  (`model/CameraModel.cpp:215`). Until the answer the row shows what was asked; refused, the service's value.

## The live page

- **DR-CAM-5** (R-CAM-3) The preview is copied out of shared memory once for each new frame and drawn with Cairo from
  that copy: B G R A is Cairo's own order, so no pixel is converted. One scale factor for both directions, bilinear
  (`view/LivePicture.h:113`, `view/LivePicture.h:159`). Artboard's `registerImage` takes R G B A and converts each pixel; the kit has no
  other way to draw memory, so this one view asks for the Cairo context.
- **DR-CAM-6** (R-CAM-4) `tick()` runs every 8 ms while the page is in front, also under a sheet, looks for a new frame and refreshes the viewer
  mark that keeps the source open (`main.cpp:332`). Behind another app it does not; the service closes the source 5 s later.
- **DR-CAM-7** (R-CAM-16) The SDK draws for 700 ms after every `invalidate()`, which with 25 pictures a second is always. So the
  root paints only when something travels, a finger is down, a picture is new or the buffer is
  (`main.cpp:99`); the buffer keeps the rest. Where the picture covers the screen nothing is painted under it.
  Running numbers do not wake the page: they count in `ticks()`, not in `revision()` (`model/CameraModel.h:116`).
- **DR-CAM-8** Measured 2026-12-28, test pattern 1920×1080 at 30, `-O2 -g`, on a Ryzen 9 9900X that was very busy with other work (load about 45).
  Mean of a drawn frame, the layout before R-CAM-23 measured in the same hour in brackets:

  | Screen | Bare | All monitor tools | A sheet open |
  |---|---|---|---|
  | 800×480 | **1.4 ms** (1.9) | **1.7 ms** (2.1) | 1.7 ms |
  | 1024×600 | **1.5 ms** (2.3) | **2.2 ms** (2.6) | 2.2 ms |
  | 1280×800 | **2.1 ms** (2.9) | **2.7 ms** (3.3) | 3.1 ms |

  Single frames up to 11 ms, 31 drawn frames a second, 8 to 12 % of one core. Not measured on a board.
- **DR-CAM-9** (R-CAM-5, 6) The mode is `mode` for Video and Raw; Photo is the app's own. The large button sends `photo`,
  `record start mode=…` or `record stop`, once until it is answered (`model/CameraModel.cpp:417`). While a take runs, also one
  that somebody else started, the modes are locked, a red frame goes around the whole screen (`view/Glass.h:398`), time and
  timecode stand at the top with a dot that blinks every 1.2 s, and Marker stands beside the button (`marker add`). The Tally switch
  in Monitor takes the frame off.
- **DR-CAM-10** (R-CAM-6) Lost frames, data rate and room left stand at the top right, source and format at the top left. What does not fit gives
  way in a fixed order: the data rate, the word "left", then the format; the time of a take never (`model/Screen.cpp:48`).
  `timecode` (only during a take), `elapsed_s`, `drops` and `buffer_percent` are read five times a second, the room left once
  (`model/CameraModel.cpp:297`).
- **DR-CAM-11** (R-CAM-18, 27) The large button never moves and is seen in every state. "Small" is a screen lower than 520 or narrower than 900 dp:
  there the button is 76 dp and a sheet 330 dp wide, otherwise 84 and 372 (`model/Screen.h:68`).

## The sheets

- **DR-CAM-12** (R-CAM-8) **Settings** (`model/CameraModel.cpp:476`): `source`, `size`, `rate`, `pixels`, `codec`, `coder`, `bitrate`, `container`, `audio`, the
  slate (`scene`, `shot`, `take_number`, `slate_auto`), `timecode_mode`, `disk test`; in Raw `lossless`, `lossless_when`, deleting the
  checked raw and the write buffer. Only combinations of `source show` can be touched; when a size or a pixel format no
  longer allows the rate or the size, that goes back to `auto` in the same line (`model/CameraModel.cpp:673`).
- **DR-CAM-13** (R-CAM-8, 9) **Look** (`model/CameraModel.cpp:629`): `lut` (built in, or `lut add` with a typed path, chosen as soon as it is added),
  `exposure`, `temperature`, `tint`, `contrast`, `saturation`, `look_burn` with the sentence that a raw and its lossless copy
  are never altered, and a reset.
- **DR-CAM-14** (R-CAM-8) **Monitor** (`model/CameraModel.cpp:657`): `overlay` (off, false colour, zebra, peaking) and `zebra_level` are the service's. Frame guide, safe areas,
  grid, histogram, waveform, sound level and tally are drawn by the app and forgotten when it closes (R-CAM-22 is open). Guides, safe areas and
  grid lie on the frame, so where the picture fills the screen a part of them is outside it. Sound level is on by itself, and is seen in
  Video and Raw when there is a sound source.
- **DR-CAM-15** (R-CAM-11) A refusal, an `error` event, a failed job, photo or recording stands on the page in the service's words, wrapped and
  whole, for 9 s or until it is touched (`model/CameraModel.cpp:355`), under the top strip and beside an open sheet. Good news is a shell toast, or the same strip for 3.2 s while a take runs.
  After a take the state is read; an `audio_reason` with a sound source chosen is said as "… has no sound: …".

## The gallery

- **DR-CAM-16** (R-CAM-12) One row for each take under its day: thumbnail, format, length, drops, versions with size, "checked" in green.
  Jobs that are not done stand under it with progress, or the reason and the attempt, and Stop or Try again
  (`model/CameraModel.cpp:796`). In the gallery the state is read again every 3 s, because the service has no event for a job that begins
  to wait; the same state again draws nothing.
- **DR-CAM-17** (R-CAM-13) A touch opens a row: Rename, Note, Good, Check again, Lossless copy, Convert, Export, Remove
  (`model/CameraModel.cpp:835`). Questions are the shell's, with its text field. Remove asks which version, then again, and never sends `--force`.
- **DR-CAM-18** (R-CAM-7) While a take is recorded no question is asked and no toast sent (`model/CameraModel.cpp:819`).

## Tests

- **DR-CAM-19** (R-CAM-17) `SYNOS_CAMERA_TRACE=<file>` makes the app write where each control stands and how far it is faded, what the page
  says and what a frame costs (`main.cpp:528`). ctest: `synos_camera_model` (the model against dumps of the real service,
  `tests/dumps`; where everything stands in every state and size), `synos_camera_view` (the picture's proportions and bytes, motion
  frame by frame, contrast), `synos_camera_live` (the real app, shell and service on the test pattern at 800×480, by touch).
  `tests/shots.py` renders 34 states at a size for a person to look at.

## The full screen (R-CAM-23)

- **DR-CAM-20** (R-CAM-24) `pictureRect` gives one factor between covering and showing all (`model/Screen.cpp:74`); the view travels between the two.
  `FitChoice` keeps one choice for Photo and Video and one for Raw, and entering Raw sets that one to the whole frame
  (`model/Screen.h:19`). The button shows what a touch would give. Not kept between starts.
- **DR-CAM-21** (R-CAM-25) A tap counts as one on the picture only where no part that is seen stands (`model/Screen.cpp:82`, `model/Screen.cpp:89`).
  The check is needed because Artboard does not hit a disabled segment, so a touch on a locked mode reaches the picture.
- **DR-CAM-22** (R-CAM-26) A sheet slides 36 dp in 280 ms and out in 240 ms, and fades in 220 ms, so it is gone before it stops
  (`view/Glass.h:424`). A second sheet waits until the first is gone. While one is open the left buttons and the source fade, and
  the time of the take, the scopes and the words of the look move to its right. Starting a take, a tap on the picture and Back close it.
- **DR-CAM-23** (R-CAM-27) Everything to press is 56 dp or more. Choices are drawn 48 high and buttons in the gallery 44 high inside a
  56 dp target (`view/Controls.h:33`). The buttons of a question are the shell's own, 48 dp.
- **DR-CAM-24** (R-CAM-28) Glass is `#101012` at 76 %, a sheet at 88 % (`view/Controls.h:29`). The proposal had 62 and 82 % over a blur; without the
  blur those are under 4.5 : 1 on white. What is dimmed because it is locked is outside the rule; the reason beside it is not dimmed.
- **DR-CAM-25** (R-CAM-23) The shell draws its clock and home bar over every app in light letters. An app cannot hide or recolour them, so a dark
  band lies under the clock (`view/Glass.h:375`), and the red frame lies over the band.
