# synos-guard — requirements (as-built tier)

What the code contractually does **today**. An entry is current or it is a bug. Each cites its intent in
[`../REQUIREMENTS.md`](../REQUIREMENTS.md). Anchors are `file:line`, with the symbol so they survive an edit.
Commands, events and the model are in the generated [`API.md`](API.md).

## Reading

- **DR-GUARD-1** (R-GUARD-1) `Machine` (`src/Machine.h`) only reads. CPU times are the first eight fields of
  `/proc/stat`, waiting for a disk counted as idle (`cpuStat`, `src/Machine.cpp:65`). `temp_c` is the hottest sensor whose
  name belongs to the processor, else the hottest of all (`hottest`, `:173`); a PC's comes from the hwmon drivers `k10temp`, `coretemp`,
  `zenpower`. `limit_c` is the lowest passive, hot or critical trip. `throttled` is an active CPU cooling device or
  the Raspberry Pi firmware's flags (`throttling`, `:181`). `kernel_rt` is `/sys/kernel/realtime`, which mainline does not have,
  or `PREEMPT_RT` in the version text (`:239`). Memory is in MiB, disk space in 10^9 bytes; a media directory not made
  yet counts where it would be made (`diskFreeGb`, `:112`).
- **DR-GUARD-2** (R-GUARD-2) A missing source is an empty `std::optional`: an empty model field, or a key left out of a list row
  or of `stats`. `available` is false only when `/proc/stat` cannot be read. `percent` (`:59`) is empty when no time passed.
- **DR-GUARD-3** (R-GUARD-3) A `timerfd` runs `tick` (`src/Guard.cpp:281`) every `sample_ms` (1000), and `stats` is sent every
  `stats_ms` (2000). In Live mode both are `live_ms` (5000). Measured numbers are `transient()`: they are in `state --full`,
  `get` and `stats`, not in `state`. `--once` takes two samples 200 ms apart.
- **DR-GUARD-4** (R-GUARD-4) Every path goes through `Machine::path`. With `--root` threads are changed through `NoSetter`
  (`src/Threads.h`), which refuses; tests put a fake there. The guard's own file is then `<root>/state/synos/guard/before`.
  `--once` without `--root` refuses `live` and `apply`, restores nothing and applies no `speed`.

## Roles

- **DR-GUARD-5** (R-GUARD-5) `rt::kRoles` (`include/rt/Rt.h:51`). A test finds each row, word for word, in the design's
  `docs/synos/synos.js`. "Raised" is nice -10.
- **DR-GUARD-6** (R-GUARD-6) `rt::chooseCores` (`include/rt/Rt.h:138`). Fast: at least 3/4 of the largest `cpu_capacity`. Kept for audio: the
  setting `audio_cores` when it is a list; else the isolated cores; else, with fast and small cores, the last two
  of four or more fast ones, or the last of two or three. The clock gets the first of them. MIDI, compositor and video get the
  other fast cores; apps everything not kept. When nothing is kept, audio may use all fast cores.
  A changed `audio_cores` counts from the next `apply` or `live on`.
- **DR-GUARD-7** (R-GUARD-7) `findThreads` (`src/Threads.cpp:66`) takes programs named `synos-*`, programs in a
  `synos/apps/` bundle, `pipewire`, and the kernel's `irq/` threads for snd, hda, i2s, xhci and dwc3. A role comes from the thread's
  name, `<role>` or `<role>:<who>`; PipeWire's `data-loop` is audio; the main thread of the shell is compositor, of an app
  app, of `synos-pm` background (`roleOf`, `:55`). No role: `role=""`, never changed except by `apply <role> tid=<n>`.
  `change` (`:143`) is the only way to a thread. `LinuxSetter` keeps the thread's "reset on fork", which only a privilege can clear.
  `apply` fails when nothing at all was granted. Interrupt threads need `CAP_SYS_NICE`, so they are always denied.
- **DR-GUARD-8** (R-GUARD-8) `rt::promote` (`include/rt/Rt.h:218`), `pinTo` (`:248`), `lockMemory` (`:260`) act on the calling thread and
  return `Grant{granted, reason}`. FIFO is set with "reset on fork", so a thread started later is a normal one. `lockMemory`
  refuses under any finite `RLIMIT_MEMLOCK`: `mlockall(MCL_FUTURE)` could succeed there and a later `malloc` fail.

## Live mode

- **DR-GUARD-9** (R-GUARD-9) `Guard::live` (`src/Guard.cpp:383`). Steps, in this order: `governor`, `threads`, `idle_states`
  (0 written to `/dev/cpu_dma_latency`, kept open), `background`, `sampling`; each is an event and a row of `live_steps`. The command
  succeeds whatever was denied. Said twice it does nothing. Threads that appear later get their role at the next sample.
