# synos_svc — requirements (as-built tier)

What the code contractually does **today**. An entry is current or it is a bug. Each cites its intent in
[`../REQUIREMENTS.md`](../REQUIREMENTS.md). Anchors are `file:line`, with the symbol so they survive an edit.

## Tables and text

- **DR-SVC-1** (R-SVC-1) `Spec` holds commands, events, model fields, lists and settings, all made of `Field`
  (`include/svc/Spec.h`). `Service::command/query/event/field/list/setting` are the only way in, and each
  takes the table entry and its function together. `parseCommand` (`src/Codec.cpp:131`), `makeEvent`
  (`src/Codec.cpp:269`), `Service::state` (`src/Service.cpp:590`) and both documents read that one `Spec`.
- **DR-SVC-2** (R-SVC-2) `checkValue` (`src/Spec.cpp:66`) checks type, range and legal values and gives the
  canonical text. `parseCommand` matches the longest command name and refuses: an empty line, an open quote, an
  unknown command (naming those that share the first word), an unknown flag, an unknown key (naming the legal
  ones), an extra, missing or repeated argument, a word without `=` after `set`. An unquoted `word=…` is
  always read as a key and an unquoted `--word` always as a flag.
- **DR-SVC-3** (R-SVC-3) `formatCommand` is the inverse of `parseCommand`. `quoteValue` quotes an empty value, and
  one with a space, a tab, `"`, `=`, a line break or a leading `--`. Inside quotes `\n`, `\r`, `\t` are the control
  characters and any other `\x` is `x`. Numbers are written with the fewest digits that read back the same, without
  an exponent from 1e-5 to 1e15. `nan` and `inf` are not numbers.
- **DR-SVC-4** (R-SVC-4) `checkSpec` (`src/Spec.cpp:137`) finds repeated and unusable names, a name shared by a
  model field, a setting or a list, a default its own field refuses, an empty choice or range, and an impossible
  order of arguments. `Service::start` and `--api` stop on any of them. A wrong `emit` sends `error` instead; a
  wrong value in the model is still printed and is reported once until `lastError` is next cleared
  (`src/Service.cpp:162`).

## Free commands

- **DR-SVC-5** (R-SVC-5) The `Service` constructor declares `api state get set watch ping version help`, the events
  `rejected error setting.changed setting.ignored client.dropped` and the field `lastError`, in the same tables
  (`src/Service.cpp:423`). A second declaration is caught by `checkSpec`. `get` on a list prints its rows.
  `watch` without a connection (`run()`, `--once`) is refused.
- **DR-SVC-6** (R-SVC-6) `Impl::change` (`src/Service.cpp:229`) gets pairs that are all legal, drops those that change
  nothing, asks the `onSet` hook, and only then stores them and sends one `setting.changed` for each. `Service::set`
  takes the same path but does not send `rejected`.
- **DR-SVC-7** (R-SVC-7) `Impl::execute` (`src/Service.cpp:129`) is the one place a line runs. A refusal, by the
  parser, by the handler or by an exception from it, goes through `reject` (`src/Service.cpp:149`): `lastError`,
  then the event (the line is cut at 200 bytes there). Success of a `command` clears `lastError`; of a `query`, not.
- **DR-SVC-8** (R-SVC-8) `state` prints model fields, list rows, then `setting` lines. `transient()` fields, in the
  model and in lists, are printed by `state --full` and `get` only.
- **DR-SVC-9** (R-SVC-9) `apiMarkdown` (`src/ApiDoc.cpp:58`) and `apiJson` (`src/ApiDoc.cpp:164`).
  The version is not in them, so a release does not change the document. JSON keeps the shell's keys (`name`,
  `args`, `fields`, `help`) and adds `params`, the typed list. `cmake/ApiDoc.cmake` compares or rewrites.

## Socket

- **DR-SVC-10** (R-SVC-10) `runtimeDir` (`src/Paths.cpp:19`); an empty variable counts as unset.
  `$SYNOS_RUNTIME_DIR` is the directory itself, with no `synos/` added. `trustRuntimeDir` (`src/Paths.cpp:52`)
  refuses a `/tmp/synos-<uid>` that is a link, someone else's or open to others, in the service and in the
  client. `Service::listen` (`src/Service.cpp:654`) refuses a path over 107 bytes, and sets the socket to 0600
  before it accepts. A path given with `--socket` must be in an existing directory.
- **DR-SVC-11** (R-SVC-11) `listen` takes `flock` on `<path>.lock`, which the kernel frees at any death, then tries
  the socket file: it answers → "already running"; `ECONNREFUSED` → it is replaced; not a socket → refused, untouched.
  The end removes the socket file only if it is still this service's own. The lock file stays.
