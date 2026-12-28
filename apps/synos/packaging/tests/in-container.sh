#!/bin/sh
# Run by container.sh, inside a throwaway container, as root. Never on a machine somebody uses.
set -u
[ -f /.dockerenv ] || { echo "only inside a container"; exit 1; }
export DEBIAN_FRONTEND=noninteractive
fail() { echo "FAIL: $*"; exit 1; }
step() { echo; echo "== $*"; }
deb=$(ls /dist/synos_*.deb | head -1); tgz=$(ls /dist/synos-*.tar.gz | head -1)
# Files and groups. Left out: what apt itself writes, and the package's own state while it is only removed.
snapshot() { { find / -xdev \( -path /proc -o -path /sys -o -path /dev -o -path /run -o -path /tmp -o -path /var/cache -o -path /var/log \
  -o -path /var/lib/apt -o -path /var/lib/dpkg -o -path /tests -o -path /dist \) -prune -o ! -type d -print; cut -d: -f1 /etc/group | sed 's/^/group /'; } | sort; }

if [ "$1" = boot ]; then
  [ -x /lib/systemd/systemd ] || { apt-get update -qq && apt-get install -y -qq --no-install-recommends systemd libpam-systemd dbus dbus-user-session udev pipewire wireplumber > /tmp/apt.log 2>&1; } \
    || { cat /tmp/apt.log; fail "apt"; }
  exec /lib/systemd/systemd
fi

# For the two systemd parts; $uid is tester's.
as() { runuser -u tester -- env XDG_RUNTIME_DIR=/run/user/$uid HOME=/home/tester "$@"; }
answers() { as synos-cc services | grep -c 'answers=true'; }
waits() { n=0; until [ "$(answers)" = "$1" ]; do n=$((n+1)); [ $n -lt 100 ] || { as synos-cc services; as systemctl --user --no-pager status 'synos*' | tail -40; fail "$1 services should answer"; }; sleep 0.1; done; }

if [ "$1" = systemd ]; then
  . /etc/os-release; echo "$PRETTY_NAME, $(systemctl --version | head -1)"
  step "apt install, with systemd running"
  apt-get install -y -qq --no-install-recommends "$deb" > /tmp/apt.log 2>&1 || { cat /tmp/apt.log; fail "apt install"; }
  grep -A4 '^synos is installed' /tmp/apt.log || fail "it does not say what to do next"
  [ "$(systemctl is-enabled synos-cpufreq.service)" = enabled ] || fail "synos-cpufreq is not enabled"
  # It ran our file. Writing fails here and only here: a container's /sys is read only.
  journalctl -u synos-cpufreq.service --no-pager -o cat | grep -E 'Read-only|Failed|Finished' | sort | uniq -c | sort -rn | head -4
  step "a user's services"
  useradd -m -s /bin/bash tester; synos-setup user tester || fail user
  # "static" = nothing pulls it in.
  [ "$(systemctl --global is-enabled synos.target synos-shell.service | sort -u)" = static ] || fail "the package may enable nothing for a user"
  loginctl enable-linger tester; uid=$(id -u tester)
  n=0; until [ -S /run/user/$uid/bus ]; do n=$((n+1)); [ $n -lt 100 ] || fail "no user manager"; sleep 0.1; done
  as grep -E 'Max (realtime|locked|nice)' /proc/self/limits | sed 's/^/this shell:   /'
  grep -E 'Max (realtime|locked|nice)' "/proc/$(systemctl show -p MainPID --value user@$uid.service)/limits" | sed 's/^/user manager: /'
  grep -q 'Max realtime priority *89' "/proc/$(systemctl show -p MainPID --value user@$uid.service)/limits" || fail "limits.d did not reach the user's services"
  as systemctl --user start synos.target || fail "synos.target"
  waits 5; as synos-cc services
  as synos-cc guard get rt_granted | grep true || fail "real-time priority is not granted to a member"
  # A real PipeWire of the user, with no sound card.
  n=0; until as synos-cc audio get available | grep -q true; do n=$((n+1)); [ $n -lt 50 ] || { as synos-cc audio get reason; fail "synos-audio does not reach PipeWire"; }; sleep 0.1; done
  as synos-cc audio get backend; echo "synos-audio reached PipeWire $(dpkg-query -W -f '${Version}' pipewire)"
  step "a service that is killed comes back; the others do not notice"
  other=$(as systemctl --user show -p MainPID --value synos-guard); pid=$(as systemctl --user show -p MainPID --value synos-clock)
  kill -SEGV "$pid"; sleep 2; waits 5
  [ "$(as systemctl --user show -p MainPID --value synos-clock)" != "$pid" ] || fail "the same process"
  [ "$(as systemctl --user show -p MainPID --value synos-guard)" = "$other" ] || fail "the guard was started again"
  as systemctl --user stop synos.target; sleep 1; [ "$(answers)" = 0 ] || fail "they still run"
  step "synos-session starts the target, and stops it"
  as env SDL_VIDEO_DRIVER=dummy synos-session --window > /tmp/session.log 2>&1 & session=$!
  waits 6; as synos-cc shell quit > /dev/null 2>&1
  wait $session || { cat /tmp/session.log; fail "the session ended with an error"; }
  sleep 1; [ "$(answers)" = 0 ] || fail "the services still run after the session"
  step "kiosk: the shell starts by itself for this user, and starts again when it dies"
  synos-setup kiosk tester > /tmp/k; grep -q 'Nothing was changed' /tmp/k || fail "kiosk without --yes"
  [ ! -e /etc/systemd/system/getty@tty1.service.d ] || fail "it changed something"
  synos-setup kiosk tester --yes || fail kiosk
  systemctl cat getty@tty1.service | grep -q -- '--autologin tester' || fail "the autologin"
  systemd-analyze verify getty@tty1.service 2>&1 | grep -i kiosk && fail "the getty file"
  mkdir -p /home/tester/.config/environment.d; echo SDL_VIDEO_DRIVER=dummy > /home/tester/.config/environment.d/t.conf   # there is no screen here
  chown -R tester: /home/tester/.config
  exit 0
