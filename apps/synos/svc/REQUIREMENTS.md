# synos_svc — requirements (intent tier)

The library every synos service is built on. It exists so R-SYNOS-10 ("one shape for every service")
is one piece of code and not five copies of a description. Normative: *shall / must / may not*. Ids
are stable, never renumbered, never reused. What the code does today is in
[`docs/requirements.md`](docs/requirements.md) (`DR-SVC-n`). Status is only in
[`../docs/PROGRESS.md`](../docs/PROGRESS.md).

Serves R-SYNOS-9 (any Linux, no root) and R-SYNOS-10 (one shape), and `arstro.rule` §1 and §5.

## R-SVC — One shape for every service — 2026-12-28

### The tables

- **R-SVC-1** A service **declares** its commands (name, arguments, help), events (name, fields),
  model fields (name, type, unit, whether left out of the stable dump), lists of like things
  (devices, routes, jobs) and settable keys (type, range, legal values, default). An argument, an
  event field, a model field and a key are described by the same type. These tables shall be the
  **only** source for parsing, formatting, the dumps and the API document. There may be no way to
  add a command, a field or a key that the document does not show.
- **R-SVC-2** Input that is not understood is **rejected by name**, never accepted quietly
  (`arstro.rule` §5): an unknown command, flag or key, a missing or extra argument, a key given
  twice, a wrong type, a number out of range, a value that is not one of the legal ones. The error
  names the offender; for a value with a legal list it gives the list.
- **R-SVC-3** The text grammar is the shell's: `verb words args key=value --flag`, a value with a
  space in "double quotes". Formatting a parsed command and parsing it again gives the same command.
  A line break inside a value shall survive the line protocol.
- **R-SVC-4** What the author gets wrong is caught too: a bad table (a name used twice, a default
  outside its range) stops the service before it starts, naming the entry; an event that does not
  match its table is not sent and is reported as an `error` event.

### What every service has for free

- **R-SVC-5** `api [--json]`, `state [--full]`, `get <key>`, `set <key>=<value> ...`, `watch`,
  `ping`, `version`, `help`. A service may not redefine them.
- **R-SVC-6** `set` is **all or nothing**: one bad pair and no key changes, no event is sent.
- **R-SVC-7** A rejected command gives an error reply **and** an `[evt] rejected …` event **and**
  stays in the model as `lastError` until a command that changes something succeeds. Reading the
  state must not clear it, or a front end that was not listening could never find it.
- **R-SVC-8** The stable dump (`state`) leaves out exactly the fields declared as depending on
  *when* it was taken; `state --full` prints everything; `get` reads either kind.
- **R-SVC-9** The API document has two forms, Markdown and JSON, printed without starting the
  service. The committed copy is compared by a ctest that fails on drift.

### The socket

- **R-SVC-10** A service listens at `<runtime dir>/<name>.sock`. The runtime dir is
  `$SYNOS_RUNTIME_DIR`, else `$XDG_RUNTIME_DIR/synos`, else `/tmp/synos-<uid>`, made with mode 0700.
  The shared fallback in `/tmp` must belong to this user and be closed to others, or it is refused.
  A path that does not fit in a socket address is refused with an error that says so.
- **R-SVC-11** The socket file of a dead process is replaced. A second copy of a live service is
  refused with "already running". Two copies started at the same moment must not both win. A path
  that holds something other than a socket is never deleted.
- **R-SVC-12** One request line gives zero or more payload lines and then one line that says it
  succeeded or failed. No payload, whatever it contains, may be mistaken for the end of a reply or
  for an event.
- **R-SVC-13** Many clients at once. **No client may make the service wait**: one that does not read
  is bounded in memory, and a watcher that falls too far behind is dropped with an event.
- **R-SVC-14** Commands run on the service's one thread, so an author needs no lock. Worker threads
  hand results in through a thread-safe `post`.
- **R-SVC-15** It works inside a loop the author owns (file descriptors + a step) and as a complete
  loop with periodic ticks and a clean end on SIGINT and SIGTERM.

### The client

- **R-SVC-16** One client class for the CLI, the MCP server, the shell and the apps: run a line and
  wait, with a timeout; or send lines and receive events without ever blocking, from a frame loop.
  It connects when it needs to, comes back after the service restarts and asks for events again.
- **R-SVC-17** A command whose fate is unknown (the connection broke, the time ran out) is reported
  as failed and is **never sent twice** by the library. A late reply may not be taken for the reply
  to another command.

### Settings on disk

- **R-SVC-18** The settable keys are kept as text in `$XDG_CONFIG_HOME/synos/<name>.conf` (else
  `~/.config/synos/`), written beside, synced and renamed, so the file is never half written. An
  unknown key or an illegal value in it is reported and ignored, never fatal.
- **R-SVC-19** A slider being dragged must not write the disk at every step.

### The program

- **R-SVC-20** A service's `main` is a few lines. The same options for every service: `--socket`,
  `--root`, `--foreground`, `--version`, `--api [--json]`, `--once "<line>"`. A test that uses
  `--root` or `--once` must not read or write the user's own settings.
- **R-SVC-21** The library depends on libc and threads only, and builds alone as well as inside the
  repository. A service is added with one CMake call, its drift test with another.
- **R-SVC-22** The guide for authors is a real service that is built and tested here, so it cannot
  go out of date.
