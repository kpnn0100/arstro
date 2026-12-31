# Terminal — requirements (as-built tier)

- **DR-TERM-1** (R-TERM-1, 2) `model/Remote.*`: `$XDG_RUNTIME_DIR/arstro-remote[-<slot>].sock`, looked for every 2 s, connected again every second.
  Frames as in the remote's `protocol.py`; `term.attach since=` and the output's offset join the old and the new. `gap` begins a new screen.
  A program's question is answered only when it is new and nobody else watches.
- **DR-TERM-2** (R-TERM-3) `model/Screen.*`, 3000 old lines for each shell; a line is not wrapped anew when the width changes.
- **DR-TERM-3** (R-TERM-4) `model/Keys.*` turns `ctrl-c`, `up`, `f5` into bytes. Key row: `view/Bars.h`; a held arrow repeats.
- **DR-TERM-4** (R-TERM-5, 7) `view/TerminalView.h`. The size is sent 120 ms after the keyboard's place is settled, and again on a touch or a key.
- **DR-TERM-5** (R-TERM-6) `main.cpp`. At the start the newest shell is shown; with none, one is opened. Letters 11, 13, 15 or 18 dp, kept in
  `$XDG_CONFIG_HOME/synos/terminal.conf`.
- **DR-TERM-6** Suites `synos_terminal_model` and `synos_terminal_live` (the real shell and app on `tests/remote.py`, a stand-in with a real bash).
  `SYNOS_TERMINAL_DIR` names another place for the sockets; `SYNOS_TERMINAL_TRACE` a file that gets the screen, for the test only.

Not built: selecting and copying text.
