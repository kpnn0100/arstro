# synos-video — requirements (intent tier)

The video service: sources, capture, the raw `.arh` file, coders as helper processes, takes and jobs.
Normative: *shall / must / may not*. Ids are stable, never renumbered, never reused. What the code does
today is in [`docs/requirements.md`](docs/requirements.md) (`DR-VIDEO-n`). The ledger is
[`../docs/PROGRESS.md`](../docs/PROGRESS.md) (item S1.3).

Serves R-SYNOS-5 (Camera, with its MagicYUV amendment), R-SYNOS-9 (any Linux, a reason for what is
missing) and R-SYNOS-10 (one shape). **The proven reference** is the recorder of the founder's
OrangePi5PlusController at its `origin/main` (dbacf8b, server 2.8.0). Its requirement ids are quoted as
`REC-nn` / `GAL-nn`. Its design is ported, not replaced.

## R-VIDEO — 2026-12-28

### The raw take and its lossless copy (priority 1)

- **R-VIDEO-1** A raw take is an `.arh` file in the controller's byte format, unchanged: `ARH1`, a 4096 byte
  header with JSON, 32 byte chunk headers (`VFRM` `AUDS` `INDX` `END `). A file made by either program shall
  open in the other. Every frame is stored exactly as the source delivered it, strides included.
- **R-VIDEO-2** A file cut short or damaged stays readable (GAL-09): a reader resyncs to the next plausible chunk
  instead of stopping, and **repair** keeps every complete frame, cuts only what follows the last one, adds
  the index and records what it did. The service repairs a take that was cut off by itself, at its next
  start, and never a file somebody is still writing.
- **R-VIDEO-3** One capture feeds every user of the picture (preview, a recording, a photo). Users come and go
  while it runs. It runs only while somebody uses it, and stops 5 s after the last one leaves (REC-06).
- **R-VIDEO-4** A write buffer of about 2 s of video, bounded by memory, stands between the capture and the
  disk. When it is full a frame is dropped and **counted**; the capture never waits for the disk. A dropped
  frame is repeated in every copy so timing holds.
- **R-VIDEO-5** A raw take gets a **lossless copy**, `lossless=magicyuv|ffv1|off`, default **magicyuv**, made
  `during` the recording by default or `after` it.
- **R-VIDEO-6** The copy is decoded and every plane of every frame and every audio sample is compared with the raw,
  byte for byte. **The raw may be removed only after that passed** for the whole finished recording, with
  the copy already flushed to the disk, and with nobody else using the raw. On any other outcome the raw is
  kept and the reason, with the first differing frame, plane and pixel, is shown (GAL-08).
- **R-VIDEO-7** A copy or conversion is a **job**: progress, speed, cancel. Unfinished jobs survive a restart, a
  crash and a power loss. A job that fails runs again, three attempts in all, and then stays failed with
  the raw kept (GAL-10). A half-written output never carries its final name.
- **R-VIDEO-8** **Every coder is a helper process.** A coder that crashes, hangs or is missing ends its own job or
  recording with a reason. It never takes the service down, and no helper outlives the service.
- **R-VIDEO-9** Disk guards (REC-05, REC-12): no start with under 3 GB free; a running take ends cleanly under
  1.5 GB; the data rate and the time left are in the model; a disk speed test, and a raw take the measured
  disk cannot keep up with (+15 %) is refused with the numbers unless forced.
- **R-VIDEO-10** A take is a folder with a small JSON manifest: its variants with size and whether they were
  checked, start timecode, markers, slate, notes, the look, drops. Takes can be listed, shown, renamed,
  removed (whole, or one variant), exported to another folder, and listed as a CSV an editor imports
  (GAL-13). A variant that is being written or read by a job may not be removed.

### Sources, preview and photo (priority 2)

- **R-VIDEO-11** Sources are every V4L2 capture device with its formats, sizes and rates, plus a built-in
  **test pattern**: deterministic moving bars with the frame number burned into the pixels, so any
  frame can be identified after any round trip. A USB camera is listed with its own microphone. A
  combination the source does not have is refused by name with what it does have. The default source is the
  test pattern: the service **never opens a camera nobody asked for**. **AMENDED (a signal that began after
  synos was never noticed on the Orange Pi, 2026-12-29)**: an HDMI input whose signal comes, goes or changes is
  listed so within seconds without a scan, and the reason tells an empty socket, a source that sends no
  picture, and another program streaming from the device apart. It is offered only in the pixel format its source sends. **AMENDED (the picture did not come
  back after a short break of the link, Orange Pi 5 Plus, 2026-12-30)**: when the signal of the running HDMI input breaks, its picture
  comes back by itself as soon as the signal does. A take that runs ends and is saved.
- **R-VIDEO-12** The newest frame is published in shared memory, downscaled to a size that can be set, so an app
  shows it without a copy through the socket. A reader can tell a torn frame, needs no lock, survives a
  restart of the service, and one that dies must not keep the capture running.
- **R-VIDEO-13** `frame <out> [source=<id>]` writes one frame as a PNG for an agent to look at. It only looks, so
  it is a query: it changes no setting, and it may write **only under the runtime folder**; any other path is
  refused by name. `source=` takes the frame from another source without choosing it. `photo` makes a take from the next full
  frame: a PNG and the raw frame.

