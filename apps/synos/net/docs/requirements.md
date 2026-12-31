# synos-net — requirements (as-built tier)

- **DR-NET-1** (R-NET-1, 7) `src/BusBackend.cpp`: one thread with its own GLib loop holds the D-Bus connection; the service gets
  finished facts from it. `src/NetService.cpp` has the commands, events and model.
- **DR-NET-2** (R-NET-2, 3) access points are joined by name and kind of security; the strongest gives the strength. Joining gives NetworkManager a
  connection to keep; one that fails for its password is removed again.
- **DR-NET-3** (R-NET-4, 5) a BlueZ agent is registered and never made the default. Its question is in the model until `bluetooth answer`.
- **DR-NET-4** (R-NET-6) `svc::maskSecrets` writes `password=***` wherever a command line is told or logged.
- **DR-NET-5** (R-NET-10) `--backend auto|fake`. Suites: `synos_net_service` (fake), `synos_net_bus` (`tests/bus.py`: stand-ins for both managers on
  a private bus), `synos_net_api_doc`.

**Unverified:** joining a real network and pairing a real device. Reading both real managers was tried on an Orange Pi 5 Plus, 2026-12-29.
