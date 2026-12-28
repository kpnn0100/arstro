#!/bin/sh
# synos-cc and its MCP server against the REAL shell, headless, with no app processes:
#   realShell.sh <synos-shell> <synos-cc>
set -eu
SHELL_BIN=$1; CC=$2
W=$(mktemp -d /dev/shm/synos-mcprs-XXXXXX)
PID=
trap 'kill $PID 2>/dev/null || true; rm -rf "$W"' EXIT
fail() { echo "FAIL: $1"; echo "--- output ---"; cut -c1-600 "$W/out.txt" 2>/dev/null; exit 1; }
has() { grep -q -- "$1" "$W/out.txt" || fail "expected: $1"; }
export SYNOS_RUNTIME_DIR="$W/run" XDG_STATE_HOME="$W/state" XDG_CONFIG_HOME="$W/config" HOME="$W" DISPLAY=
mkdir -p "$W/run" "$W/apps/test.none"
printf 'id = test.none\nname = None\nversion = 1\nexec = bin/none\n' > "$W/apps/test.none/manifest.synos"
echo 'wait 3000000' > "$W/s"
"$SHELL_BIN" --headless --size 800x480 --script "$W/s" --apps "$W/apps" --control "$W/run/shell.sock" > "$W/shell.log" 2>&1 & PID=$!
i=0; while [ ! -S "$W/run/shell.sock" ]; do i=$((i+1)); [ $i -lt 200 ] || fail "the shell did not start"; sleep 0.05; done

"$CC" services > "$W/out.txt";                    has '^service name=shell answers=true'
"$CC" shell set device-name="Stage left" > "$W/out.txt" || fail "set"
"$CC" shell get device-name > "$W/out.txt";       has 'Stage left'
"$CC" state > "$W/out.txt";                       has '^shell setting device-name="Stage left"'
"$CC" api --json > "$W/out.txt";                  has '"shell":{"running":true'; has '"shot"'
"$CC" shell nav nowhere > "$W/out.txt" 2>&1 && fail "a refusal must exit non-zero"; has 'unknown command'
( timeout 2 "$CC" watch > "$W/watch.txt" 2>&1 || true ) & sleep 0.7
"$CC" shell shade open > /dev/null; wait $!
cp "$W/watch.txt" "$W/out.txt";                   has '^shell shade.changed open=true'

call() { printf '{"jsonrpc":"2.0","id":%s,"method":"tools/call","params":{"name":"%s","arguments":%s}}\n' "$1" "$2" "$3"; }
{ call 1 synos_run '{"service":"shell","lines":"nav home\nset volume=0.3"}'
  call 2 synos_screen '{}'
  call 3 synos_app '{"action":"list"}'
  call 4 synos_app '{"action":"close","app":"test.none"}'
  sleep 0.2; } | "$CC" mcp > "$W/out.txt" 2> "$W/err.txt"
has '"id":1.*shell setting.changed key=volume value=0.3.*"isError":false'
has '"id":2.*800x480 px.*"type":"image","data":"iVBORw0KGgo.*"isError":false'
has '"id":3.*app test.none'
has '"id":4.*test.none is not running.*"isError":true'

# Live mode as the shell itself has it: refused here, and refused there when the mark is on the line.
"$CC" shell live on > /dev/null || fail "live on"
{ call 1 synos_run '{"service":"shell","lines":"state\nnav home"}'
    call 2 synos_screen '{}'
    sleep 0.2; } | "$CC" mcp > "$W/out.txt" 2> "$W/err.txt"
has '"id":1.*live=true.*error: live mode — the agent is read-only: shell nav home.*"isError":true'
has '"id":1.*agent=1'
has '"id":2.*"type":"image"'
"$CC" shell --origin agent nav home > "$W/out.txt" 2>&1 && fail "the shell let a marked line through in Live mode"
"$CC" shell live off > /dev/null
sleep 0.2; "$CC" shell state > "$W/out.txt";     has '^agent=0'
echo "ok"
