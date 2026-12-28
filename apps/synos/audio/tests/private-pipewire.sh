#!/bin/sh
# synos-audio against a REAL PipeWire of its own (R-AUDIO-22): a second daemon on a private socket with no
# sound card, no D-Bus and no session manager, only silent null devices. Run by hand; it is not in ctest.
#   private-pipewire.sh <dir with synos-audio and synos-tone> [--keep]
# The machine's own PipeWire cannot be reached from here: every program gets another directory AND
# another socket name, and the daemon loads nothing that opens a device.
set -u
bins=$(cd "$1" && pwd) || exit 2
dir=$(mktemp -d /dev/shm/synos-pw-XXXXXX) || exit 1
pids=
cleanup() { [ -n "$pids" ] && kill $pids 2>/dev/null; wait 2>/dev/null; [ "${keep:-}" ] && echo "kept $dir" || rm -r "${dir:?}"; }
[ "${2:-}" = --keep ] && keep=1
trap cleanup EXIT
export XDG_RUNTIME_DIR="$dir" PIPEWIRE_RUNTIME_DIR="$dir" PIPEWIRE_REMOTE=synos-private SYNOS_RUNTIME_DIR="$dir/run"
unset DBUS_SESSION_BUS_ADDRESS DISPLAY PIPEWIRE_CORE PIPEWIRE_CONFIG_DIR PIPEWIRE_CONFIG_NAME 2>/dev/null

null() { # <name> <class> <positions>
  echo "{ factory = adapter args = { factory.name = support.null-audio-sink node.name = $1 node.description = $1 media.class = $2 audio.position = \"$3\" object.linger = true } }"
}
cat > "$dir/private.conf" <<EOF
context.properties = {
  core.daemon = true
  core.name = synos-private
  support.dbus = false
  default.clock.rate = 48000
  default.clock.quantum = 1024
  default.clock.min-quantum = 16
  default.clock.max-quantum = 2048
}
context.spa-libs = { audio.convert.* = audioconvert/libspa-audioconvert support.* = support/libspa-support }
context.modules = [
  { name = libpipewire-module-protocol-native }
  { name = libpipewire-module-profiler }
  { name = libpipewire-module-metadata }
  { name = libpipewire-module-spa-node-factory }
  { name = libpipewire-module-client-node }
  { name = libpipewire-module-access }
  { name = libpipewire-module-adapter }
  { name = libpipewire-module-link-factory }
]
context.objects = [
  { factory = metadata args = { metadata.name = default } }
  { factory = spa-node-factory args = { factory.name = support.node.driver node.name = Dummy-Driver node.group = pipewire.dummy priority.driver = 20000 } }
  $(null synos-test-out Audio/Sink "FL,FR")
  $(null synos-test-second Audio/Sink "FL,FR")
]
EOF
pipewire -c "$dir/private.conf" > "$dir/pipewire.log" 2>&1 &
daemon=$!
pids="$daemon"
n=0; while [ ! -S "$dir/synos-private" ] && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done
[ -S "$dir/synos-private" ] || { echo "the private daemon did not start:"; cat "$dir/pipewire.log"; exit 1; }

# A sink has no ports until a session manager configures it; here this script is the session manager.
ports() {
  for id in $(pw-cli ls Node | awk '/^\tid/ { sub(",", "", $2); id = $2 } /node.name = "synos-test-(out|second)"/ { print id }'); do
    pw-cli s "$id" PortConfig "{ direction: Input, mode: dsp, monitor: true, format: { mediaType: audio, mediaSubtype: raw, format: F32P, rate: 48000, channels: 2, position: [ FL FR ] } }" > "$dir/pw-cli.log" 2>&1
  done
}
ports

"$bins/synos-audio" --root "$dir/root" --foreground > "$dir/events" 2> "$dir/err" &
service=$!
pids="$pids $service"
n=0; while [ ! -S "$dir/run/audio.sock" ] && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done

