# synos-cc and its MCP server — requirements (intent tier)

One command-line front end over every synos service, and the same thing again for an agent. Normative:
*shall / must / may not*. Ids are stable, never renumbered, never reused. What the code does today is in
[`docs/requirements.md`](docs/requirements.md) (`DR-MCP-n`). Status is only in
[`../docs/PROGRESS.md`](../docs/PROGRESS.md).

The founder, 2026-12-28: *"make sure it have mcp server built in as if there will be agent doing it
all"*. Serves R-SYNOS-4 (the MCP server), R-SYNOS-10 (one shape) and `arstro.rule` §1 and §5.
The code is in `../cli/` (what both front ends need, and the program) and here (what only an agent needs).

## R-MCP — One door to the whole device — 2026-12-28

### The command line

- **R-MCP-1** The services are **discovered**: the control sockets in the runtime directory, and a
  `ping`. No list of services may be in the code, so one that is added later is reached with no change
  here. A socket nobody answers on is shown as not answering, never hidden and never waited on for long.
- **R-MCP-2** `synos-cc <service> <line>` runs one line against one service through that service's own
  grammar, prints its reply, and exits non-zero when it was refused. A service that is not there is
  refused by name, and the error lists those that are.
- **R-MCP-3** `services`, `api`, `state` and `watch` without a service are the same four things merged:
  each line says which service it is from, and `api --json` is one document. One service that fails
  must not hide the others.
- **R-MCP-4** The shell is one more service, called `shell`. Where its socket speaks an older grammar the
  difference is made up on this side, in one place, and disappears by itself once the shell answers.
- **R-MCP-5** `synos-cc run` and `synos-cc send` keep working as they were.

### The MCP server

- **R-MCP-6** `synos-cc mcp` serves the device on `core/Mcp` over stdio. It holds **no behaviour of its
  own**: every tool sends a line a person could type, and an argument a tool did not declare is refused
  by name.
- **R-MCP-7** The tools: the API document, running lines, the model, events, the screen as an image, a
  camera frame as an image, measurements, and the apps (list, open, close). A picture is returned as a
  picture, never as a path.
- **R-MCP-8** A run of several lines stops at the first refusal, names that line, and says which lines
  were not run. The events that came while it ran are returned with it.
- **R-MCP-9** Events are kept between calls, so an agent can act and then ask what happened. The store is
  bounded, and what was lost from it is said.
- **R-MCP-10** A service that is absent, hangs or dies during a call gives a tool error that says so. The
  server goes on, and reaches the service again when it is back.
- **R-MCP-11** The tool catalogue is generated from the registered tools, committed, and a test fails when
  the two differ.

### Limits on an agent

- **R-MCP-12** The server says to the shell that an agent is here when it starts and when it ends, and
  again after the shell restarts. The agent cannot take that mark off itself.
- **R-MCP-13** While Live mode is on, the agent may look and measure and **change nothing, on any
  service**. A line passes only when the service's own API document marks its command as reading only;
  anything not known to be a query counts as a change. The refusal names the line. The shell is asked
  before every changing line, so releasing Live mode takes effect at once. When the shell is there but does not say, or it
  went away while Live mode was on, the answer is no.
- **R-MCP-14** `--read-only` does the same always.
- **R-MCP-15** Changing lines are limited to a settable number a second. The limit is set where the server
  is started; no tool can change it.
- **R-MCP-16** Every changing line the server sends, and every one it refuses, is one event line on stderr
  and in a log file the user can follow. The log is bounded in size.

### Not in this build

- *(open)* **Asking on screen before** deleting, installing or shutting down, and **pairing** a computer
  for access over the network (both on the design page): each needs the shell. Until then the way in from
  another computer is ssh, which is the device's own login.
