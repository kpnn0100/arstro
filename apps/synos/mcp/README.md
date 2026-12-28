# synos-cc and its MCP server

`synos-cc` is every synos service from one command line. `synos-cc mcp` is the same device for an agent.
Why: [`REQUIREMENTS.md`](REQUIREMENTS.md). What it does exactly: [`docs/requirements.md`](docs/requirements.md).
The tools: [`docs/TOOLS.md`](docs/TOOLS.md) (generated).

## From a shell

```sh
synos-cc services                       # which services run, and their versions
synos-cc audio help                     # what one of them understands
synos-cc audio set quantum=128          # one line against one service; not 0 when it is refused
synos-cc clock play
synos-cc clock watch                    # its events, until Ctrl+C
synos-cc state                          # every model, each line with its service in front
synos-cc watch                          # every event, the same way
synos-cc api --json                     # one document of the shell and every running service
```

One argument after the service is the line as it is. Several are quoted for you:
`synos-cc shell set device-name="Stage left"` arrives as it was meant.

## Connect an agent

The server speaks MCP over stdin and stdout. It needs no port and no password of its own.

**On the device.** Claude Code: `claude mcp add synos -- synos-cc mcp`. Any other client:

```json
{ "mcpServers": { "synos": { "command": "synos-cc", "args": ["mcp"] } } }
```

**From another computer**, over ssh. Use a key: there is nobody to type a password.

```json
{ "mcpServers": { "synos": { "command": "ssh", "args": ["-T", "me@device", "synos-cc", "mcp"] } } }
```

Log in as the user the shell runs as. The services are found in that user's `$XDG_RUNTIME_DIR/synos`, and a
login that does not set the variable looks in `/tmp/synos-<uid>` and finds nothing. Then say where it is:
`"args": ["-T", "me@device", "XDG_RUNTIME_DIR=/run/user/1000", "synos-cc", "mcp"]`.

**In this repository** the server is in `.mcp.json` as `synos`; build `synos-cc` first.

## What an agent may do

It sends the same lines you can type, and nothing else.

- **Live mode: it reads, and changes nothing.** The shell's `live` is checked before every line that is not
  known to only read. What only reads is what the service's API document says (`readsOnly`). A refusal looks like
  `error: live mode — the agent is read-only: audio set quantum=128`.
- `synos-cc mcp --read-only` does that always.
- `--rate <n>`: at most `n` changing lines in any second; 30 when not given, 0 for no limit.
- **Everything it changed, or tried to,** is one line in `~/.local/state/synos/agent/agent.log`
  (`$XDG_STATE_HOME/synos/agent/`), and on the server's stderr. Follow it with `tail -F`.

These limits hold back an agent that uses the tools. They are not a wall: an agent that also has a shell
on the device can do what its user can.

## The files

| file | what |
|---|---|
| `../cli/main.cpp` | the program |
| `../cli/Services.*` | finding the services, running a line, merging; the differences of the shell's socket; the mark on an agent's lines |
| `Agent.*` | the limits, the log, the events kept between calls |
| `Tools.*` | the tools on `core/Mcp`, the catalogue, `synos-cc mcp` |
| `tests/` | the real program against small services made with `svc/`, and against the real shell, headless |

A new service needs nothing here. If its commands that only read are declared with `query()`, an agent can use
them in Live mode; those declared with `command()` it cannot. After changing a tool, build `synos-cc-tools-doc`
and commit `docs/`.

```sh
DISPLAY= ctest --test-dir <build> -R 'synos_mcp|synos_cc' --output-on-failure
```