fi

if [ "$1" = kiosk ]; then
  # After a restart. Lingering stands in for the login on tty1, which a container does not have.
  uid=$(id -u tester)
  step "the machine was started again"
  waits 6; as synos-cc services
  pid=$(as systemctl --user show -p MainPID --value synos-shell); clock=$(as systemctl --user show -p MainPID --value synos-clock)
  kill -KILL $(grep -lx synos-shell /proc/[0-9]*/comm | cut -d/ -f3); sleep 3; waits 6
  [ "$(as systemctl --user show -p MainPID --value synos-shell)" != "$pid" ] || fail "the shell is the same process"
  [ "$(as systemctl --user show -p MainPID --value synos-clock)" = "$clock" ] || fail "the services did not outlive the shell"
  useradd -m other; loginctl enable-linger other; sleep 2
  runuser -u other -- env "XDG_RUNTIME_DIR=/run/user/$(id -u other)" systemctl --user --quiet is-active synos-shell && fail "it starts for another user too"
  step "remove"
  apt-get remove -y -qq synos > /tmp/apt.log 2>&1 || { cat /tmp/apt.log; fail remove; }
  ls /etc/systemd/system/getty@tty1.service.d /etc/systemd/user/synos-shell.service.d /etc/systemd/user/default.target.wants/synos-shell.service \
    /etc/systemd/system/multi-user.target.wants/synos-cpufreq.service 2>/dev/null && fail "left behind"
  getent group synos && fail "the group is still there"
  echo; echo "systemd: all good"
  exit 0
fi

. /etc/os-release; echo "$PRETTY_NAME, $(dpkg --print-architecture), kernel $(uname -r)"
apt-get update -qq || fail "no network"
useradd -m tester
# What it needs comes first and stays, so that what is compared is synos alone.
step "apt install ./$(basename "$deb")"
cp "$deb" /tmp/; deb=/tmp/$(basename "$deb")
[ -n "${RECOMMENDS:-}" ] && with= || with=--no-install-recommends
apt-get install -y -qq $with "$deb" > /tmp/apt.log 2>&1 || { tail -30 /tmp/apt.log; fail "apt install"; }
grep -A4 '^synos is installed' /tmp/apt.log || fail "it does not say what to do next"
dpkg -s synos | grep -E '^(Status|Version)'; dpkg --verify synos | grep -v /usr/share/doc
getent group synos || fail "no group synos"
[ -f /etc/security/limits.d/95-synos.conf ] || fail "no limits file"
step "the installed programs, as a normal user"
runuser -u tester -- sh /tests/installed.sh /usr || exit 1
step "synos-setup"
synos-setup user tester || fail "synos-setup user"
id -nG tester | grep -qw synos || fail "not in the group"
synos-setup user tester --remove && ! id -nG tester | grep -qw synos || fail "synos-setup user --remove"
synos-setup user tester > /dev/null
runuser -u tester -- synos-setup check | tail -3
etc() { find /etc/systemd | sort; }
etc > /tmp/etc
synos-setup kiosk tester > /dev/null && synos-setup kiosk tester --yes > /dev/null || fail kiosk
[ "$(etc | wc -l)" -gt "$(wc -l < /tmp/etc)" ] || fail "kiosk --yes wrote nothing"
synos-setup kiosk --off | grep -q 'Nothing was changed' || fail "kiosk --off without --yes"
[ -L /etc/systemd/user/default.target.wants/synos-shell.service ] || fail "it changed something"
synos-setup kiosk --off --yes > /dev/null || fail "kiosk --off --yes"
etc | diff /tmp/etc - || fail "kiosk --off left something"
if [ ! -e /dev/dri ]; then
  runuser -u tester -- synos-session > /tmp/s 2>&1 && fail "a session with no screen must fail"
  cat /tmp/s; grep -q 'there is no screen' /tmp/s || fail "it does not say why"
