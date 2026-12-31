# synos-video — requirements (as-built tier)

What the code contractually does **today**. An entry is current or it is a bug. Each cites its intent in
[`../REQUIREMENTS.md`](../REQUIREMENTS.md). Anchors are `file:line`, with the symbol so they survive an edit.
Commands, events, settings and the model are in the generated [`API.md`](API.md).

## The raw take and its lossless copy

- **DR-VIDEO-1** (R-VIDEO-1) `ArhWriter`, `ArhReader` (`src/Arh.h`) read and write the controller's format. The writer locks the file
  with `flock` while it writes (`open`, `src/Arh.cpp:139`), which changes no byte. `tests/compat.py` runs the controller's own `arh.py`
  (kept unchanged in `tests/reference/`) against ours in both directions.
- **DR-VIDEO-2** (R-VIDEO-2) A bad chunk header makes the reader search the next plausible one (`resync`, `src/Arh.cpp`): type, size,
  time and the chunk after it must fit, as in the controller, and the eight reserved bytes must be zero, which the controller does not ask.
  `repairArh` (`:367`) keeps every complete chunk, writes the index and a `repair` note, and refuses a file whose writer lives.
  The format has **no checksum**: a last frame whose header is whole but whose missing bytes a power loss turned into zeros counts as
  complete, here and in the controller. At start `recover` (`src/Video.cpp:1144`) queues a repair for each raw take still marked as recording.
- **DR-VIDEO-3** (R-VIDEO-3) `Capture` (`src/Capture.h`) has one thread that hands one reference-counted frame to every sink. A sink queues or
  drops, never waits. `users` (`src/Video.cpp:669`) are a recording, a photo, a waiting `frame`, `preview start`, and a viewer that wrote to the
  shared page less than 5 s ago. With none, the source closes. A source that went away is tried again every 2 s while somebody wants it.
- **DR-VIDEO-4** (R-VIDEO-4) The write buffer is 2 s of pictures, at least 8 frames, at most 1.5 GB or a quarter of the memory (`recordStart`,
  `src/Video.cpp:771`). A frame that does not fit is counted in `drops` (`Recorder::frame`, `src/Capture.cpp:182`). A copy repeats the frame before a
  gap in the source's counter, at most 10 s of it (`ArhReader::nextFrame`, `src/Arh.cpp:322`).
- **DR-VIDEO-5** (R-VIDEO-5) `losslessCommand` (`src/Coders.cpp:151`): MagicYUV with left prediction, or FFV1 level 3, both in Matroska with PCM sound and
  the timecode. With `during` the worker follows the growing file.
- **DR-VIDEO-6** (R-VIDEO-6) `checkCopy` (`src/Worker.cpp:198`) decodes the copy and `compareRaw` (`src/Frame.cpp:126`) rebuilds the raw's own bytes from the
  planes, the opposite way of the code that made it. It wants the same number of frames and the same sound. `maybeDropRaw`
  (`src/Video.cpp:1188`) is the only place that removes a raw by itself. It asks for: a passed check in this run of the service, over all frames of a
  finished file nobody writes, a copy of the size that was checked, and no job on the take. The copy was flushed before it got its name (`settle`,
  `src/Worker.cpp:64`). Padding between rows is not picture and is not compared.
- **DR-VIDEO-7** (R-VIDEO-7) `Jobs` (`src/Jobs.h`) keeps unfinished jobs in `<state>/jobs.json`. A failed one runs again after 10 s and 20 s, three attempts in all; a
  crash of the service counts as an attempt, an orderly stop does not. After the third the take owes no copy any more; `job retry` or
  `take convert` starts again. A failed `take check` is not repeated. Output is `<name>.part` until it is whole.
- **DR-VIDEO-8** (R-VIDEO-8) A job is the service's own program run as `synos-video --worker "<record>"` (`workerMain`, `src/Worker.cpp:409`), which drives FFmpeg.
  Every child dies with the thread that started it (`spawn`, `src/Process.cpp:24`). A coder that takes or gives nothing for 60 s in a job (20 s while
  recording) is ended. A lock on the take's folder keeps two workers apart.
- **DR-VIDEO-9** (R-VIDEO-9) 3 GB to start, 1.5 GB to go on, checked ten times a second (`tick`, `src/Video.cpp:602`). `disk test` writes and flushes a file and keeps the
  result for that folder. A raw take that needs over 1/1.15 of it is refused without `--force`. GB are 10^9 bytes.
