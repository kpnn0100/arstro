#!/bin/sh
# The real program on a fake machine: --once, the socket, a kill in Live mode, a clean end.
#   program.sh <synos-guard> <makeTree>
set -u
guard=$1
tree=$2
dir=$(mktemp -d /dev/shm/synos-guard-XXXXXX 2>/dev/null || mktemp -d) || exit 1
pid=
trap '[ -n "$pid" ] && kill "$pid" 2>/dev/null; rm -rf "${dir:?}"' EXIT
export SYNOS_RUNTIME_DIR="$dir/run" XDG_CONFIG_HOME="$dir/home" XDG_STATE_HOME="$dir/home-state"
failed=0
check() { # <what> <got> <want>
  [ "$2" = "$3" ] || { echo "FAIL $1"; echo "  got  '$2'"; echo "  want '$3'"; failed=1; }
}
sock=$dir/run/guard.sock
ask() { # <line>...  — each on one connection
  python3 -I - "$sock" "$@" <<'P'
import socket, sys
s = socket.socket(socket.AF_UNIX); s.settimeout(5); s.connect(sys.argv[1])
s.sendall("".join(l + "\n" for l in sys.argv[2:]).encode()); s.shutdown(socket.SHUT_WR)
out = b""
while True:
    b = s.recv(65536)
    if not b: break
    out += b
sys.stdout.write(out.decode())
P
}
start() {
  "$guard" --root "$dir/m" > "$dir/out" 2>> "$dir/err" &
  pid=$!
  n=0
  while ! ask ping > /dev/null 2>&1 && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done
}
governors() { cat "$dir"/m/sys/devices/system/cpu/cpufreq/policy*/scaling_governor | tr '\n' ' '; }

"$tree" board "$dir/m" || exit 1
check once "$("$guard" --root "$dir/m" --once 'get governor')" "governor=schedutil,ondemand"
check once-check "$("$guard" --root "$dir/m" --once check | tail -1)" "summary pass=9 warn=1 fail=0 unknown=0"
# On the real machine --once may only look. Asked for a thread that is never a synos program's, so
# that even a broken guard would change nothing here.
check once-apply "$("$guard" --once 'apply clock tid=1' 2>&1; echo $?)" "error: apply: needs the running service, not --once
1"
check once-touched-nothing "$(ls -A "$dir/home-state" 2>/dev/null)" ""

start
check state "$(ask 'get live' 'get rt_granted' 'get mem_total_mb')" "live=false
ok
rt_granted=true
ok
mem_total_mb=8000
ok"
check refused "$(ask 'live sideways' | cut -c1-7)" "error: "
ask 'live on' > /dev/null
check on "$(governors)" "performance performance performance "
kill -KILL $pid; wait $pid 2>/dev/null
check killed "$(governors)" "performance performance performance "
start
check restored "$(governors)" "schedutil ondemand schedutil "
check not-live "$(ask 'get live' | head -1)" "live=false"
ask 'live on' > /dev/null
check on-again "$(governors)" "performance performance performance "
# A measurement does not hold up the service, and its answer is an event.
measured=$(python3 -I - "$sock" <<'P'
import socket, sys, time
s = socket.socket(socket.AF_UNIX); s.settimeout(10); s.connect(sys.argv[1]); f = s.makefile()
s.sendall(b"watch\nmeasure jitter seconds=1\nmeasure jitter\nping\n"); t = time.time(); quick = None
for l in f:
    if l.startswith("error: a measurement is running"): quick = time.time() - t < 0.5
    if l.startswith("[evt] jitter.done"): print(quick, " rt=" in l, " max_us=" in l); break
P
)
check measure "$measured" "True True True"
kill -TERM $pid; wait $pid
check exit-code $? 0
pid=
check term-restores "$(governors)" "schedutil ondemand schedutil "
check stderr "$(cat "$dir/err")" ""
[ $failed = 0 ] && echo "program: all good"
exit $failed
