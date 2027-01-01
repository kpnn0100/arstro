# Installing synos

synos comes as one file. You make it once, copy it to the other computer, and install it there. That computer
needs nothing from the repository.

What was tried and what was not is in [the table at the end](#what-was-tested-where). A command marked **(not tested)** was not
run by whoever wrote this.

## 1. Make the package

On the computer that has the repository:

```sh
apps/synos/packaging/build-package.sh --out ~/synos-dist
```

It builds in memory (`/dev/shm/synos-pkg`, about 1 GB; `--build-dir <dir>` for another place), runs the synos tests, and
puts two files in `~/synos-dist`:

| file | for |
|---|---|
| `synos_0.1.0_amd64.deb` | Debian, Ubuntu, Armbian and their relatives |
| `synos-0.1.0-linux-amd64.tar.gz` | any other Linux |

If something it needs is missing, it stops and names the package. The number comes from `apps/synos/VERSION`: raise it when you make
a new package.

**Which computer it runs on.** The same kind of processor (`amd64` here), and a system as new as the one it was built on, or newer.
Built on Ubuntu 22.04 it runs on Ubuntu 22.04 and 24.04 and on Debian 12 and 13.

**SDL3**, which draws on the screen, is not in Debian before 13 or Ubuntu before 25.04. When the build used an SDL3 that you compiled yourself, that copy
goes inside the package. You do not have to install it on the other computer.

### For an Orange Pi (arm64)

**(not tested)** Build on the board itself, with the same command: the package is then `synos_0.1.0_arm64.deb`. Before it, the board needs

```sh
sudo apt install build-essential cmake ninja-build pkg-config python3 dpkg-dev libcairo2-dev libfreetype-dev \
  libasound2-dev libpipewire-0.3-dev zlib1g-dev libjpeg-dev libpulse-dev
```

and SDL3: `sudo apt install libsdl3-dev` where the system has it, else compile it from its source with KMSDRM support (it needs
`libdrm-dev libgbm-dev libegl-dev libgles-dev libudev-dev` for that). Building for arm64 on a PC is not set up.

## 2. Install it

Copy the file to the other computer (a USB stick, `scp`), open a terminal in that folder, and:

```sh
sudo apt install ./synos_0.1.0_amd64.deb
sudo synos-setup user <your name>
```

The `./` matters. The second line lets you use real-time priority and full processor speed. **Log out and in again** for it to
count. Without it everything still runs, at normal priority.

Installing starts nothing and changes nothing for the other users.

### Without apt

```sh
tar -xzf synos-0.1.0-linux-amd64.tar.gz
sudo synos-0.1.0-linux-amd64/install.sh --system    # for everybody, in /opt/synos
sudo synos-setup user <your name>
```

Without an administrator, `synos-0.1.0-linux-amd64/install.sh` alone installs it for you only, in `~/.local/synos`. It then lists the
real-time rights you do not have.

## 3. Start it

**To try it, as a window in the desktop you have:** *synos* in the applications menu, or

```sh
synos-session --window
```

The mouse is your finger. The services start with it and stop when you close it.

**As a session:** log out, and choose *synos* on the login screen where you normally choose the desktop. If the screen stays
black, choose *synos on X11*. **(not tested on a real login screen)**

**As the only thing on a board,** with no desktop installed:

```sh
sudo synos-setup kiosk <name>          # only shows what it would change
sudo synos-setup kiosk <name> --yes    # does it
sudo reboot
```

The board then logs `<name>` in by itself, with no password, and shows synos. If the shell fails it starts again, and the services (and a
recording) go on meanwhile. To undo: `sudo synos-setup kiosk --off --yes`. It refuses when the machine has a login
screen: use that one's own automatic login with the session *synos*. **(not tested on a real screen)**

### On one chosen screen, by itself

Two settings of the shell, also in Settings › Display › Screen:

    synos-cc shell get displays              # what screens it found, e.g. "0:DP-1 2560x1440|1:HDMI-A-1 1920x1080"
    synos-cc shell 'set display=HDMI-A-1'    # cover that one: a name, a number (0 is the first) or auto
    synos-cc shell set autostart=true        # start full screen when this user logs in to the desktop

`display` is remembered and used at every start, also by the kiosk on a board. `autostart` writes
`~/.config/autostart/synos.desktop`; with the desktop's automatic login switched on, that is "at
boot". If the named screen is not connected synos uses the first and moves when it is plugged in.
Before synos has run once, write the choice yourself: `display=HDMI-A-1` in
`~/.config/synos/shell.conf`.

## 4. Check it

```sh
synos-setup check       # is this machine ready for real-time work? each line has the fix
synos-cc services       # while synos runs: six lines, each with answers=true
```

No sound? `synos-cc audio get reason` says why. synos plays through PipeWire, so PipeWire and a session manager (`wireplumber`) must
be running and nothing else may hold the sound card. `apt` installs both unless you told it not to.

The rate, the buffer and free connections need PipeWire. Where the system has none (Debian 12 with PulseAudio), each user gets it without root:

```sh
synos-sound-engine install     # about 15 MB; `remove` gives the sound back to PulseAudio
```

Without PipeWire, synos manages PulseAudio, without those three. On an Orange Pi 5 Plus with the screen on USB-C that needs two changes, or the screen stays silent:
copy `/etc/pulse/default.pa` to `~/.config/pulse/default.pa`, and in the copy write

    load-module module-udev-detect tsched_buffer_size=131072
    load-module module-switch-on-connect blacklist="platform-"

then `systemctl --user restart pulseaudio` and choose the output in Settings › Audio.

The Browser needs an engine, Chromium. It is not in the package. On Debian each user gets it without root, checked by Debian's signature:

```sh
synos-browser-engine install    # about 110 MB to fetch, 360 MB on the disk; the same command renews it
```

Renew it now and then: a browser that is old is not safe. Elsewhere install the system's `chromium` package (not a snap).

## 5. Connect an agent

On the same computer, with Claude Code **(not tested)**:

```sh
claude mcp add synos -- synos-cc mcp
```

Any other client: the command is `synos-cc`, its one argument is `mcp`. From another computer it goes through ssh, with a key and
as the user who runs synos **(not tested)**:

```json
{ "mcpServers": { "synos": { "command": "ssh", "args": ["-T", "<name>@<board>", "synos-cc", "mcp"] } } }
```

`synos-cc mcp --read-only` lets it look and change nothing.

## 6. Update

Make a package with a higher number and install it the same way: `sudo apt install ./synos_<new>_amd64.deb`. Your settings, your takes and
the group stay. Log out and in, because what runs is still the old one. For the same number again, add `--reinstall`.

## 7. Remove

Close synos first.

```sh
sudo apt remove synos     # everything, except one settings file: /etc/security/limits.d/95-synos.conf
sudo apt purge synos      # that one too
```

This also removes the group `synos` and undoes `kiosk`. After installing again, run `synos-setup user` again. It never deletes your own files:
`~/Videos/synos` (your takes), `~/.config/synos`, `~/.local/share/synos` and `~/.local/state/synos`.

From the tarball: `sudo /opt/synos/share/synos/uninstall.sh`, or `~/.local/synos/share/synos/uninstall.sh` for your own copy.

## What was tested where

Everything on 2026-12-28, with the amd64 package built on Ubuntu 22.04.

| what | where | result |
|---|---|---|
| `apt install`, the six services answer, every app opens, an agent's tool list, `synos-session --window` on a made-up screen, update to a higher number, `apt remove`, `apt purge` leaving no file and no group | clean containers: Ubuntu 22.04, Ubuntu 24.04, Debian 12, Debian 13 | works |
| the tarball: `install.sh --system`, run, install over it, `uninstall.sh` leaving the system as before | the same four | works |
| `install.sh` without an administrator, run, remove | Ubuntu 22.04, in a private home folder | works |
| the services under systemd, one killed and started again; `synos-setup user` giving real-time priority (`rt_granted=true`); the kiosk after a restart, on a made-up screen, its shell killed and started again | the same four, with systemd running | works |
| synos-audio reaching a real PipeWire, with no sound card | the same four (PipeWire 0.3.48, 0.3.65, 1.0.5, 1.4.2) | works |
| a real screen: a window, a session from a login screen, KMSDRM on a console, a touch panel | nowhere | **not tested** |
| the login on tty1 that `kiosk` sets up | nowhere: the containers have no console | **not tested** |
| the processor's speed and the udev rules on a real machine | nowhere: a container may not write there | **not tested** |
| sound from a real sound card, MIDI from a real device, a camera | not through the package | **not tested** |
| arm64, an Orange Pi or any other board | nowhere | **not tested** |
