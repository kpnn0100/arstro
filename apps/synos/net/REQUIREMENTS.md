# synos-net — requirements (intent tier)

Wi-Fi and Bluetooth. Normative: *shall / must / may not*. Ids are stable. What the code does today is in
[`docs/requirements.md`](docs/requirements.md); commands and model in [`docs/API.md`](docs/API.md) (generated).
The founder, 2026-12-29: *"setting app right now need full feature for connecting wifi, bluetooth"*.

- **R-NET-1** It asks the system's own managers (NetworkManager, BlueZ) over D-Bus and keeps no network or key itself.
  A connection made elsewhere is shown like one made here.
- **R-NET-2** Wi-Fi: on and off, look for networks, connect to a known or a new one, join a hidden one, disconnect, forget.
- **R-NET-3** Each network is one row whatever the number of its access points: name, strength, lock, known, connected.
- **R-NET-4** Bluetooth: on and off, look for devices, pair, connect, disconnect, remove; name, kind, known, connected.
- **R-NET-5** A pairing that needs an answer is a question in the model, and goes when the device or the system gives it up.
  Other programs keep the system's default agent.
- **R-NET-6** **A password is in no event, state, log or trace.**
- **R-NET-7** Nothing here waits: a command is accepted, and what became of it comes as state, or as an error in words a person understands.
- **R-NET-8** A manager that is missing, or a machine without the radio, is `available=false` with a reason; it fills by itself when that changes.
- **R-NET-9** Looking for devices stops by itself. In Live mode nobody asks for it.
- **R-NET-10** All of it is testable with no radio and without touching the machine's own network: a fake back end, and stand-ins on a private bus.
