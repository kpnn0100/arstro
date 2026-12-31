#!/bin/sh
# The installed tree, run with an empty environment and no screen (R-PKGS-13).
#   installed.sh <prefix> [<a folder that stands for the machine, for the guard>]
# Changes nothing outside a private folder: fake sound and MIDI, the test pattern, a guard that has a made-up root.
set -u
P=${1:?}; machine=${2:-}
W=$(mktemp -d /dev/shm/synos-inst-XXXXXX 2>/dev/null || mktemp -d) || exit 1
pids=
stop() { for p in $pids; do kill "$p" 2>/dev/null; done; for p in $pids; do wait "$p" 2>/dev/null; done; pids=; }
trap 'stop; rm -rf "${W:?}"' EXIT
fail() { echo "FAIL: $*"; tail -n 5 "$W"/*.log 2>/dev/null; exit 1; }
[ -n "$machine" ] || { machine=$W/machine; mkdir "$machine"; }
mkdir -p "$W/home" "$W/run"; chmod 700 "$W/run"
# One word list, so that a program started with & is the program itself and not a shell around it.
E="env -i HOME=$W/home PATH=/usr/bin:/bin SYNOS_RUNTIME_DIR=$W/run XDG_RUNTIME_DIR=$W/run XDG_CONFIG_HOME=$W/home/c XDG_STATE_HOME=$W/home/s XDG_DATA_HOME=$W/home/d SDL_VIDEO_DRIVER=dummy"
cc() { $E "$P/bin/synos-cc" "$@"; }

# 1. Every program finds its libraries, and none looks where only the build machine has them.
for f in "$P"/bin/synos-* "$P"/lib/synos/*.so* "$P"/lib/synos/apps/*/bin/*; do
  case $(head -c 4 "$f" | tr -d '\0') in *ELF*) ;; *) continue ;; esac
  $E ldd "$f" > "$W/ldd.txt" 2>&1; grep -q 'not found' "$W/ldd.txt" && fail "$f: $(grep 'not found' "$W/ldd.txt")"
  grep -qE '/usr/local|/dev/shm/synos-pkg|/home/' "$W/ldd.txt" && [ "${P#/usr/local}" = "$P" ] \
    && grep -vF "$P/" "$W/ldd.txt" | grep -qE '=> (/usr/local|/home/)' && fail "$f uses a library of the build machine: $(cat "$W/ldd.txt")"
  if command -v readelf > /dev/null; then
    path=$(readelf -d "$f" | sed -n 's/.*R\(UN\)\{0,1\}PATH.*\[\(.*\)\]/\2/p')
    case $path in ''|'$ORIGIN/../lib/synos') ;; *) fail "$f looks for libraries in $path" ;; esac
  fi
done

# 2. The services, together.
run() { name=$1; shift; $E "$P/bin/synos-$name" "$@" > "$W/$name.log" 2>&1 & pids="$pids $!"; }
run clock; run control --backend fake; run net --backend fake; run audio --backend fake; run guard --root "$machine"; run video --root "$W/video"
printf 'wait 3000000\n' > "$W/script"
run shell --headless --size 1280x800 --script "$W/script" --control "$W/run/shell.sock" --services "$W/run"
want="audio clock control guard net shell video"
n=0
until [ "$(cc services 2>/dev/null | grep 'answers=true' | sed 's/.*name=\([a-z]*\).*/\1/' | sort | tr '\n' ' ')" = "$want " ]; do
  n=$((n+1)); [ $n -lt 100 ] || { cc services; fail "not every service answers (wanted: $want)"; }
  sleep 0.1
done
cc services
cc guard check | grep -q '^summary ' || fail "the guard's report"

# 3. The shell lists every bundle that is installed, and opens each.
cc shell state > "$W/state"
count=0
for dir in "$P"/lib/synos/apps/*/; do
  id=$(basename "$dir"); count=$((count+1))
  grep -q "^app $id " "$W/state" || { grep '^app ' "$W/state"; fail "the shell does not list $id"; }
  cc shell app launch "$id" > /dev/null || fail "app launch $id"
  n=0
  until cc shell state | grep -q "^task .*app=$id .*state=running"; do
    n=$((n+1)); [ $n -lt 80 ] || { cc shell state | grep '^task'; fail "$id does not start"; }
    sleep 0.1
  done
  echo "opened $id"
done
[ $count -gt 0 ] || fail "no system app is installed"

# 4. An agent.
tools=$( { printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05","capabilities":{},"clientInfo":{"name":"t","version":"1"}}}' \
  '{"jsonrpc":"2.0","id":2,"method":"tools/list"}'; sleep 0.3; } | cc mcp 2>/dev/null | grep '"id":2' | grep -o '"name":"synos_[a-z_]*"' | sort -u | wc -l)
[ "$tools" -ge 5 ] || fail "synos-cc mcp lists $tools tools"
echo "synos-cc mcp: $tools tools"

# 5. A clean end.
for p in $pids; do kill -0 "$p" 2>/dev/null || fail "a program ended by itself"; done
cc shell quit > /dev/null 2>&1   # a headless shell has no signal handler; the others end on SIGTERM
sleep 0.5
stop
[ -z "$(find "$W/run" -name '*.sock')" ] || fail "sockets are left: $(ls "$W/run")"
echo "installed: all good ($count apps)"