failed=0
ask() { printf '%s\n' "$1" | python3 -c '
import os, socket, sys
s = socket.socket(socket.AF_UNIX); s.settimeout(5)
s.connect(os.environ["SYNOS_RUNTIME_DIR"] + "/audio.sock")
s.sendall(sys.stdin.buffer.read()); s.shutdown(socket.SHUT_WR)
while True:
    b = s.recv(65536)
    if not b: break
    sys.stdout.write(b.decode())' | grep -v '^ok$'; }
has() { # <what> <text> <pattern>
  if printf '%s\n' "$2" | grep -q -- "$3"; then echo "ok   $1"; else echo "FAIL $1: no '$3' in:"; printf '%s\n' "$2" | sed 's/^/     /'; failed=1; fi
}
event() { # <what> <pattern>: within 3 s
  n=0; while ! grep -q -- "$2" "$dir/events" && [ $n -lt 60 ]; do sleep 0.05; n=$((n + 1)); done
  has "$1" "$(cat "$dir/events")" "$2"
}
state=$(ask state)
has "it connects" "$state" '^available=true'
has "it lists a sink" "$state" 'nodes id=.* name=synos-test-out .*kind=sink'
has "the graph's settings" "$state" '^quantum_now=1024'

"$bins/synos-tone" --name synos-test-a --freq 1000 > "$dir/a" 2>&1 & a=$!
"$bins/synos-tone" --name synos-test-b > "$dir/b" 2>&1 & b=$!
pids="$pids $a $b"
event "an app's node appears" 'node.added .*name=synos-test-a'
sleep 0.5
has "link" "$(ask 'link synos-test-a synos-test-out')x" '^x'
event "a real link is made" 'link.added .*from=synos-test-a:out_2 to=synos-test-out:playback_FR'
has "pw-link sees it too" "$(pw-link -l 2>&1)" 'synos-test-a:out_1'
sleep 0.5
has "blocks are read from the running graph" "$(ask 'get clock_from')" running
has "a loop is refused" "$(ask 'link synos-test-out synos-test-out')" 'error: that would make a loop: synos-test-out -> synos-test-out'

ask 'set quantum=128 rate=96000' > /dev/null
event "rate and quantum are in force" 'clock.changed rate=96000 quantum=128 .*from=running'
has "PipeWire says so too" "$(pw-metadata -n settings)" "clock.force-quantum' value:'128'"
ask 'set quantum=auto rate=auto' > /dev/null
sleep 1.5
# 0.3.48 gives the buffer back at once but keeps a RUNNING graph at its last rate until it has been idle.
has "and what really runs is shown" "$(ask 'get rate_now
get quantum_now
get clock_from' | tr '\n' ' ')" 'clock_from=running'
ask 'get rate_now
get quantum_now' | sed 's/^/     /'
has "PipeWire says so too" "$(pw-metadata -n settings)" "clock.force-quantum' value:'0'"

ask 'volume synos-test-out 0.5' > /dev/null
event "volume" 'volume.changed node=synos-test-out volume=0.5 mute=false'
ask 'mute synos-test-out on' > /dev/null
event "mute" 'volume.changed node=synos-test-out volume=0.5 mute=true'

# The session manager's part, played by this script: it answers `configured` with the real default.
ask 'output synos-test-second' > /dev/null
sleep 0.3
has "the wish for a main output is written" "$(pw-metadata -n default)" "default.configured.audio.sink' value:'{ \"name\": \"synos-test-second\" }"
event "no session manager answers, and that is said" 'request.failed what=output'
pw-metadata -n default 0 default.audio.sink '{ "name": "synos-test-second" }' Spa:String:JSON > /dev/null
event "main output" 'output.changed node=synos-test-second'

ask 'link synos-test-b synos-test-second' > /dev/null
sleep 0.3
has "routes are kept" "$(ask 'routes save')" 'saved=4'
kill $a; wait $a
has "the app says how it ran" "$(cat "$dir/a")" 'node=synos-test-a rate=.* realtime='
sed -n 's/^/     /p' "$dir/a"
event "its links go with it" 'link.removed .*from=synos-test-a:out_1'
pw-metadata -n default 0 default.audio.sink '{ "name": "synos-test-out" }' Spa:String:JSON > /dev/null
"$bins/synos-tone" --name synos-test-a --quantum 256 > "$dir/a" 2>&1 & a=$!
pids="$pids $a"
event "and come back with it" 'route.restored from=synos-test-a:out_2'
sleep 0.5
event "the app's wish for a smaller block is met" 'clock.changed rate=[0-9]* quantum=\(256\|512\) .*from=running'

ask 'measure seconds=2' > /dev/null
event "measure" 'measure.done .*blocks=[1-9]'
ask 'get measurements' | sed 's/^/     /'
xruns=$(ask 'get xruns')
"$bins/synos-tone" --name synos-test-late --overload 40 --seconds 2 > "$dir/late" 2>&1 & late=$!
pids="$pids $late"
event "the late app is there" 'node.added .*name=synos-test-late'
sleep 0.3
ask 'link synos-test-late synos-test-out' > /dev/null
event "a drop-out is counted" '^\[evt\] xrun '
wait $late
echo "     before: $xruns   after: $(ask 'get xruns')   by: $(ask 'get last_xrun_node')"
grep '^\[evt\] xrun ' "$dir/events" | tail -2 | sed 's/^/     /'

"$bins/synos-tone" --name synos-test-ping --ping --seconds 4 > "$dir/ping" 2>&1 & ping=$!
pids="$pids $ping"
event "the ping is there" 'node.added .*name=synos-test-ping-in'
sleep 0.3
# A sink's monitor is before its volume and mute.
ask 'link synos-test-ping synos-test-out
link synos-test-out:monitor_FL synos-test-ping-in' > /dev/null
wait $ping
has "a way out and in is measured" "$(cat "$dir/ping")" '^measured heard='
sed 's/^/     /' "$dir/ping"

links=$(pw-link -l | grep -c -- '|->')
kill -TERM $service; wait $service
has "the service ends well" "$?" '^0'
has "its links outlive it ($links)" "$(pw-link -l | grep -c -- '|->')" "^$links\$"
"$bins/synos-audio" --root "$dir/root" --foreground > "$dir/events" 2>> "$dir/err" &
service=$!
pids="$pids $service"
event "it finds the graph again" 'available.changed available=true'
kill $daemon; wait $daemon
event "PipeWire goes away" 'available.changed available=false'
has "with a reason" "$(ask 'get reason')" 'PipeWire'
rm -f "$dir/synos-private" "$dir/synos-private.lock"
pipewire -c "$dir/private.conf" >> "$dir/pipewire.log" 2>&1 & pids="$pids $!"
sleep 2.5
has "and comes back" "$(ask 'get available')" 'available=true'
has "nothing on stderr" "$(wc -c < "$dir/err")" '^0'
[ -s "$dir/err" ] && cat "$dir/err"
[ $failed = 0 ] && echo "private PipeWire: all good"
exit $failed
