---
name: arstro.solaris.control
description: Use to DO things in Solaris, the Arstro DAW, through its MCP server — make or open a song, add instruments, samples, notes, patterns and clips, set any device parameter or mixer value, route strips, add sends and side chains, add effects (Prism, Entangle, Venturi, True Position, scanned VST3 plugins), write automation and formulas, place markers, save, render and measure. Drives the song with the three Solaris MCP tools (solaris_api, solaris_run, solaris_state) — either a private song of its own (server `solaris`) or the song open in the user's window (server `solaris-window`, one undo step a line). Never edits product code. Invoke for "in solaris, add …", "make a song", "put a reverb on the vocal", "set the bass cutoff", "render the song", "control solaris", "use the solaris mcp", "/arstro.solaris.control".
---

# arstro.solaris.control — Solaris, driven through its MCP tools

**What this is for:** working IN Solaris the way the user would with the mouse, but in command lines: a song made or
changed, then saved, rendered and checked. **What it is not:** changing Solaris itself — a missing command, a wrong
sound, a crash is `arstro.solaris.implement` (to build) or `arstro.solaris.debug` (to investigate).
For a melody load `arstro.solaris.compose.melody` first; for a patch or a sound, `arstro.solaris.sound.design`.

## 1. The tools, and which song they touch

| tool | does |
|---|---|
| `mcp__solaris__solaris_api` | the generated API document: every command and its grammar, every address, every device parameter with its unit and range. ~40 KB — call it once per task, or read `apps/solaris/docs/API.md` and grep the verbs you need |
| `mcp__solaris__solaris_run` | runs lines (one per line, `#` comments) in order, **stopping at the first refusal**; returns what they printed (a new node's id FIRST, then `made: …`) and the events they caused |
| `mcp__solaris__solaris_state` | the whole model as JSON (`stable=true` for a diffable dump) — strips, devices and their parameters, clips, patterns, automations, markers |

Two servers, two songs (`.mcp.json`):

| server | the song | when |
|---|---|---|
| `solaris` | a **private** song inside `solaris-cc mcp` — the user does not see it; it lasts as long as the server | scripted work, a song to render, experiments, tests |
| `solaris-window` | **the song open in the user's window** (`solaris-cc mcp --attach $XDG_RUNTIME_DIR/solaris.sock`, R-MCP-2) — the user watches every change and each line is one step of the window's undo | "do it in my Solaris", live edits while they listen |

`solaris-window` needs the window started with its socket: `build/apps/solaris/solaris --control
$XDG_RUNTIME_DIR/solaris.sock [song.slp]`. Its tools are named `mcp__solaris-window__…`. If they are missing, the server
was not attached (tell the user the start line; a change to `.mcp.json` takes a Claude Code restart). Never start a
window yourself on the user's display (`:1`) — they start it.

## 2. The loop

1. **Know the grammar** — `solaris_api` (or grep `API.md`), and `apps/solaris/docs/AGENTS.md` for how a whole song is
   written (ids, notation, arrangement, mixing). Never guess a verb or a parameter name: the grammar refuses unknowns and
   names the nearest, but a guess wastes a round.
2. **Know the song** — `solaris_state` (or `ls` / `show <id>` in `solaris_run`) before touching it: the ids that exist,
   each device's type and non-default parameters. In the window's song, the user may have changed things since you last
   looked — read again before an edit.
3. **Act in batches** — one `solaris_run` with many lines. Each GESTURE is one line (R-BROWSE-3): `clip add
   --instrument pulsar …` makes the strip, its device, its pattern, its lane and the clip at once. Read the ids from the
   output (`ac_3` then `made: strip=ch_4 device=dv_5 pattern=pt_2 lane=ln_3`) and use them in the next batch. Ids are
   allocated in order and never reused (a new song holds `mx_1`, `mx_2`, `ch_1` Main, `prt_1`).
4. **On a refusal** — the batch stopped AT that line; the lines before it landed. Read the reason (it names the nearest
   valid words), fix that line, run only the rest.
5. **Check** — `show <id>` / `get <address>` / `solaris_state`, and by ear's proxy: `render --out <wav>` (a range:
   `--from`/`--to` beats) then measure it (peak, RMS per section, a spectrum) — never call a sound right unheard; say what
   was measured.
6. **Save** — `project save` (a private song must be saved to a path to outlive the server; the window's song is the
   user's — save only when they ask or the task is a finished edit they asked for).

## 3. Recipes (verify each verb in the API before use)

```
project new <path.slp> --bpm 128 --name "Title"        # private song; `project open <path>` for an existing one
clip add --instrument pulsar --at 0 --length 16          # a synth: strip + device + pattern + lane + clip
notes add pt_1 "C4@0:1:100 E4@1:1 G4@2:2"                # many notes, ONE edit (C4 = 60)
pattern steps pt_2 --pitch 36 "x...x...x...x..."         # a step row
strip add --kind instrument --instrument drumfactory --sample <file.wav> --name Kick   # a one-shot sampler
clip add --src <file.wav> --at 8 --in 0.0 --out 4.2      # an audio clip (its own strip, R-MIX-2)
set dv_1.filter.cutoff=900 dv_1.filter.mode="lowpass 12" # any device parameter, in its unit; quote a value with a space
strip add --kind bus --name Reverb --mixer mx_2           # a bus; `route ch_3 --to ch_5`; `send add ch_3 --to ch_5 --gain -6`
device add ch_5 --type entangle                          # effects: prism, entangle, venturi, trueposition
plugins scan  /  strip add --kind instrument --plugin <id|name>   # another maker's VST3 (R-VST-6)
send add ch_2 --to ch_6 --sidechain                       # a key into ch_6's compressor (its Side chain switch on)
set ch_3.gain=-4 ch_3.pan=-0.2                            # mixer values: gain dB, pan −1…1
auto add --name Sweep --min 0 --max 1 --length 16 ; auto point add au_1 --at 0 --value 0 ; clip add --auto au_1 --at 32
set dv_1.filter.cutoff==200+4000*au_1                     # `==` binds a formula (automations, beat, bar, ch_1.level …)
marker add Drop --at 64 --length 32
project save ; render --out <mix.wav>
```

A long song: write the lines to a file and run them in batches of a few hundred, or use `solaris-cc --script <file>`
(same grammar, no MCP) when the song is generated by a script — `music/sugaryside-solaris/build_slp.py` is an example of
a generator that drives `solaris-cc shell` and reads ids back.

## 4. Rules

- **The grammar is the only way in.** Never hand-edit a `.slp`; regenerate it from its script or change it with lines.
- **The user's window is theirs.** On `solaris-window`, say what you will change before a large edit, keep each step one
  line (one undo), and never close, save over or discard their song unasked.
- **Measure, don't claim.** A render's numbers are evidence; "it sounds good" is the user's word, not yours.
- **Keep work local** — songs, renders and pages stay on this machine; nothing published.
- **A missing capability is not worked around in the song** (a fake effect, a sample standing in for a synth): say it
  is missing and name `arstro.solaris.implement`.
