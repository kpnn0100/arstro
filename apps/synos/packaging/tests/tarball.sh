#!/bin/sh
# The tarball: install.sh as a normal user with a home of its own, run, update, remove.   tarball.sh <folder of the packages>
# As root it does nothing: container.sh tests --system. Exit 77: it has not been built.
set -u
here=$(dirname "$(readlink -f "$0")")
tgz=$(ls "${1:?}"/synos-*.tar.gz 2>/dev/null | head -1)
[ -n "$tgz" ] || { echo "skipped: no tarball in $1; packaging/build-package.sh makes it"; exit 77; }
[ "$(id -u)" != 0 ] || { echo "skipped: not as root"; exit 77; }
W=$(mktemp -d /dev/shm/synos-tgz-XXXXXX 2>/dev/null || mktemp -d) || exit 1
trap 'rm -rf "${W:?}"' EXIT
fail() { echo "FAIL: $*"; exit 1; }
clean() { env -i HOME="$W/home" PATH=/usr/bin:/bin "$@"; }   # no runtime dir: the user's own systemd is out of reach
mkdir -p "$W/home/.config/systemd/user"; echo mine > "$W/home/.config/systemd/user/mine.service"
before=$(cd "$W/home" && find . | sort)
tar -xzf "$tgz" -C "$W" || fail "tar"
I=$(ls -d "$W"/synos-*/)install.sh

clean "$I" --system > /dev/null 2>&1 && fail "--system must be refused without root"
[ "$(cd "$W/home" && find . | sort)" = "$before" ] || fail "a refusal wrote something"
clean "$I" --prefix "/tmp/a b" > /dev/null 2>&1 && fail "a folder with a space must be refused"
clean "$I" > "$W/said" || { cat "$W/said"; fail "install.sh"; }
for word in rtprio memlock nice governor cpu_dma_latency; do grep -q "$word" "$W/said" || fail "it does not say that $word is missing"; done
P=$W/home/.local/synos
grep -q "^ExecStart=$P/bin/synos-clock$" "$W/home/.config/systemd/user/synos-clock.service" || fail "the unit does not name the program"
[ "$(clean "$W/home/.local/bin/synos-session" --help | head -1 | cut -c1-13)" = synos-session ] || fail "the link"
sh "$here/installed.sh" "$P" || exit 1
clean "$I" > /dev/null || fail "installing over it"
[ "$(sort "$P/share/synos/installed.txt" | uniq -d)" = "" ] || fail "the list names a file twice"
mkdir -p "$W/home/.config/synos"; echo x > "$W/home/.config/synos/shell.conf"
clean "$P/share/synos/uninstall.sh" > /dev/null || fail "uninstall.sh"
[ -f "$W/home/.config/synos/shell.conf" ] || fail "it deleted the user's settings"
rm -r "$W/home/.config/synos"
left=$(cd "$W/home" && find . \( -type f -o -type l \) | sort)
[ "$left" = ./.config/systemd/user/mine.service ] || fail "left behind: $left"
[ ! -e "$P" ] || fail "the folder is still there: $(find "$P")"
echo "tarball: all good"
