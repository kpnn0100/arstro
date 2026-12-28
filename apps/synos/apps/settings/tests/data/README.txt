What the real services said, recorded with `synos-cc <service> "state --full"` (and `check`, `api --json`) while they
ran in a private runtime directory: synos-audio and synos-control with --backend fake (three MIDI devices plugged
with `fake plug`), synos-clock, synos-guard on its tests' fake trees `board` and `desktop`, synos-video on its test
pattern. Changed by hand afterwards: the private paths, the camera's name, and this machine's sound inputs left out.
The other API documents are read from <service>/docs/api.json, so they cannot drift from the services.
