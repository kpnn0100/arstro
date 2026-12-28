# synos packaging — requirements (intent tier)

synos as one package that installs on another computer. Normative: *shall / must / may not*. Ids are stable,
never renumbered, never reused. What the files do today is in [`docs/requirements.md`](docs/requirements.md)
(`DR-PKGS-n`). Status is only in [`../docs/PROGRESS.md`](../docs/PROGRESS.md) (S3.1).

Serves **R-SYNOS-8** (one package, nothing needed from this repository, removing it leaves the machine as it
was), R-SYNOS-9 (no root at run time; rights are given once, by the package) and R-SYNOS-12 (any prefix). The
founder: *"make it like it will be a package to install so that i can install it on other computer easily"*.

## R-PKGS — 2026-12-28

### Making it

- **R-PKGS-1** One command, `build-package.sh`, makes `synos_<version>_<arch>.deb` and
  `synos-<version>-linux-<arch>.tar.gz` from a clean Release build, after the synos tests pass. It builds
  only synos and never writes inside the repository. A part that cannot be built here (no SDL3, no ALSA,
  no PipeWire) stops it by name: a package with a piece missing must not look like a whole one.
- **R-PKGS-2** Both hold the install component `synos` and nothing else of the repository. System apps are
  whatever installed itself into `lib/synos/apps`; nothing here lists them.
- **R-PKGS-3** The version is in one file, `../VERSION`. The architecture is the toolchain's.
- **R-PKGS-4** The libraries it needs are worked out from the programs, not written from memory. No program may
  look for a library in the build tree or in `/usr/local`.
- **R-PKGS-5** SDL3 comes from the distribution when the build used the distribution's. Else the library used
  is shipped privately in `lib/synos/`, with its licence, and the package also names what it opens at run time.

### Installing and removing

- **R-PKGS-6** Installing makes the group `synos` and puts the guard's `share/` files in force. It puts nobody
  in the group, starts no synos program, enables nothing for any user, and says what to do next.
- **R-PKGS-7** Removing undoes what installing did, and what `synos-setup kiosk` did: files, group, the governor's
  file rights, the autologin. It never deletes a user's takes or settings, not even on purge; purge says where they are.
  Updating keeps the group and its members.
- **R-PKGS-8** The tarball does the same without `dpkg`. `install.sh` installs into a prefix (`/opt/synos`); only
  with `--system`, as root, does it touch anything outside. Without root it installs for the current user and
  names each right that is then missing. `uninstall.sh` removes exactly what was put there.

### Running

- **R-PKGS-9** Each service is a systemd **user** unit, restarted when it fails, grouped by `synos.target`. A
  service failing or missing stops no other (R-SYNOS-9).
- **R-PKGS-10** `synos-session` is the one way to start synos: it chooses the picture path (inside a desktop, or
  straight on the screen), starts the services, runs the shell, and stops at the end what it started. Without a
  systemd user manager it runs the services itself. When there is no usable screen it says why.
- **R-PKGS-11** synos can be tried as a window, chosen on the login screen, or be all that a board shows. The last is only
  ever set up by `synos-setup kiosk <user> --yes`; without `--yes` it prints what it would change. It can be undone.
- **R-PKGS-12** `synos-setup check` shows the guard's report on this machine.

### Proof

- **R-PKGS-13** The proof is the installed package, not the build tree: started with an empty environment, every service
  answers, the shell lists every installed bundle and opens each, and an agent gets the tool list. The same check runs in a clean
  container after a real `apt install`; removing must leave no file and no group.
- **R-PKGS-14** `docs/INSTALL.md` is for a person who did not build it. Each command in it was run, or is marked as not
  verified; a table says what was tested where.
