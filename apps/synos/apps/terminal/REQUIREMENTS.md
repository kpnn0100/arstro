# Terminal — requirements (intent tier)

The founder, 2026-12-29: *"add terminal app, link directly to arstro remote terminal so that all terminal can continue using
remote"*. Normative: *shall / must / may not*. Ids are stable. As built: [`docs/requirements.md`](docs/requirements.md).

- **R-TERM-1** The app has no shells of its own. It shows the shells of every **Arstro Remote** that runs for this user, over its local
  socket. One that was begun in the web page or on the phone goes on here, and the other way round.
- **R-TERM-2** A connection that breaks is made again by itself, and nothing that was said meanwhile is lost or shown twice. With no
  remote running the page says so.
- **R-TERM-3** It is a terminal of the kind `xterm-256color`: colours, wide and combined letters, a program's own screen, the title, mouse.
- **R-TERM-4** All keys can be typed: with the keyboard on the screen, a row of keys that lacks there (Esc, Tab, Ctrl, Alt, arrows, …), or a
  real one. Ctrl and Alt of the row hold for the next key.
- **R-TERM-5** A finger scrolls the old lines and they run on (R-SDK-7); new output does not move who reads them; typing goes back to the
  end. In a program with its own screen the finger is its wheel.
- **R-TERM-6** A tab for each shell, one to open another, and closing asks first, because it ends for everybody.
- **R-TERM-7** The shell gets the size of the screen it is used on; what another screen made wider is shown whole, smaller.
- **R-TERM-8** What is typed and shown is in no log and no event.
