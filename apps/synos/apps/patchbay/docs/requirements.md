# synos.patchbay — requirements (as-built tier)

What the code does **today**. An entry is current or it is a bug. Each cites its intent in
[`../REQUIREMENTS.md`](../REQUIREMENTS.md). Anchors are `file:line`, with the symbol so they survive an edit.

## Files

| file | what |
|---|---|
| `src/PatchModel.*` | the services' lines in, a page out; a tap in, a command line out. No window, no socket |
| `src/MatrixView.h` | the matrix: lanes, squares, pinned names, the pan both ways |
| `src/main.cpp` | the app: three tabs, title, Save and Restore, the note under the matrix |
| `shared/ServiceFeed.h` | the services' clients, heard in `App::tick()`; Monitor uses it too |
| `shared/Parts.h` | text that cross-fades, tabs, the calm message, text shortened by whole characters |
| `shared/rig.py` | the live tests' private services, shell and finger; Monitor uses it too |

## The model

- **DR-PATCH-1** (R-PATCH-1, R-PATCH-2, R-PATCH-13) `PatchModel::page` (`src/PatchModel.cpp:341`) makes a page from the last
  `state` of `audio`, `video` or `control` alone. An event that changes a graph asks for `state` again; what a square
  shows is never set by the tap.
- **DR-PATCH-2** (R-PATCH-3, R-PATCH-5) A tap (`tap`, `:264`) sends the service's own line — `link`/`unlink`,
  `set source=`, `route add`/`remove`, `clock out add`/`remove`, `clock in set`/`clear` — and keeps a wish. The square is
  pending until the service's state agrees (`settle`, `:218`), the request is refused, or 4 s pass (`kGiveUpMs`, `:15`).
- **DR-PATCH-3** (R-PATCH-4) `error:` to the line, or `request.failed`, marks the square refused and says the service's text in
  the note and in one toast (`reply`, `:147`; `event`, `:112`). A transport error ("audio: …") is not a refusal and marks nothing. A
  removal in the graph clears the marks of its tab (`forget`, `:104`).
- **DR-PATCH-4** (R-PATCH-6) A node's square is whole when every distinct port of the narrower side is connected, and `Part` when only
  some are (`audioPage`, `:448`). Opened, its channels are lanes of their own and a tap names `node:port`. A monitor port of an output is a
  source and stands last, "what it plays". Two nodes with one name are addressed by id.
- **DR-PATCH-5** (R-PATCH-7) A remembered route without its link is a ring (`Kept`); a node that only a route knows is a dimmed lane, "away".
- **DR-PATCH-6** (R-PATCH-8) Save and Restore send `routes save` and `routes restore` and exist on the Audio tab only: synos-control
  keeps its routes by itself.
- **DR-PATCH-7** (R-PATCH-9) The clock is one row and one column (`midiPage`, `:504`); where they meet there is no square. A route with
  `mine=false` is drawn in grey as foreign.
- **DR-PATCH-8** (R-PATCH-2) Video has one column, "Capture": synos-video has `set source` and no other routing. It always has one source, so a tap on
  the chosen one only explains that (`tapVideo`, `:311`).

## The page

- **DR-PATCH-9** (R-PATCH-10) A square is 52 dp high and 92 to 200 wide with a 4 dp gap that belongs to the nearer one; names are 156 to 232 wide
  (`src/MatrixView.h:66`, `:264`). `Pan` (`:23`) moves both ways at once; a touch that stops a fling taps nothing.
- **DR-PATCH-10** (R-PATCH-14) A lane eases to its place and fades while it leaves; one that leaves cannot be tapped. A pending square breathes: the
  only thing, with a fling, that draws continuously (`animating`).
- **DR-PATCH-11** (R-PATCH-11) No service: "synos-… is not running"; a service without a graph: its reason. Tabs fade out, then in.
- **DR-PATCH-12** (R-PATCH-12) `ServiceFeed::tick` (`shared/ServiceFeed.h:66`) runs when a socket can be read and every 200 ms, and asks for
  a frame only when the model's revision moved. One thread. Idle it used 0.1 % of a core or less (2026-12-28, one run of 10 s, x86 desktop).
- **DR-PATCH-13** (R-PATCH-2) Below 520 dp of height the tabs stand beside the title. Column names have two lines at every size. Text is shortened with
  `fitted` (`shared/Parts.h`), not the kit's `ellipsize`, which cuts two-byte characters in half and so ends the frame.

## Tests

| test | what it shows |
|---|---|
| `synos_patchbay_model` | recorded lines of the real services → pages, command lines, pending, refusals, away, save |
| `synos_patchbay_view` | one frame at a time: marks, lanes, the pan, the fling, names with accents at every width |
| `synos_patchbay_live` | the real app, shell, synos-audio, synos-control and synos-clock on fake back ends; the finger's link, loop and removal asserted in the service |

Not tested: a real PipeWire graph, real MIDI devices, choosing a real camera, a touch panel.