fi
step "synos-session --window without systemd (SDL's dummy screen)"
R=/tmp/run-t; install -d -m 700 -o tester $R
as() { runuser -u tester -- env XDG_RUNTIME_DIR=$R HOME=/home/tester SDL_VIDEO_DRIVER=dummy "$@"; }
as synos-session --window > /tmp/session.log 2>&1 & session=$!
n=0; until [ "$(as synos-cc services | grep -c answers=true)" = 6 ]; do n=$((n+1)); [ $n -lt 100 ] || { as synos-cc services; cat /tmp/session.log; fail "not all six answer"; }; sleep 0.1; done
as synos-cc services
{ echo '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"synos_run","arguments":{"service":"clock","lines":"play"}}}'; sleep 0.5; } \
  | as synos-cc mcp --read-only 2>/dev/null | grep -o '"isError":true' || fail "mcp --read-only let a change through"
as synos-cc audio get available; as synos-cc audio get reason; as synos-cc control get backend; as synos-cc video get available
as synos-cc shell quit > /dev/null 2>&1; wait $session || { cat /tmp/session.log; fail "the session ended with an error"; }
grep -l '^synos-' /proc/[0-9]*/comm 2>/dev/null | grep . && fail "something still runs"
step "an update to a higher number keeps the group, its members and the user's files"
mkdir -p /home/tester/.config/synos; echo 'accent = teal' > /home/tester/.config/synos/mine
dpkg-deb -R "$deb" /tmp/new && sed -i 's/^Version: .*/Version: 99.0/' /tmp/new/DEBIAN/control && dpkg-deb -b /tmp/new /tmp/synos_99.0.deb > /dev/null || fail "repack"
apt-get install -y -qq /tmp/synos_99.0.deb > /tmp/apt.log 2>&1 || { cat /tmp/apt.log; fail "update"; }
[ "$(dpkg-query -W -f '${Version}' synos)" = 99.0 ] || fail "the version"
[ -f /home/tester/.config/synos/mine ] || fail "a setting is gone"
apt-get install -y -qq --reinstall --allow-downgrades "$deb" > /tmp/apt.log 2>&1 || fail "reinstall"
id -nG tester | grep -qw synos || fail "the member is gone after an update"
mkdir -p /home/tester/.config/synos /home/tester/Videos/synos; echo take > /home/tester/Videos/synos/a
step "apt remove, apt purge"
snapshot > /tmp/with
dpkg -L synos | sort > /tmp/files
apt-get remove -y -qq synos > /tmp/apt.log 2>&1 || { cat /tmp/apt.log; fail "remove"; }
snapshot > /tmp/removed
while read -r f; do [ -d "$f" ] || [ ! -e "$f" ] || echo "after remove: $f"; done < /tmp/files > /tmp/left
cat /tmp/left; [ "$(cat /tmp/left)" = "after remove: /etc/security/limits.d/95-synos.conf" ] || fail "remove left more than its one settings file"
getent group synos && fail "the group is still there"
apt-get purge -y -qq synos > /tmp/apt.log 2>&1 || fail "purge"
grep '^synos:\|Settings), ~' /tmp/apt.log || fail "purge does not say what it leaves"
snapshot > /tmp/purged
grep -i synos /tmp/purged | grep -v '^/home/tester/' && fail "left after purge"
grep -vxFf /tmp/with /tmp/purged | grep . && fail "new files after purge"
[ -f /home/tester/Videos/synos/a ] || fail "it deleted a take"
echo "clean: no synos file outside /home, no group"

step "the tarball: install.sh --system, then uninstall.sh"
snapshot > /tmp/before
mkdir /tmp/t; tar -xzf "$tgz" -C /tmp/t
/tmp/t/*/install.sh --system > /tmp/i 2>&1 || { cat /tmp/i; fail "install.sh --system"; }
cat /tmp/i; getent group synos > /dev/null || fail "no group"
grep -q ExecStart=/opt/synos/bin/synos-clock /etc/systemd/user/synos-clock.service || fail "the unit"
grep -q '/etc/tmpfiles.d/' /etc/systemd/system/synos-cpufreq.service || fail "the cpufreq unit"
runuser -u tester -- sh /tests/installed.sh /opt/synos | tail -1
/usr/local/bin/synos-setup user tester > /dev/null || fail "setup"
/tmp/t/*/install.sh --system > /tmp/i 2>&1 || { cat /tmp/i; fail "over it"; }
id -nG tester | grep -qw synos || fail "the member is gone after an update"
/opt/synos/share/synos/uninstall.sh || fail "uninstall.sh"
snapshot > /tmp/after
diff /tmp/before /tmp/after || fail "not as before"
[ ! -e /opt/synos ] || fail "/opt/synos is still there"
echo; echo "container: all good"
