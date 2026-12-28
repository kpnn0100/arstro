#!/bin/sh
# The real program: its options, a start, a second copy refused, a clean end on a signal.
#   program.sh <synos-echo>
set -u
echo_bin=$1
dir=$(mktemp -d /dev/shm/synos-prog-XXXXXX 2>/dev/null || mktemp -d) || exit 1
pid=
trap '[ -n "$pid" ] && kill "$pid" 2>/dev/null; rm -r "${dir:?}"' EXIT
export SYNOS_RUNTIME_DIR="$dir/run" XDG_CONFIG_HOME="$dir/home"
failed=0
check() { # <what> <got> <want>
  [ "$2" = "$3" ] || { echo "FAIL $1"; echo "  got  '$2'"; echo "  want '$3'"; failed=1; }
}
check version "$($echo_bin --version)" "synos-echo 1.0"
check once "$($echo_bin --once 'say hello there')" "hello there"
check once-events "$($echo_bin --foreground --once 'say hi')" '[evt] said id=1 text=hi
hi'
check once-bad "$($echo_bin --once 'say' 2>&1; echo $?)" 'error: missing <word> ... — usage: say <word> ...
1'
check hook "$($echo_bin --once 'set mode=loud gain=9' 2>&1)" 'error: loud with a gain over 6 dB is too much'
check option "$($echo_bin --sokcet x 2>&1 | head -1; $echo_bin --sokcet x >/dev/null 2>&1; echo $?)" "synos-echo: unknown option '--sokcet'
2"
$echo_bin --once 'set repeat=2'
check own-settings-untouched "$(ls -A "$dir")" ""
$echo_bin --root "$dir/root" --once 'set repeat=2'
check root-keeps-settings "$($echo_bin --root "$dir/root" --once 'say x')" 'x
x'
check root-only "$(ls -A "$dir")" "root"

$echo_bin --root "$dir/root" --foreground > "$dir/out" 2> "$dir/err" &
pid=$!
n=0
while [ ! -S "$dir/run/echo.sock" ] && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done
check second "$($echo_bin --root "$dir/root" 2>&1; echo $?)" "synos-echo: synos-echo is already running at $dir/run/echo.sock
1"
sleep 0.2
kill -TERM $pid
wait $pid
check exit-code $? 0
pid=
check socket-gone "$(ls "$dir/run" | grep -c 'sock$')" 0
check stderr "$(cat "$dir/err")" ""
[ $failed = 0 ] && echo "program: all good"
exit $failed
