#!/bin/sh
# uninstall.sh — remove what install.sh put on this machine, and nothing else.
set -eu
prefix=$(dirname "$(dirname "$(dirname "$(readlink -f "$0")")")")
list=$prefix/share/synos/installed.txt
[ -e "$list" ] || { echo "uninstall.sh: no list of what was installed ($list)" >&2; exit 1; }
if [ -e "$prefix/share/synos/system-on" ]; then
  [ "$(id -u)" = 0 ] || { echo "uninstall.sh: this copy has system files: sudo $0" >&2; exit 1; }
  # An update keeps the group and its members.
  [ "${1:-}" = --for-update ] || "$prefix/bin/synos-setup" system-off
fi
kept=$(mktemp)
cp "$list" "$kept"
while read -r f; do rm -f "$f"; done < "$kept"
rm -f "$list"
# The folders that were made for these files, when nothing else is in them.
while read -r f; do
  case $f in "$prefix"/*|*/synos*) dir=$(dirname "$f") ;; *) continue ;; esac
  while [ "$dir" != "$prefix" ] && case $dir in "$prefix"/*) true ;; *) false ;; esac && rmdir "$dir" 2> /dev/null; do dir=$(dirname "$dir"); done
done < "$kept"
rm -f "$kept"
rmdir "$prefix" 2> /dev/null || true
if [ "$(id -u)" = 0 ]; then
  if [ -d /run/systemd/system ]; then systemctl daemon-reload || true; udevadm control --reload || true; fi
else systemctl --user daemon-reload 2> /dev/null || true; fi
echo "synos is removed. Your own files are still in ~/Videos/synos, ~/.config/synos, ~/.local/share/synos and ~/.local/state/synos."