- **DR-VIDEO-10** (R-VIDEO-10) `<takes>/<name>/take.json` stores suffixes, not file names, so `Library::load` (`src/Takes.cpp:90`) finishes a rename that was cut in half. The
  CSV is in the columns DaVinci Resolve reads; a cell that a spreadsheet would run as a formula gets a `'`. A take with a job or a recording on it
  cannot be renamed or removed. `take remove variant=raw` wants a checked copy or `--force`.

## Sources, preview and pictures

- **DR-VIDEO-11** (R-VIDEO-11) `probeV4l2` (`src/V4l2.cpp:74`) only asks. A device's id is its node name, `video0`, which can change when it is plugged in elsewhere.
  Refusals of `choose` name the key and what there is. The driver must answer with exactly the format asked for. Rows may be padded. The folder of
  devices is compared every 2 s, and every HDMI input that is not the running source is probed again (`watchHdmi`, `src/Video.cpp`): its node stays while its
  signal comes and goes. `noSignal` reads the source's 5 V; `refused` names a busy device (`src/V4l2.cpp`). An HDMI input offers only the format the driver holds now (`G_FMT`): the Rockchip one lists four and refuses
  all but the one being sent. The pattern has 6 formats, 5 sizes, 8 rates; `drawPattern` (`src/Frame.cpp:304`) burns a 32-bit frame number with a parity bit.
  An HDMI source with no good frame for 3 s is `Gone` (`nothing`, `src/V4l2.cpp`); while somebody looks it is tried again every 2 s. The Rockchip driver
  gives no frame after a break until it is opened again, though its timings are locked.
- **DR-VIDEO-12** (R-VIDEO-12) The page is `include/synosvideo/Preview.h`; its layout is documented there. `video.preview` lies beside the socket, mode 0600. Memory is
  reserved before it is used (`publish`, `src/Capture.cpp:430`), so a full tmpfs ends the preview and not the service. The page's `service` field is
  cleared by an orderly stop only; after a crash it keeps the old process number until the next start.
- **DR-VIDEO-13** (R-VIDEO-13) `frame` is a **query**. `framePath` (`src/Video.cpp:1010`) follows links and `..` and allows only existing folders under the runtime folder,
  never the takes' folder; a bare name goes to `frames_path`. A picture made before the last change of the look, width or overlay does not count: the
  answer then says `waiting=true` and `frame.saved` follows. `source=` opens that source for one picture (`otherFrame`, `:1054`), skipping ten frames of
  a camera. An existing PNG of the same name is replaced.
- **DR-VIDEO-14** (R-VIDEO-13) `photo` makes a take of kind `photo`: the PNG in full size and an `.arh` with one frame.

## Coded recording

- **DR-VIDEO-15** (R-VIDEO-14) `detectCoders` (`src/Coders.cpp:36`) runs once, at start. A Rockchip coder needs `/dev/mpp_service` and its GStreamer element. The
  command lines are `encodeCommand` (`:115`) and `gstCommand` (`:85`). `codec=auto` means H.265 on hardware and H.264 on the processor. The
  Rockchip coder and `look_burn` refuse each other. Conversions (`take convert`) always run on the processor.
- **DR-VIDEO-16** (R-VIDEO-15) MOV and MP4 are written in one-second fragments. A gap in the source's counter is filled with the frame before it. A coder reads its two
  inputs in an order of its own, so sound never queues behind a picture (`TakeWriter::soundApart`, `src/Capture.h`).

## Look and monitoring

- **DR-VIDEO-17** (R-VIDEO-16) `Look` (`src/Look.h`) works on a `Picture`, a converted copy; it has no way to a raw frame. LUT first, then exposure and balance in linear
  light (gamma 2.2), contrast around middle grey, saturation around Rec.709 luma. A coded file gets the same look as a 33-point cube. It is in the
  manifest and in the raw header's JSON.
- **DR-VIDEO-18** (R-VIDEO-17) `analyze` (`src/Monitor.cpp:14`) measures the scaled-down picture before the look, about four times a second, on at most 480 columns. The false
  colour bands are the controller's. Overlays are drawn into the shared preview and so into `frame`, never into a photo or a take.

## Timecode, sound, lines

- **DR-VIDEO-19** (R-VIDEO-18, R-VIDEO-19) `Timecode` (`src/Timecode.h`). A take's timecode is that of its first frame. `timecode set` starts a free run that is not kept over a
  restart: it then begins at 00:00:00:00. `take_number` counts up only when a scene or shot is set. A marker is at the newest captured frame.
