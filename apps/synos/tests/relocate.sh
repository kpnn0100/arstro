#!/bin/sh
# synos-shell — an installed tree works from any prefix with no environment variable
# (R-SYNOS-12, R-SYNOS-13).   relocate.sh <dir of the programs> <bundles-dir> <work-dir>
#
# Never opens a window: the shell with a screen runs on SDL's dummy video driver.
set -eu
BIN=$1; BUNDLES=$2; WORK=$3
rm -rf "$WORK"; mkdir -p "$WORK"; cd "$WORK"
RUN=$(mktemp -d)   # short: a socket path has 107 bytes
SHELL_PID=
trap '[ -z "$SHELL_PID" ] || kill "$SHELL_PID" 2>/dev/null || true; rm -rf "$RUN"' EXIT
fail() { echo "FAIL: $1"; exit 1; }

P="$WORK/any prefix"
mkdir -p "$P/bin" "$P/lib/synos/apps" home
cp "$BIN/synos-shell" "$BIN/synos-cc" "$BIN/synos-pm" "$P/bin/"
cp -R "$BUNDLES/synos.clock" "$BUNDLES/synos.settings" "$P/lib/synos/apps/"
# Nothing from the caller's environment, so nothing can point at the build tree or a real home.
clean() { env -i HOME="$WORK/home" PATH=/usr/bin:/bin SYNOS_RUNTIME_DIR="$RUN/synos" SDL_VIDEODRIVER=dummy "$@"; }

# 1. Every program finds the system apps beside itself.
printf 'app launch synos.clock\n' | clean "$P/bin/synos-cc" run - > cc.txt || fail "synos-cc run"
grep -q "^app synos.clock" cc.txt && grep -q "^app synos.settings" cc.txt || fail "synos-cc does not see the system apps"
clean "$P/bin/synos-pm" list > pm.txt
grep -q "^synos.clock " pm.txt && grep -q "^synos.settings " pm.txt || fail "synos-pm does not list the system apps"

# 2. synos-pm writes to the user's directory only, and a user's copy of an app wins.
clean "$P/bin/synos-pm" remove synos.clock 2>/dev/null && fail "a system app must not be removed without --root"
[ -d "$P/lib/synos/apps/synos.clock" ] || fail "the system app is gone"
cp -R "$BUNDLES/synos.clock" mine && sed -i 's/^name = .*/name = Mine/' mine/manifest.synos
clean "$P/bin/synos-pm" install mine > /dev/null
[ -f home/.local/share/synos/apps/synos.clock/manifest.synos ] || fail "the install did not go to the user's directory"
clean "$P/bin/synos-pm" list | grep -q "^synos.clock .*Mine" || fail "the user's copy must win"
clean "$P/bin/synos-pm" remove synos.clock > /dev/null

# 3. An app the shell starts finds the stack's programs by name.
mkdir -p probe/bin
printf 'id = test.probe\nname = Probe\nexec = bin/probe\n' > probe/manifest.synos
printf '#!/bin/sh\ncommand -v synos-cc > "$HOME/found.txt"\n' > probe/bin/probe; chmod +x probe/bin/probe
clean "$P/bin/synos-pm" install probe > /dev/null
printf 'app launch test.probe\nwait 600\napp launch synos.clock\nwait 1500\nstate\n' > run.script
clean "$P/bin/synos-shell" --headless --size 1280x800 --script run.script > shell.txt
grep -q "app=synos.clock state=running" shell.txt || fail "the installed Clock did not start"
[ "$(cat home/found.txt 2>/dev/null)" = "$P/bin/synos-cc" ] || fail "synos-cc was not found beside the shell"
[ ! -e "$RUN/synos/shell.sock" ] || fail "a headless run must not open the control socket"

# 4. A shell with a screen opens shell.sock by itself, private to the user; a second one leaves it.
clean "$P/bin/synos-shell" --size 800x480 > window.txt 2>&1 & SHELL_PID=$!
i=0; until [ -S "$RUN/synos/shell.sock" ]; do i=$((i+1)); [ $i -lt 100 ] || { cat window.txt; fail "no control socket"; }; sleep 0.1; done
[ "$(stat -c %a "$RUN/synos")" = 700 ] || fail "the runtime directory is not private"
clean "$P/bin/synos-cc" send "$RUN/synos/shell.sock" set device-name=first | grep -q "^ok" || fail "the control socket does not answer"
printf 'quit\n' > quit.script
clean "$P/bin/synos-shell" --size 800x480 --script quit.script > second.txt 2>&1 || fail "the second shell"
grep -q "another shell answers" second.txt || fail "the second shell must say why it has no control socket"
clean "$P/bin/synos-cc" send "$RUN/synos/shell.sock" state | grep -q "device-name.*first" || fail "the second shell took the socket"
clean "$P/bin/synos-cc" send "$RUN/synos/shell.sock" quit > /dev/null || true
wait "$SHELL_PID" || fail "the shell did not quit cleanly"
SHELL_PID=
[ -f home/.config/synos/shell.conf ] || fail "the settings were not kept in ~/.config/synos"
echo "ok: relocatable tree"
