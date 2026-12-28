#!/bin/sh
# install.sh — install synos from this folder, on a machine without dpkg (R-PKGS-8).
#
#   ./install.sh                          for you only: ~/.local/synos
#   sudo ./install.sh --system            for everybody: /opt/synos, and the files the system needs
#   sudo ./install.sh                     /opt/synos and nothing outside it
#   --prefix <dir>                        another place
#
# To remove it: <prefix>/share/synos/uninstall.sh
set -eu
from=$(dirname "$(readlink -f "$0")")
die() { echo "install.sh: $*" >&2; exit 1; }
prefix= system=
while [ $# -gt 0 ]; do
  case $1 in
    --prefix) prefix=${2:-}; [ -n "$prefix" ] || die "--prefix needs a folder"; shift ;;
    --system) system=1 ;;
    -h|--help) sed -n '2,/^set/{/^#/s/^# \{0,1\}//p}' "$0"; exit 0 ;;
    *) die "unknown option '$1'" ;;
  esac
  shift
done
if [ "$(id -u)" = 0 ]; then root=1; : "${prefix:=/opt/synos}"
else root=; : "${prefix:=${HOME:?}/.local/synos}"; [ -z "$system" ] || die "--system needs an administrator: sudo $0 --system"; fi
case $prefix in /*) ;; *) die "--prefix must start with /" ;; esac
case $prefix in *[!A-Za-z0-9/._+@-]*) die "the folder's name may have letters, digits and / . _ + @ - only: '$prefix'" ;; esac
case $prefix in /|/usr|/usr/local) die "$prefix belongs to others too: choose a folder of its own" ;; esac
[ "$(uname -m)" = "$(cat "$from/machine")" ] || die "this copy is for $(cat "$from/machine"), and this machine is $(uname -m)"
if [ -n "$system" ] && [ -e /usr/bin/synos-shell ]; then die "the synos package is installed: remove it first (sudo apt remove synos)"; fi

# What the programs need, before anything is written.
missing=$(for f in "$from"/tree/bin/synos-* "$from"/tree/lib/synos/apps/*/bin/*; do
  ldd "$f" 2> /dev/null; done | sed -n 's/^[[:space:]]*\(.*\) => not found.*/\1/p' | sort -u)
[ -z "$missing" ] || die "this machine has no $(echo $missing). Install the packages that hold them, then run this again.
On Debian and Ubuntu: sudo apt install libcairo2 libfreetype6 libasound2 libpipewire-0.3-0
(from Ubuntu 24.04 and Debian 13 on, the last two names end in t64)"
"$from/tree/bin/synos-cc" --help > /dev/null 2>&1 || die "the programs do not run here: $("$from/tree/bin/synos-cc" --help 2>&1 | tail -1)"

list=$prefix/share/synos/installed.txt
first=first
if [ -e "$list" ]; then first=; sh "$prefix/share/synos/uninstall.sh" --for-update > /dev/null; fi
mkdir -p "$prefix/share/synos"
: > "$list"
put() { # <file> <where> <mode>   noted first, so that a stop half-way can still be undone
  echo "$2" >> "$list"
  mkdir -p "$(dirname "$2")"
  # Programs move as they are; a text file learns where the programs are.
  case $1 in
    */systemd/*|*.desktop) sed -e "s|/usr/bin/|$prefix/bin/|g" -e "s|/usr/lib/tmpfiles.d/|/etc/tmpfiles.d/|g" "$1" > "$2" ;;
    *) cp "$1" "$2" ;;
  esac
  chmod "$3" "$2"
}
link() { # <program>  <dir>   never over somebody else's file
  if [ -e "$2/$1" ] || [ -L "$2/$1" ]; then echo "left alone: $2/$1 is there already"; return; fi
  mkdir -p "$2"; ln -s "$prefix/bin/$1" "$2/$1"; echo "$2/$1" >> "$list"
}
(cd "$from/tree" && find bin lib/synos share/synos share/doc -type f) > "$list.new"
while read -r f; do
  if [ -x "$from/tree/$f" ]; then put "$from/tree/$f" "$prefix/$f" 755; else put "$from/tree/$f" "$prefix/$f" 644; fi
done < "$list.new"
rm "$list.new"
put "$from/uninstall.sh" "$prefix/share/synos/uninstall.sh" 755

if [ -n "$system" ]; then
  for f in "$from"/tree/lib/systemd/user/*; do put "$f" "/etc/systemd/user/${f##*/}" 644; done
  put "$from/tree/lib/systemd/system/synos-cpufreq.service" /etc/systemd/system/synos-cpufreq.service 644
  put "$from/tree/lib/sysusers.d/synos.conf" /etc/sysusers.d/synos.conf 644
  put "$from/tree/lib/tmpfiles.d/synos-cpufreq.conf" /etc/tmpfiles.d/synos-cpufreq.conf 644
  put "$from/tree/lib/udev/rules.d/90-synos.rules" /etc/udev/rules.d/90-synos.rules 644
  put "$from/tree/share/synos/system/95-synos.conf" /etc/security/limits.d/95-synos.conf 644
  put "$from/tree/share/wayland-sessions/synos.desktop" /usr/share/wayland-sessions/synos.desktop 644
  put "$from/tree/share/xsessions/synos-x11.desktop" /usr/share/xsessions/synos-x11.desktop 644
  put "$from/tree/share/applications/synos-window.desktop" /usr/share/applications/synos-window.desktop 644
  for p in "$prefix"/bin/*; do link "${p##*/}" /usr/local/bin; done
  touch "$prefix/share/synos/system-on"; echo "$prefix/share/synos/system-on" >> "$list"
  "$prefix/bin/synos-setup" system-on $first
  echo "synos is in $prefix. Next: sudo synos-setup user <your name>, then log out and in."
elif [ -z "$root" ]; then
  for f in "$from"/tree/lib/systemd/user/*; do put "$f" "${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user/${f##*/}" 644; done
  put "$from/tree/share/applications/synos-window.desktop" "${XDG_DATA_HOME:-$HOME/.local/share}/applications/synos-window.desktop" 644
  for p in "$prefix"/bin/*; do link "${p##*/}" "$HOME/.local/bin"; done
  systemctl --user daemon-reload 2> /dev/null || true
  cat <<T
synos is in $prefix, for you only. Without an administrator these are missing:
  - real-time priority for sound, clock and MIDI (rtprio 89)   smaller buffers may drop out
  - locked memory (memlock unlimited)                          the same, when RAM is short
  - raised picture threads (nice -11)
  - full processor speed and no deep sleep in Live mode        the governor, /dev/cpu_dma_latency
  - keeping USB sound devices awake
  - "synos" on the login screen, and synos-setup kiosk
For all of them: sudo $from/install.sh --system
T
else
  echo "synos is in $prefix. Nothing outside it was touched, so nobody has its real-time rights: --system gives them."
fi
echo "Try it in a window: $prefix/bin/synos-session --window"
