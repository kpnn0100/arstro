# synos-cc and its MCP server — requirements (as-built tier)

What the code contractually does **today**. An entry is current or it is a bug. Each cites its intent in
[`../REQUIREMENTS.md`](../REQUIREMENTS.md). Anchors are a file and a symbol, so they survive an edit above them.

## The command line

- **DR-MCP-1** (R-MCP-1) `Services::scan` lists `*.sock` in `svc::runtimeDir()`; only real sockets count, and
  `shell-apps-*` is left out because that is the shell's frame socket for app processes. `Services::find` sends
  `ping` and `version` to all of them at once and waits 1 s at most; one that answers `ping` is running. `synos-cc services` prints `service name= answers= version=` or `reason=`. — `cli/Services.cpp`
- **DR-MCP-2** (R-MCP-2) `synos-cc <service> <line…>`: the payload on stdout, `error: …` on stderr; exit 0 ok, 1 refused or
  not running, 2 wrong usage. `joinWords` takes one argument as the whole line and quotes several: `key=value` as
  `key="value"` where needed, any other word as a value. 5 s at most. `<service> watch` prints events without a prefix and
  goes on over a restart. The words `services api state watch mcp run send help` are the program's, so a service of such a name
  is reached through `synos_run` only. — `cli/main.cpp`
- **DR-MCP-3** (R-MCP-3) `Services::api`: Markdown is the documents one after another; JSON is
  `{"app":"synos","services":{"<name>":{"running":bool,"api":{…}|"reason":"…"}}}`. The shell's document is always in it, from the
  program itself when no shell runs. `Services::state` prefixes each line with the service; a service that cannot be read
  gives `<name> error: …` in place and exit code 1.
- **DR-MCP-4** (R-MCP-4) The shell has no `get`. `Services::run` sends the word as it is; only when the
  shell answers *unknown command* does it answer from the `state` dump. `Services::document` joins the shell's `commands` and `verbs` into one list with
  `readsOnly`; a command that does not say counts as changing. `synos-cc shell api [--json]` prints the shell's own document,
  byte for byte, with or without a shell running.
- **DR-MCP-5** (R-MCP-5) `run` and `send` are unchanged.

## The MCP server

- **DR-MCP-6** (R-MCP-6) `mcpMain` registers the tools on `core/Mcp`'s `Server` and serves with `serveStdio`. A thread reads the
  services' sockets every 50 ms between calls, and looks for new services once a second; one mutex covers it and the tool
  calls. SIGTERM and SIGINT put `/dev/null` in place of stdin, so the server ends the way it does when the client leaves. —
  `mcp/Tools.cpp`
- **DR-MCP-7** (R-MCP-7) Eight tools: `synos_api synos_run synos_state synos_watch synos_screen synos_camera_frame synos_measure
  synos_app`, in [`TOOLS.md`](TOOLS.md). `picture` makes a private directory in the runtime directory, has the service
  write a PNG there (`shot <file>` for the shell; `frame <file> [source=]` for `video`, in the form its document gives),
  waits for a file that begins and ends as a PNG does (4 s; for `video` 10 s, because a source may have to start first and
  the service gives it 6 s), returns it as an image and removes the directory. When `frame.failed` names the file, the
  answer is that event's reason, at once.
  `synos_app close` finds the task of the app in the shell's state.
- **DR-MCP-8** (R-MCP-8) `runLines` echoes each line with its reply. On a refusal the result is an error that begins
  `refused at line <n>: <line>` and counts the lines not run. Events are gathered for 50 ms after the last line.
- **DR-MCP-9** (R-MCP-9) `Agent` keeps 2000 events and returns 500 at a time, both with a note of what is missing. An event is
  returned once, by `synos_run`, `synos_measure` or `synos_watch`. `until` compares the beginning of the event, without the service name.
- **DR-MCP-10** (R-MCP-10) Every failure of `svc::Client` is the tool's error text: *not running*, *the connection was lost*,
  *no answer in time; the command may still have run*. A line is never sent twice.
- **DR-MCP-11** (R-MCP-11) `synos-cc mcp --tools [--json]` prints the catalogue without looking for any service;
  `synos_mcp_tools_doc` compares, the target `synos-cc-tools-doc` writes.

## Limits

- **DR-MCP-12** (R-MCP-12) `Services::hello` sends the shell `agent attach` on every new connection; `~Agent` sends
  `agent detach`. `Services::mark` puts what the running shell's own document gives as `origin.marker` (`--origin agent`) in front of every
  line to it; a shell without one gets the plain line. The other services have no word for an agent and are told nothing.
  A line from a tool that begins with `agent` or `--origin` is refused.
- **DR-MCP-13** (R-MCP-13) `Agent::run` is the way every line of a tool goes, except the shell's `shot` and the merged `api` and `state`, which
  only read. `Services::isQuery` matches the longest command name of the document and returns its `readsOnly`; an unknown command
  or a backslash in the line is not a query. Otherwise `Agent::refusal` asks the shell for `state` and reads `live`. With no shell
  running there is no Live mode, unless this server last saw it on. A shell that is there and does not answer in 1.5 s refuses. —
  `mcp/Agent.cpp`
- **DR-MCP-14** (R-MCP-14) `--read-only`: `error: read-only — this server was started with --read-only: <service> <line>`.
- **DR-MCP-15** (R-MCP-15) `--rate <n>`, 30 by default, 0 for none: changing lines sent in any one second. The one over it is refused, not
  delayed.
- **DR-MCP-16** (R-MCP-16) `Agent::log` writes `agent.command service= line= result=` or `agent.refused …` to stderr as `[evt] …` and, with the
  time, to `$XDG_STATE_HOME/synos/agent/agent.log` (mode 0600; at 1 MiB it becomes `agent.log.1`).
