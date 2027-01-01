#!/bin/sh
# The real program on the fake graph: its options, the socket, events, and what a restart keeps.
#   program.sh <synos-audio>
set -u
bin=$1
dir=$(mktemp -d /dev/shm/synos-audio-XXXXXX 2>/dev/null || mktemp -d) || exit 1
pid=
trap '[ -n "$pid" ] && kill "$pid" 2>/dev/null; rm -r "${dir:?}"' EXIT
export SYNOS_RUNTIME_DIR="$dir/run" XDG_CONFIG_HOME="$dir/home" XDG_STATE_HOME="$dir/state"
# Whatever goes wrong below, the machine's own PipeWire is out of reach.
export PIPEWIRE_RUNTIME_DIR="$dir" PIPEWIRE_REMOTE=synos-test-nobody PULSE_SERVER="unix:$dir/nobody"
failed=0
check() { # <what> <got> <want>
  [ "$2" = "$3" ] || { echo "FAIL $1"; echo "  got  '$2'"; echo "  want '$3'"; failed=1; }
}
check bad-backend "$($bin --backend alsa 2>&1; echo $?)" "synos-audio: --backend: 'alsa' is not one of auto, pipewire, pulseaudio, fake, none
2"
check bad-option "$($bin --quiet 2>&1 | head -1)" "synos-audio: unknown option '--quiet'"
check none "$($bin --backend none --once 'get reason')" 'reason="started with --backend none"'
check none-answers "$($bin --backend none --once 'link a b' 2>&1)" 'error: there is no sound graph: started with --backend none'
check no-server "$($bin --once 'get available')" "available=false"
check auto-takes-pipewire "$($bin --once 'get backend')" "backend=pipewire"
check auto-takes-pulse "$(unset PIPEWIRE_REMOTE; $bin --once 'get backend')" "backend=pulseaudio"
check no-pulse "$($bin --backend pulseaudio --once 'get reason')" 'reason="cannot reach PulseAudio: Connection refused; trying every second"'
check read-only "$($bin --backend fake --read-only --once 'link synth fx' 2>&1)" 'error: synos-audio runs with --read-only'
check nothing-written "$(ls -A "$dir")" ""

start() {
  $bin --backend fake --root "$dir/root" --foreground > "$dir/out" 2> "$dir/err" &
  pid=$!
  n=0
  while [ ! -S "$dir/run/audio.sock" ] && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done
}
stop() { kill -TERM $pid; wait $pid; check exit-code $? 0; pid=; }
ask() { printf "$1" | python3 -c '
import os, socket, sys
s = socket.socket(socket.AF_UNIX); s.settimeout(0.7)
s.connect(os.environ["SYNOS_RUNTIME_DIR"] + "/audio.sock")
s.sendall(sys.stdin.buffer.read()); s.shutdown(socket.SHUT_WR)
while True:
    try: b = s.recv(65536)
    except socket.timeout: break   # a watcher is kept
    if not b: break
    sys.stdout.write(b.decode())'; }

start
check link "$(ask 'watch\nlink synth:output_FL fx:input_FL\nlink fx:output_FL synth\nroutes save\nset quantum=64\nget quantum_now\nlink fx fx\n' | sed 's/id=[0-9]*/id=N/')" \
"ok
[evt] link.added id=N from=synth:output_FL to=fx:input_FL
ok
[evt] rejected line=\"link fx:output_FL synth\" message=\"'synth' has no inputs\"
error: 'synth' has no inputs
saved=1 kept_absent=0
ok
[evt] clock.changed rate=48000 quantum=64 latency_ms=2.33 from=settings
[evt] setting.changed key=quantum value=64
ok
quantum_now=64
ok
[evt] rejected line=\"link fx fx\" message=\"that would make a loop: fx -> fx\"
error: that would make a loop: fx -> fx"
stop
start
check kept "$(ask 'get quantum_now\nget links\n' | sed 's/id=[0-9]*/id=N/')" "quantum_now=64
ok
links id=N from=synth:output_FL to=fx:input_FL state=active
ok"
stop
check stderr "$(cat "$dir/err")" ""
[ $failed = 0 ] && echo "program: all good"
exit $failed