- **DR-GUARD-10** (R-GUARD-10) `Keeper` (`src/Keeper.cpp`). A governor is put back only if it is still the one the guard set (`:79`), and
  the energy preference after it. A thread is known by its id and start time; each half (scheduling, cores) must be the guard's or the
  old one (`:97`). Otherwise it stays, with a note in the step's reason. Every sysfs write is read back (`:66`).
- **DR-GUARD-11** (R-GUARD-11) `Keeper::save` (`:32`) writes `$XDG_STATE_HOME/synos/guard/before` beside, syncs, renames, before each change.
  When that fails the change is not made. `recover` (`:116`) runs at the start, `Guard::stop` at the end. A file from
  another boot is thrown away. After a restart `live` is false: the shell must say `live on` again.
- **DR-GUARD-12** (R-GUARD-12) `change(..., mustUndo)` does not enter `SCHED_IDLE` or raise a nice value without the `RLIMIT_NICE` to come
  back, and does not lower a priority above `RLIMIT_RTPRIO`.
- **DR-GUARD-13** (R-GUARD-13) `background.hold held= work=`, the field `background_held`, and the list `background`: packages, video jobs,
  indexing, network. **As built nobody obeys yet**: that is each unit's work.
- **DR-GUARD-14** (R-GUARD-14) `speed=system|balanced|full`. Balanced is the first the kernel offers of schedutil, ondemand,
  conservative, and powersave where the driver has an energy preference (`wantGovernor`, `src/Guard.cpp:346`). A denial is in `speed_reason`.
  The original governor comes back when the guard ends.

## What the machine is for

- **DR-GUARD-20** (R-GUARD-20) `Guard::look`, each `sample_ms`: a thread `audio:*` of a synos program is sound, `video:capture` is the
  camera; it lasts `kLinger` (5 s) after the last was seen. `rt::focusOn` shares the cores out. RK3588: screen 4; playing 5-7;
  filming 5-7; both: sound 6-7, camera 5 and 0-3; app screens 0-4; everything else 0-3. Fewer than two fast cores: as before. Setting `focus`;
  fields `doing`, `doing_why`, `ui_cores`, `sound_cores`, `camera_cores`; event `focus.changed`.
- **DR-GUARD-21** (R-GUARD-21) `findFamily` adds the children: of synos-video the role video, of its `--worker` background, of an app
  none. `aside` gives a thread without a role its own scheduling on the small cores; the shell's may use the screen's core too. Children are not in `threads`.
- **DR-GUARD-22** (R-GUARD-22) `Guard::focus` holds threads, governors and `/dev/cpu_dma_latency` through the same Keeper as Live
  mode; `held()` is either. What is denied is not an error; `rt_reason` and `check` say what is missing.
- **DR-GUARD-23** (R-GUARD-23) `Keeper::threads` writes all old values in ONE file write before the first change. A thread that started
  after `begin` on cores the guard has given out counts as having had all. `rt::beginWork` opens all cores to a thread and
  names it, since the guard finds it only at its next look.

## Rights and measuring

- **DR-GUARD-15** (R-GUARD-15) [`../share/README.md`](../share/README.md) lists the files, what each gives, and what is verified.
- **DR-GUARD-16** (R-GUARD-16) `rt::needFifo`, `needNice`, `refusedAnyway` make the texts. The limits quoted are those of the thread's own
  process, where the kernel looks. `rt_granted` (`realtimeAllowed`, `src/Doctor.cpp:11`): the limit must allow priority 80, then one
  short-lived thread really asks, because `RT_GROUP_SCHED` can refuse all the same. It is found out once, at the start.
- **DR-GUARD-17** (R-GUARD-17) `examine` (`src/Doctor.cpp:20`): kernel_rt, rtprio, memlock, nice, governor, thermal, swap, isolated_cores,
  usb_autosuspend, idle_states, then a `summary` line. The command succeeds whatever it finds.
- **DR-GUARD-18** (R-GUARD-18) `measureJitter` (`src/Jitter.cpp:31`): one thread, `clock_nanosleep` to absolute times, 1000 µs apart by default,
  1 µs bins up to 20 ms. `p99_us` is the upper edge of its bin. Periods slept through are in `missed`, not in the
  latencies. It runs beside the service and ends with `jitter.done`; with `--once` it is the reply. Without real-time
  priority the kernel's 50 µs timer slack is part of the figure.
- **DR-GUARD-19** (R-GUARD-19) Declared with `Service::query`: `check`, `threads`, `sample`, `measure jitter`, `measure stop`.
  `live` and `apply` are commands, and so is `set`.