- **DR-VIDEO-20** (R-VIDEO-20) `AudioIn` (`src/Audio.h`) is 48 kHz, 16 bit, stereo, from `ffmpeg -f alsa|pulse`, open only while the source runs. Sound begins with the first picture:
  what is earlier is cut, what is missing is silence. A source that dies or falls a second behind is filled with silence
  (`Recorder::frame`, `src/Capture.cpp:182`), and `audio_reason` says why. A take that starts while the source is dead has no sound at all; only `audio_reason` tells.
- **DR-VIDEO-21** (R-VIDEO-21) `src/Gpio.cpp` uses the kernel's character device, version 2. With no line set nothing is opened and `gpio_reason` says so.
  **Never run on hardware.**
- **DR-VIDEO-22** (R-VIDEO-22) Workers run at nice 10 and the lowest best-effort disk priority. A copy that follows a recording starts at once; every other job waits for
  the end of the recording and for the job before it. `jobs hold on` stops the running ones with SIGSTOP.
- **DR-VIDEO-23** (R-VIDEO-23) `src/Player.cpp`: one thread for the pictures, one for the sound. A raw is read by its own `INDX`, only the pictures that are shown; a
  coded file is decoded and scaled to `preview_width` by `ffmpeg -ss` half a picture before the wanted one, which lands on it exactly. A jump of up to 15 pictures
  on reads on instead of starting anew. The number in the preview page (`captured`) is the picture's place in the take. Decoding is **software only**: on the Orange
  Pi 5 Plus (kernel 6.1.99) `ffmpeg -c:v hevc_rkmpp` corrupted the kernel's memory through its RGA driver and the machine restarted (2026-12-30).
- **DR-VIDEO-24** (R-VIDEO-24) Half a second behind, the step becomes what the measured speed allows: one `ffmpeg` copies every n-th coded picture (the `noise` filter's
  `drop`), a second decodes them. Measured on that Pi, 4K 4:2:2 to 960 px: MagicYUV 42/s, H.264 90/s, H.265 18/s, FFV1 9/s. So 4K FFV1 shows about one
  picture in four, and 4K H.265 at 30 plays at about 0.6 of its speed.
- **DR-VIDEO-25** (R-VIDEO-25) The output is a helper, `ffmpeg -f pulse`, then `-f alsa`, fed 20 ms at a time, silence while it waits, so its delay stays the same (0.12 s is
  allowed for). It starts with the first take that has sound. The sound begins 0.2 to 0.4 s after the picture at the very start. A raw's sound is played when it is S16LE, stereo, 48 kHz.
- **DR-VIDEO-26** (R-VIDEO-26) `Video::users()` does not count viewers while there is a player, and `Capture` gives the preview up before the first picture of the take.
- **DR-VIDEO-27** (R-VIDEO-27) A version made by `take convert` is shown as it is in its file: nothing records whether the look was burned into it.

## Tests

`DISPLAY= ctest -R synos_video`. All on the test pattern or a fake driver, in a private folder on `/dev/shm`; no sound, no camera.

| test | what it proves |
|---|---|
| `synos_video_arh` | round trip, cuts around every chunk boundary, damage, a file that grows, headers that lie |
| `synos_video_controller_files` | `.arh` files of both programs in each other, repairs included |
| `synos_video_core` | pixel layouts against FFmpeg's, looks, timecode, monitoring, the fake V4L2 driver, command lines, the shared page, the library |
| `synos_video_jobs` | MagicYUV and FFV1 copies compared by a second way, a coder that lies, fails, crashes, hangs; hold, cancel, resume, convert, export |
| `synos_video_service` | refusals, disk guards, looks, coded takes frame by frame, dead sound, photo, frame, preview, camera, unplugging |
| `synos_video_program` | the real program over its socket, killed while recording and while coding |
| `synos_video_devices` | asks the real devices what they can do, starts none; skipped when there are none |
| `synos_video_player` | the burned number of the pattern on show for raw, MagicYUV, FFV1, H.264 and H.265: seek, step, order and time; the rules; the look; a decoder made slow; the samples sent to a loudspeaker that is a file |
| `synos_video_api_doc` | the committed API document is the program's own |

`synos_video_bench [WxH] [frames]` is not a test: frames per second of the lossless coders.
