#!/bin/sh
# synos-shell — `set autostart=` writes and removes the desktop's start-at-login entry, in the folder
# it is told, and a shell that only starts writes nothing (R-HOST-10).   autostart.sh <synos-shell> <work-dir>
# Headless: no window, and never the real ~/.config/autostart.
set -eu
SHELL_BIN=$1; WORK=$2
rm -rf "$WORK"; mkdir -p "$WORK/home"; cd "$WORK"
fail() { echo "FAIL: $1"; exit 1; }
run() { env -i HOME="$WORK/home" PATH=/usr/bin:/bin SYNOS_AUTOSTART_DIR="$WORK/auto" "$SHELL_BIN" --headless --size 800x480 --config "$WORK/shell.conf" --script "$1" > out.txt 2>&1 || fail "the shell failed: $(cat out.txt)"; }

printf 'wait 50\n' > s0
run s0
[ ! -e auto/synos.desktop ] || fail "a shell that only started wrote the entry"

printf 'set autostart=true\nwait 50\n' > s1
run s1
[ -f auto/synos.desktop ] || fail "set autostart=true wrote no entry"
grep -q '^Type=Application$' auto/synos.desktop || fail "the entry is not a desktop entry"
grep -q '^Exec="/.*synos-s' auto/synos.desktop || fail "the entry does not start synos: $(grep Exec auto/synos.desktop)"
grep -q 'synos-session"$\|synos-shell" --fullscreen$' auto/synos.desktop || fail "the entry is not full screen"
grep -q '^autostart=true' shell.conf || fail "the setting was not remembered"

# The next start finds the setting already true: it must leave the file alone, not write it again.
rm auto/synos.desktop
run s0
[ ! -e auto/synos.desktop ] || fail "a start with the setting already on wrote the entry"

printf 'set autostart=false\nwait 50\nset autostart=true\nwait 50\nset autostart=false\nwait 50\n' > s2
run s2
[ ! -e auto/synos.desktop ] || fail "set autostart=false left the entry"

# Without the folder named, a headless shell touches nothing at all.
printf 'set autostart=true\nwait 50\n' > s3
env -i HOME="$WORK/home" PATH=/usr/bin:/bin "$SHELL_BIN" --headless --size 800x480 --script s3 > out.txt 2>&1 || fail "the shell failed"
[ ! -e "$WORK/home/.config/autostart/synos.desktop" ] || fail "a headless shell wrote into the home folder"
echo "autostart: all good"
