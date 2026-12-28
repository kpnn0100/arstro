#!/bin/sh
# The .deb unpacked into a private folder (never installed), checked and run.   package.sh <folder of the packages>
# Exit 77: it has not been built (build-package.sh makes it).
set -u
here=$(dirname "$(readlink -f "$0")")
deb=$(ls "${1:?}"/synos_*.deb 2>/dev/null | head -1)
[ -n "$deb" ] || { echo "skipped: no package in $1; packaging/build-package.sh makes it"; exit 77; }
R=$(mktemp -d /dev/shm/synos-root-XXXXXX 2>/dev/null || mktemp -d) || exit 1
trap 'rm -rf "${R:?}"' EXIT
fail() { echo "FAIL: $*"; exit 1; }
dpkg-deb -x "$deb" "$R" && dpkg-deb -e "$deb" "$R/DEBIAN" || fail "dpkg-deb cannot read $deb"

for s in postinst prerm postrm; do [ -x "$R/DEBIAN/$s" ] || fail "no $s"; sh -n "$R/DEBIAN/$s" || fail "$s"; done
# Only places that are synos's, or that systemd, udev, PAM and the login screens read.
odd=$(cd "$R" && find etc usr -type f | grep -vE '^(usr/bin/synos-|usr/lib/synos/|usr/share/(synos|doc/synos)/|usr/share/(applications|wayland-sessions|xsessions)/synos|usr/lib/systemd/(user|system)/synos|usr/lib/(sysusers|tmpfiles)\.d/synos|usr/lib/udev/rules\.d/90-synos\.rules$|etc/security/limits\.d/95-synos\.conf$)')
[ -z "$odd" ] || fail "files that are not synos's: $odd"
[ "$(cat "$R/DEBIAN/conffiles")" = "$(cd "$R" && find etc -type f | sed 's|^|/|')" ] || fail "conffiles does not name what is in /etc"
[ -z "$(find "$R/etc" "$R/usr" \( -perm /022 -o -perm /6000 \) ! -type l)" ] || fail "a file others may write, or setuid"
grep -qrE '/dev/shm|/home/' "$R/usr/lib/systemd" "$R/usr/share/applications" "$R/usr/bin/synos-session" && fail "a path of the build machine"

# systemd reads the units, with the programs where they are here.
if command -v systemd-analyze > /dev/null; then
  mkdir "$R/units"; cp "$R"/usr/lib/systemd/user/* "$R/units"
  sed -i "s|/usr/bin/|$R/usr/bin/|" "$R"/units/*
  said=$(env -i PATH=/usr/bin:/bin HOME="$R" XDG_RUNTIME_DIR="$R" systemd-analyze --user verify "$R"/units/* 2>&1 | grep -i synos)
  [ -z "$said" ] || fail "systemd-analyze: $said"
fi
sh "$here/installed.sh" "$R/usr"
