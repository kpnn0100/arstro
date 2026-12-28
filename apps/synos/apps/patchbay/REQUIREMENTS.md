# Patchbay — requirements (intent tier)

The system app that shows what is connected to what, for sound, picture and MIDI, and changes it with a
tap. Normative: *shall / must / may not*. Ids are stable, never renumbered, never reused. What the code does
today is in [`docs/requirements.md`](docs/requirements.md) (`DR-PATCH-n`). The ledger is
[`../../docs/PROGRESS.md`](../../docs/PROGRESS.md) (item S2.2).

The look is the Patchbay of [`../../docs/synos/design.html`](../../docs/synos/design.html), accepted with
R-SYNOS-6. Serves R-SYNOS-7, R-SYNOS-9.

## R-PATCH — 2026-12-28

- **R-PATCH-1** Three tabs: Audio, Video, MIDI. In each, every source is a row, every destination a column, and
  a square says whether they are connected.
- **R-PATCH-2** The app holds no routing knowledge. What it shows is what the service reports; what it changes is one
  of the service's own command lines, the same one a person types. It may not decide by itself that a
  connection is impossible.
- **R-PATCH-3** A tap on an empty square asks for the connection, a tap on a connected one takes it away. Until the
  service reports the change the square shows that it is **pending**; it may not look connected before it is.
- **R-PATCH-4** A connection the service refuses (a loop) shows the design's diagonal mark, and the service's own
  words, which name the loop, on the page and as a toast. The mark goes when something is disconnected or
  goes away, because the reason may have gone with it.
- **R-PATCH-5** A request that is not answered, or fails later, ends its pending look and says why.
- **R-PATCH-6** A node is one row or column and a tap connects its channels together. A node with several channels opens
  into them, for single-channel connections, and closes again. A node of which only some channels are connected
  looks different from a whole connection.
- **R-PATCH-7** A connection that is remembered but whose device or program is away stays visible, dimmed.
- **R-PATCH-8** The connections can be saved and restored where the service offers it, and only there.
- **R-PATCH-9** MIDI: the machine's clock is a source and a destination like a port. A connection another program made is
  shown as not ours.
- **R-PATCH-10** A big matrix scrolls both ways under a finger with the names pinned. No square and no name that can be tapped is
  under 48 dp.
- **R-PATCH-11** A service that is not running, or has no graph, gives a calm page that says so; the page fills by itself
  when that changes. No other tab is touched by it.
- **R-PATCH-12** Nothing the app asks for may hold a frame, and an app nobody touches and nothing changes draws nothing
  (R-SDK-3).
- **R-PATCH-13** Everything the page shows and does is testable without a window: a model that takes the services' lines and
  gives the page, and takes a tap and gives the command line.
- **R-PATCH-14** Every change on the page is a motion (`arstro.rule.animation`): rows arrive and leave, a square's mark grows in
  evenly, tabs cross-fade.
