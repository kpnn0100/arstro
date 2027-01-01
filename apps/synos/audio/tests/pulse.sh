#!/bin/sh
# The PulseAudio back end against a PulseAudio of our own without a sound card: the machine's own is out of reach.
#   pulse.sh <synos-audio>
set -u
bin=$1
command -v pulseaudio > /dev/null && command -v pactl > /dev/null || { echo "SKIPPED: no pulseaudio here"; exit 77; }
dir=$(mktemp -d) || exit 1
pa= ; svc=
trap '[ -n "$svc" ] && kill "$svc" 2>/dev/null; [ -n "$pa" ] && kill "$pa" 2>/dev/null; wait; rm -r "${dir:?}"' EXIT
mkdir -m 700 "$dir/run" "$dir/home"
export HOME="$dir/home" XDG_RUNTIME_DIR="$dir/run" XDG_CONFIG_HOME="$dir/home" XDG_STATE_HOME="$dir/home" SYNOS_RUNTIME_DIR="$dir/s"
unset PIPEWIRE_REMOTE PIPEWIRE_RUNTIME_DIR PULSE_RUNTIME_PATH DBUS_SESSION_BUS_ADDRESS DISPLAY
export PULSE_SERVER="unix:$dir/pulse"
failed=0
check() { [ "$2" = "$3" ] || { echo "FAIL $1"; echo "  got  '$2'"; echo "  want '$3'"; failed=1; }; }
until_is() { # <what> <want> <command…>
  what=$1 want=$2; shift 2; n=0
  while got=$("$@" 2>&1); [ "$got" != "$want" ] && [ $n -lt 60 ]; do sleep 0.05; n=$((n + 1)); done
  check "$what" "$got" "$want"
}
server() {
  pulseaudio -n --daemonize=no --use-pid-file=no --exit-idle-time=-1 --disable-shm=yes --log-target=stderr \
    -L "module-native-protocol-unix auth-anonymous=1 socket=$dir/pulse" -L "module-null-sink sink_name=one sink_properties=device.description=First" -L "module-null-sink sink_name=two" > "$dir/pa.log" 2>&1 &
  pa=$!
  n=0; while ! pactl info > /dev/null 2>&1 && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done
}
ask() { printf '%s\n' "$1" | python3 -c '
import os, socket, sys
s = socket.socket(socket.AF_UNIX); s.settimeout(2)
s.connect(os.environ["SYNOS_RUNTIME_DIR"] + "/audio.sock")
s.sendall(sys.stdin.buffer.read()); s.shutdown(socket.SHUT_WR)
while True:
    b = s.recv(65536)
    if not b: break
    sys.stdout.write(b.decode())' | grep -v '^ok$'; }
node() { ask 'get nodes' | grep "name=$1 " | grep -o "$2=[^ ]*"; }

server
pactl set-default-sink one
$bin --root "$dir/root" --foreground > "$dir/out" 2> "$dir/err" &
svc=$!
n=0; while [ ! -S "$dir/s/audio.sock" ] && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done

check chosen "$(ask 'get backend')" 'backend=pulseaudio'
check there "$(ask 'get available')" 'available=true'
until_is output 'output=one' ask 'get output'
check described "$(node one description)" 'description=First'
ask 'output two' > /dev/null
until_is "the main output is really another" two pactl get-default-sink
until_is "and is shown" 'output=two' ask 'get output'
ask 'volume two 0.5' > /dev/null
until_is "the volume is set" 'volume=0.5' node two volume
check "on PulseAudio's own scale" "$(pactl get-sink-volume two | grep -o '50%' | head -1)" '50%'
ask 'volume two 0' > /dev/null
ask 'volume two 0.8' > /dev/null
until_is "it comes back from nothing" 'volume=0.8' node two volume
ask 'mute two true' > /dev/null
until_is "silent" 'Mute: yes' pactl get-sink-mute two
# Somebody else changes something.
pactl set-sink-mute two 0
until_is "what others do is seen" 'mute=false' node two mute
pactl load-module module-null-sink sink_name=three > /dev/null
until_is "a new device is seen" 'volume=1' node three volume
check "its rate is its own" "$(ask 'set rate=96000' | grep -c 'chooses the rate')" 1
check "no connections" "$(ask 'get links')" ''
# The server goes and comes back.
kill "$pa"; wait "$pa" 2> /dev/null
until_is "it has gone" 'available=false' ask 'get available'
server
until_is "it is back" 'available=true' ask 'get available'
until_is "with what it has now" 'volume=1' node two volume
kill -TERM "$svc"; wait "$svc"; check exit-code $? 0; svc=
check stderr "$(cat "$dir/err")" ''
[ $failed = 0 ] && echo "pulse: all good"
exit $failed