### Encoded recording (priority 3)

- **R-VIDEO-14** H.264 / H.265 through what the machine has, found at start and published **with reasons**: the
  Rockchip coders through GStreamer when present, else `libx264` / `libx265` through FFmpeg. The service
  links no media framework. The controller's known traps (its `capture.py`) live in one table here and are
  published with the coder; no app ever talks to a coder.
- **R-VIDEO-15** The recording is a constant frame rate file that is still readable when the coder or the machine
  dies, with the take's start timecode in it.

### Look and monitoring (priority 4)

- **R-VIDEO-16** A look is a 3D LUT (`.cube`, trilinear; or a built-in **approximation** for S-Log3, V-Log, HLG,
  named as one) and basic correction: exposure, contrast, saturation, temperature, tint. It shows on the
  preview. It goes into photos and encoded files only with `look_burn=on`. **A raw and its lossless copy are
  never altered**; the look is saved beside them in the manifest.
- **R-VIDEO-17** Monitoring numbers are computed in the service, so every front end shows the same: histogram, luma
  waveform, zebra coverage, false colour bands, focus measure, clipping, audio peak. They are measured on
  the signal before the look. They must be cheap: a few times a second, on a reduced picture.

### Timecode, slate, markers (priority 5)

- **R-VIDEO-18** Timecode is time of day or free run, frame accurate at the take's rate, with drop frame at 29.97 and
  59.94 (REC-11). It is in the raw header, the manifest, the coded files and the CSV.
- **R-VIDEO-19** A slate (scene, shot, take number that counts up) names the next take. Markers are set while
  recording at the current timecode with an optional label (REC-15).

### Audio and GPIO (priority 6)

- **R-VIDEO-20** Sound beside the picture is a named source (`audio=off|test|alsa:<pcm>|pulse:<source>`), read by a
  helper process, stored as `AUDS` chunks, kept as PCM in the lossless copy and compared with it. The
  service may never change an audio setting of the machine or play a sound. A sound source that dies or stalls
  does not end or delay the picture: silence keeps the time.
- **R-VIDEO-21** `tally` says off, recording or finishing. A record button and a tally lamp on GPIO lines are
  optional and **off with a reason** when no line is configured (REC-16).

### Safety of other work

- **R-VIDEO-22** Jobs give way: they run at low priority, one conversion at a time, a conversion does not start while
  a take is recorded, and `jobs hold` freezes them all (for Live mode).
- **R-VIDEO-23** **A take is played into the shared preview** (`play start|pause|resume|seek|step|stop`): raw, lossless and coded files, and
  a photo as one picture. Every place is met to the picture, also in the middle of a coded file. The source is closed meanwhile, and
  comes back when the playing ends. Nothing in the take is changed.
- **R-VIDEO-24** **The time is the take's own.** What comes too late is not shown. When the machine cannot decode every picture of a file whose
  pictures stand alone (MagicYUV, FFV1), only every n-th is decoded; a file whose pictures need each other is played slower and silent. `play_note` says so.
- **R-VIDEO-25** **Its sound goes with it** to the sound server's default output, else ALSA's. With no way out the picture plays and
  `play_note` says why there is no sound. `play_sound=false` opens nothing.
- **R-VIDEO-26** **Recording comes first:** `record start` and `photo` end the playing, and it cannot begin during a take. Conversions wait while a take
  plays. It ends 5 s after the last viewer went, and when its file is removed or renamed.
- **R-VIDEO-27** What the source gave is shown through the look the take was recorded with, unless that is burned in; the monitor's drawings are not on it.

## Stated gaps — asked for or in the design, not built

| gap | why, and what would close it |
|---|---|
| **MJPG / H.264 from a USB camera** | listed with the reason; needs a decoder helper in the capture path |
| **NVENC, VA-API, V4L2 M2M coders** | an encoder in FFmpeg's list is no proof that it works; needs a trial encode per coder |
| **Zero-copy (DMA-BUF) into the Rockchip coder** | frames go through a pipe to `gst-launch-1.0`; it cannot carry a DMA-BUF. 4K60 on the board needs an in-process helper with GStreamer headers |
| **Focus loupe** (REC-14) | needs a second, full-resolution region in the preview page |
| **FFV1 on the GPU, several FFV1 encoders at once** (GAL-04) | the controller's FFmpeg 9 lanes; here one FFmpeg on all cores |
| **Live mode by itself** | `jobs hold on|off` exists; nobody calls it until `guard` or the shell does |
| **EDID choice for HDMI in** (REC-04) | needs the board |
| **The correction maths of cosmo / interstellar** | the page wants one maths library for all; here the five corrections are small and local |
| **Conversions on a hardware coder** | `take convert` uses libx264 / libx265 only; the Rockchip path is for recording |
| **A name for a camera that survives replugging** | the id is `videoN`; needs the bus path or the serial number as id |
| **Free-run timecode over a restart** | it begins at 00:00:00:00 again; needs a stored start |
| **Sound other than 48 kHz, 16 bit, stereo** | the helper converts to it; the raw format could hold more |
| **A checksum in the raw** | the controller's format has none, and it is kept byte for byte |
