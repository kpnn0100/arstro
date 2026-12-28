# synos packaging — requirements (as-built tier)

What the files do **today**. Each entry cites its intent in [`../REQUIREMENTS.md`](../REQUIREMENTS.md). How a person uses it
is in [`INSTALL.md`](INSTALL.md), with what was tested where.

## Making it

- **DR-PKGS-1** (R-PKGS-1) `build-package.sh` configures the repository in `--build-dir` (`/dev/shm/synos-pkg`) as Release with
  every other `ARSTRO_BUILD_*` off, builds `apps/synos/all` with Ninja, runs `ctest -R '^synos_'` with no display, installs into
  `stage/`, writes both files to `dist/`, runs the `synos_package_*` tests on them and copies them to `--out`. It refuses a folder
  inside the repository, stops at the first missing library with its Debian package name, and stops when a program that
  `synos.target` wants is not in the stage.
- **DR-PKGS-2** (R-PKGS-2) The stage is `cmake --install --component synos --strip` with the prefix `/usr`. The `.deb` is made by CPack
  from that stage through a file of its own (`cpack.cmake.in`), not `include(CPack)`: that would write the root's
  `CPackConfig.cmake`, which `apps/launcher/android-shell` uses. The tarball is the same stage under `tree/`.
- **DR-PKGS-3** (R-PKGS-3) The version is `../VERSION`. The architecture is what the compiler's `-dumpmachine` says.
- **DR-PKGS-4** (R-PKGS-4) `Depends` is `dpkg-shlibdeps` over every program and library in the stage, plus the list of DR-PKGS-5. The
  only path in a program is `$ORIGIN/../lib/synos` in `synos-shell`; `tests/installed.sh` reads every program.
- **DR-PKGS-5** (R-PKGS-5) `CMakeLists.txt` follows `libSDL3.so.0` of the pkg-config directory. Outside `/lib` and `/usr/lib` it is bundled as
  `lib/synos/libSDL3.so.0`, stripped, with `SDL3-LICENSE.txt`; the `-rpath` that `sdl3.pc` adds is taken out of the link. What SDL opens by
  name is then a list in `CMakeLists.txt`: needed for a screen in `Depends`, the rest in `Recommends`.
  `synos_package_sdl_libraries` reads the names out of the library and fails on one that nobody decided about.

## What is in it

| file | goes to (`.deb`) | what |
|---|---|---|
| programs | `/usr/bin/synos-*` | every unit's, and `synos-session`, `synos-setup` |
| system apps | `/usr/lib/synos/apps/<id>/` | whatever `synos_bundle` installed |
| user units | `/usr/lib/systemd/user/` | five services, `synos.target`, `synos-shell.service` |
| `guard/share/` | `/usr/lib/{sysusers.d,tmpfiles.d,udev/rules.d,systemd/system}`, `/etc/security/limits.d` (a conffile) | the rights |
| sessions | `/usr/share/wayland-sessions/synos.desktop`, `/usr/share/xsessions/synos-x11.desktop` | the login screen |
| `synos-window.desktop` | `/usr/share/applications/` | the menu entry, in a window |
| texts | `/usr/share/doc/synos/` | `INSTALL.md`, `copyright`, the licences of SDL3 and the typefaces |

## Installing and removing

- **DR-PKGS-6** (R-PKGS-6) `postinst configure` runs `synos-setup system-on`: the group (`systemd-sysusers`, else `groupadd`); on a first
  install `synos-cpufreq.service` is enabled; with systemd running it is started, and udev reads its rules again.
- **DR-PKGS-7** (R-PKGS-7) `prerm remove` runs `synos-setup system-off`: the kiosk files, the enabled unit, the group of the governor files and
  of `/dev/cpu_dma_latency` back to root, the group. `prerm upgrade` does nothing. `postrm purge` prints where users' files are. After *remove*
  only the conffile is left. Groups that `kiosk` gave a user (`video render input`) are left.
- **DR-PKGS-8** (R-PKGS-8) `install.sh` checks the processor, the characters of the prefix, the shared libraries (`ldd`) and that a program
  runs, before it writes. Every file is written into `<prefix>/share/synos/installed.txt` before it is made; `uninstall.sh` deletes that
  list, then folders that are empty. System files go to `/etc` (systemd, udev, tmpfiles, sysusers, limits), sessions to `/usr/share`, links to
  `/usr/local/bin`; without root units go to `~/.config/systemd/user` and links to `~/.local/bin`. A link never replaces a file that is there. With
  the `.deb` installed, `--system` is refused.

## Running

- **DR-PKGS-9** (R-PKGS-9) Each service unit has `Restart=on-failure` and `PartOf=synos.target`; the target only *wants* them. No
  `WatchdogSec`: no service speaks `sd_notify`. `synos-audio` comes after PipeWire and wants its socket. `synos-video` has `KillMode=mixed`,
  because it ends its own coders. Nothing is enabled (`static`).
- **DR-PKGS-10** (R-PKGS-10) `synos-session` keeps `SDL_VIDEO_DRIVER` if set; else `wayland,x11` under Wayland, `x11` under X, and without either `kmsdrm`
  when a `/dev/dri/card*` can be opened. Without `--window` it adds `--fullscreen`. It starts `synos.target` unless that is active, or
  the five programs when there is no user manager or no such unit; it **waits** for the shell, passes on TERM, INT and HUP, and stops
  what it started. Its exit code is the shell's.
- **DR-PKGS-11** (R-PKGS-11) `kiosk` adds the user to `synos video render input` and writes three files under `/etc/systemd`: the autologin of
  `getty@tty1`, a drop-in with `ConditionUser=<name>`, and the link that has `synos-shell.service` started by the user's
  `default.target`. That unit wants `synos.target` itself, so a shell that dies does not take the services with it. It refuses root, an unknown
  user and a machine with a display manager.
- **DR-PKGS-12** (R-PKGS-12) `synos-setup check` asks the running guard, else `synos-guard --once check`.

## Tests

| test | what |
|---|---|
| `synos_package_files` | the scripts parse (and `shellcheck`, `desktop-file-validate` where they exist), `VERSION`, target against units, refusals |
| `synos_package_installed` | the `.deb` unpacked, never installed: its files and rights, `systemd-analyze verify`, then `tests/installed.sh` |
| `synos_package_user_install` | `install.sh` as a user with a private home: run, install over it, remove, nothing left |
| `synos_package_sdl_libraries` | DR-PKGS-5 (only when SDL3 is bundled) |
| `tests/installed.sh <prefix>` | empty environment, no screen: libraries, six services answer, every bundle listed and opened, an agent's tool list, a clean end |
| `tests/container.sh <image>` | not in ctest; needs docker and the network. Real `apt install`, run, update, remove, purge, then the tarball with `--system`. `SYSTEMD=1`: units, rights, session and kiosk under a real systemd, over a restart |

The two package tests print why and are *skipped* when `build-package.sh` has not run in that build folder.