- **DR-SVC-12** (R-SVC-12) `encodeReply` (`src/Codec.cpp:299`) and `decodeLine` (`src/Codec.cpp:319`).
  The exact protocol is in [`../README.md`](../README.md#the-wire). A reply is queued whole, so an event cannot be inside one.
- **DR-SVC-13** (R-SVC-13) Sockets never block. `runLines` (`src/Service.cpp:296`) runs at most 32 lines of one
  client in a turn and none while 256 KiB (`setClientLimit`) wait to be sent; then that client is not read either.
  `sendEvent` (`src/Service.cpp:280`) ends a watcher over the limit, not counting replies it asked for. A line over 64 KiB
  ends the connection. 64 clients; the next gets `error: too many clients`. When descriptors run out, accepting
  rests for 1 s.
- **DR-SVC-14** (R-SVC-14) `post` (`src/Service.cpp:542`) queues under a mutex and wakes the loop by
  `eventfd`; `step` runs the queue in order. The queue has no limit. `stop` is the other call for any thread.
- **DR-SVC-15** (R-SVC-15) `step` (`src/Service.cpp:742`) waits, then runs posts, the author's descriptors, clients, new
  connections, ticks and a due save. `fds` + `timeoutMs` + `step(0)` serve a foreign loop. A late tick is skipped, not
  repeated. `serve` handles SIGINT and SIGTERM and puts the old handlers back; one service per process may do so.
  An exception from a post, a tick or a descriptor becomes an `error` event. `finish` gives pending replies 200 ms.

## Client

- **DR-SVC-16** (R-SVC-16) `Client` (`src/Client.cpp`). `run` waits; `send`, `watch` and `poll` do not. It retries every 250 ms
  while `poll`, `wait` or `send` is called. `run` tries at once, and first notices a service that restarted since
  the last call. After each connection it sends `watch` again if events are wanted; `connections()` goes up.
  Callbacks run from `poll`, `wait` or `run` only, never from `send`.
- **DR-SVC-17** (R-SVC-17) `drop` (`src/Client.cpp:68`) fails everything unanswered and sends nothing again. `expire`
  (`src/Client.cpp:163`) fails a late command but keeps its place, so its reply is taken and thrown away.
  At most 256 commands may wait.

## Settings and program

- **DR-SVC-18** (R-SVC-18) `saveSettings` (`src/Settings.cpp:57`) writes `<file>.new`, `fsync`s, renames and syncs the
  directory. Only keys that differ from their default are written. `loadSettings` (`src/Settings.cpp:15`) lists unknown
  keys, illegal values and other lines; each becomes a `setting.ignored` event. **They are gone from the file at
  the next save.** A file that cannot be read leaves the defaults in force and is never written over.
- **DR-SVC-19** (R-SVC-19) A change is written 0.5 s after the last one, 5 s after the first at the latest, and at
  the end (`src/Service.cpp:33`). A failed save is an `error` event; the values stay in force. A power cut can lose
  the last half second.
- **DR-SVC-20** (R-SVC-20) `serviceMain` (`src/Main.cpp`): declare, listen, load the settings, `onStart`, `serve`, `onStop`. The
  socket is first, so a second copy is refused before it touches a device. Exit codes 0, 1 (refused, could not
  start), 2 (options). `--root` moves the settings file to `<root>/config/synos/` and is handed to the author; it
  does not move the socket. `--once` calls `onStart` and `onStop`, uses no socket, and uses a settings file only with
  `--root`. `--foreground` prints events; without it only `error` and `setting.ignored` go to stderr. The program never
  puts itself in the background.
- **DR-SVC-21** (R-SVC-21) libc and threads only; the floating-point `<charconv>` needs GCC 11 or newer. `synos_svc` is static and not
  installed. `synos_add_service` and `synos_add_api_doc_test`: `cmake/SynosService.cmake`.
- **DR-SVC-22** (R-SVC-22) `synos-echo` (`tests/echo`) is the README's example. `synos_svc_echo_api_doc` guards its document
  and `synos_svc_drift` checks that an edited or missing document fails and that the README's copy is the built file.

## Tests

| ctest | proves |
|---|---|
| `synos_svc_codec` | round trip, every refusal by its text, numbers, events, wire escape, bad tables |
| `synos_svc_service` | free commands, stable dump, `set` all or nothing, three traces of a refusal, document = tables, posts, ticks, descriptors |
| `synos_svc_socket` | exact bytes, two clients and a watcher, a stalled watcher, a client that does not read, who may listen, ten starting together, the runtime dir |
| `synos_svc_client` | nobody there, restart, late reply, callbacks, `State` |
| `synos_svc_settings` | kept between runs, bad lines, never half written, a failed save |
| `synos_svc_program` | options, `--once`, `--root`, second copy, SIGTERM |
| `synos_svc_echo_api_doc`, `synos_svc_drift` | the committed document, and that the check can fail |
