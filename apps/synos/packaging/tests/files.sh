#!/bin/sh
# The scripts and small files as they are in the repository; needs no build.   files.sh <packaging>
set -u
cd "${1:?}" || exit 1
failed=0
bad() { echo "FAIL: $*"; failed=1; }
for s in build-package.sh bin/* tarball/*.sh debian/postinst debian/prerm debian/postrm tests/*.sh; do
  sh -n "$s" || bad "$s"
  [ -x "$s" ] || case $s in tests/*) ;; *) bad "$s cannot be run" ;; esac
done
if command -v shellcheck > /dev/null; then shellcheck -S warning -e SC2086,SC1007 build-package.sh bin/* tarball/*.sh debian/postinst debian/prerm debian/postrm tests/installed.sh tests/package.sh tests/tarball.sh || failed=1
else echo "note: no shellcheck here"; fi
if command -v desktop-file-validate > /dev/null; then desktop-file-validate session/synos-window.desktop || failed=1; fi
grep -qE '^[0-9]+\.[0-9]+\.[0-9]+$' ../VERSION || bad "VERSION is not a number like 1.2.3"
# The target wants every service that has a unit, and the other way round.
for u in systemd/user/synos-*.service; do
  n=${u##*/}; [ $n = synos-shell.service ] || grep -q "^Wants=.*$n" systemd/user/synos.target || bad "synos.target does not want $n"
done
# synos-setup: what must be refused, and that nothing is promised without --yes.
S=bin/synos-setup
sh $S nonsense > /dev/null 2>&1; [ $? = 2 ] || bad "an unknown word must be refused"
sh $S kiosk > /dev/null 2>&1 && bad "kiosk needs a name"
sh $S kiosk no-such-user-here > /dev/null 2>&1 && bad "kiosk must refuse an unknown user"
sh $S kiosk root > /dev/null 2>&1 && bad "kiosk must refuse root"
if [ "$(id -u)" != 0 ]; then sh $S user "$(id -un)" > /dev/null 2>&1 && bad "user needs an administrator"; fi
# synos-session with no screen at all says so (only where there is none).
if ! ls /dev/dri/card* > /dev/null 2>&1; then
  env -i PATH=/usr/bin:/bin sh bin/synos-session 2>&1 | grep -q 'there is no screen' || bad "synos-session must say that there is no screen"
fi
[ $failed = 0 ] && echo "files: all good"
exit $failed
