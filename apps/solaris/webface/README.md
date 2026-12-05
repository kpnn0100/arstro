# webface — the page of `solaris-web` (R-WEB-1)

`solaris-web [--port 8796] [song.slp]`, then open `http://127.0.0.1:8796/`. The page has no UI of its own: it shows the
frames the real Solaris app renders (the window's, pixel for pixel) and sends back the mouse, the wheel and the keys.
A file to open or save is asked here as a path on this machine. The sound plays on this machine's speakers.
The program is `../web_main.cpp`; its test `../tests/web/webFaceTest.py` (ctest `solaris_web`).
