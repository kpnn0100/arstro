# synos-guard — requirements (intent tier)

The real-time guard: it gives each thread its priority and cores, sets the processor speed, runs the
machine's side of Live mode, and measures. Its numbers feed Monitor and Settings. Normative: *shall /
must / may not*. Ids are stable, never renumbered, never reused. What the code does today is in
[`docs/requirements.md`](docs/requirements.md) (`DR-GUARD-n`). Status is only in
[`../docs/PROGRESS.md`](../docs/PROGRESS.md) (S1.4).

Serves R-SYNOS-7 (part of the core system), R-SYNOS-9 (no root; a missing privilege is reported) and
R-SYNOS-10 (one shape, on `svc/`). The accepted design is `../docs/synos/`: the thread table, *Live and
real time* in Settings, and Monitor.

## R-GUARD — 2026-12-28

### Reading

- **R-GUARD-1** It publishes CPU use (total and per core), load, memory, free disk space for the media
  directory, temperatures by name, throttling, frequency and governor per frequency policy, whether the
  kernel is PREEMPT_RT, what the user's limits allow, isolated cores, and which cores are fast and small.
  Only `/proc`, `/sys` and `statvfs` are used, so it works on any Linux machine.
- **R-GUARD-2** A source that is missing or cannot be read leaves **its own** field empty. It never stops
  the service and never becomes a zero that looks like a measurement.
- **R-GUARD-3** Sampling runs on a timer whose period can be set, and a `stats` event is sent at a lower
  rate. Percentages come from two samples.
- **R-GUARD-4** `--root <dir>` puts `/proc`, `/sys`, `/dev` and the guard's own files under `<dir>`. With it
  **no real thread and no real file of the machine may be changed**: process ids in a fake tree are
  numbers of somebody else's real processes.

### Roles

- **R-GUARD-5** The design's thread table is data in one place, `include/rt/Rt.h`, used by the guard and by
  every unit that promotes its own thread. Roles: interrupt FIFO 90, audio FIFO 80, clock FIFO 75, MIDI
  and control FIFO 70, compositor FIFO 20, video normal but raised, apps normal, background idle.
- **R-GUARD-6** Two fast cores are kept for audio where the machine has them, isolated cores first. A
  machine whose cores are all alike, with none isolated, keeps none. The user can choose the cores or none.
- **R-GUARD-7** `threads` shows the threads of the synos programs and the audio graph with the policy,
  priority and cores they really have beside what the table wants. `apply` gives a role to them. Only
  those threads: the guard may not touch any other process. A thread whose role is not known is listed
  and left alone; the guard never lowers a thread it does not understand.
- **R-GUARD-8** `arstro::rt` is a header with no dependency: `promote(role)`, `pinTo(cores)`,
  `lockMemory()`. Each returns whether it was granted and, if not, why. None may throw, end the
  program or leave it worse off than before the call.

### Live mode

- **R-GUARD-9** The shell owns Live mode and tells the guard `live on|off`. On: the governor goes to
  `performance`, deep idle states are held off, known threads get their role, background work is told to
  pause, and the guard itself measures less often. Each step reports granted or denied with a reason. A
  denial is normal for a user without the rights, and Live mode is then still on.
- **R-GUARD-10** Off **restores exactly** what was there before: governor (and energy preference) per
  policy, and policy, priority, nice value and cores per thread. What somebody else changed meanwhile
  belongs to them and is left, with a reason.
- **R-GUARD-11** The same restore happens when the guard ends, and at the next start after it was killed.
  So the old values are on disk **before** the first change, written whole or not at all; when they
  cannot be written, nothing is changed. After a reboot there is nothing to restore.
- **R-GUARD-12** The guard may not make a change in Live mode that it lacks the right to undo.
- **R-GUARD-13** Background work is held by asking: an event and a model list name what must pause.
  Whoever does such work obeys. The guard stops no process.
- **R-GUARD-14** Settings' *Speed* (balanced, full) is a setting here. Left at its default the guard
  leaves the governor alone.

### What the machine is for (user, 2026-12-31: *"when performing, all go to audio processing, when capturing video, all go to capturing, reserve cpu for the UI"*)

- **R-GUARD-20** The guard knows by itself what the machine is doing, without Live mode: **playing**, while an app has a thread
  named `audio:<who>`; **filming**, while synos-video's camera is on. While playing the fast cores are the sound's, while
  filming the camera's and its coders', in both they are shared out, the sound first. **One fast core is always the
  screen's**: the shell's, and the app screens'; an app's other threads may not have it. A setting turns it off or holds it on one.
- **R-GUARD-21** Meanwhile everything else of synos keeps off those cores: threads the guard does not know, what an app
  started (its agent, a command in the terminal), conversions of finished takes. This is only WHERE they run; their
  priority stays (R-GUARD-7). A program that is not of synos, nor started by one of its apps, is never touched.
- **R-GUARD-22** Choosing cores needs no right, so this works for every user. With the rights the threads get their
  priority too, the processor its full speed, and deep idle states are held off, as in Live mode.
- **R-GUARD-23** It begins at once and ends a few seconds after the work, and everything is as before (R-GUARD-10 … 12),
  also threads that were born meanwhile on the cores of their parent.

### Rights

- **R-GUARD-15** No root at run time. The files in `share/` are what the package installs so that members
  of the group `synos` have the rights; each file says what it grants, why, and what that allows.
- **R-GUARD-16** A denial names the exact missing right: which limit, its value and the value needed, or
  which file is not writable.
- **R-GUARD-17** `check` is a doctor's report: every prerequisite with pass, warn, fail or unknown, the reason
  and the fix.

### Measuring

- **R-GUARD-18** `measure jitter` measures wake-up latency the way cyclictest does (absolute sleeps; FIFO at
  the audio priority when granted) and reports min, average, p99 and max in µs, always with whether
  real-time priority was granted. It may not hold up the service while it runs.
- **R-GUARD-19** `check`, `threads` and `measure jitter` are queries: Live mode makes an agent read only, and it must
  still be able to look and measure.
