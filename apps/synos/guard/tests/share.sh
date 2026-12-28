#!/bin/sh
# The files the package installs, run by systemd's own tools in a private root. Exit 77: no such tools.
#   share.sh <guard/share> <makeTree>
set -u
share=$1
tree=$2
command -v systemd-tmpfiles > /dev/null && command -v systemd-sysusers > /dev/null || exit 77
dir=$(mktemp -d /dev/shm/synos-share-XXXXXX 2>/dev/null || mktemp -d) || exit 1
trap 'rm -rf "${dir:?}"' EXIT
failed=0
check() { # <what> <got> <want>
  [ "$2" = "$3" ] || { echo "FAIL $1"; echo "  got  '$2'"; echo "  want '$3'"; failed=1; }
}
"$tree" desktop "$dir" || exit 1
mkdir -p "$dir/etc" "$dir/usr/lib/tmpfiles.d"
# A normal user can give files to nobody else, so here the group synos is the tester's own, and the
# owner "root" (which systemd knows by heart) is written "tester". The rest of the file is as shipped.
echo "synos:x:$(id -g):" > "$dir/etc/group"
echo "tester:x:$(id -u):$(id -g)::/:/bin/sh" > "$dir/etc/passwd"
sed "s/ root synos / tester synos /" "$share/tmpfiles.d/synos-cpufreq.conf" > "$dir/usr/lib/tmpfiles.d/synos-cpufreq.conf"
cpu=$dir/sys/devices/system/cpu/cpufreq
check before "$(stat -c %a "$cpu/policy0/scaling_governor")" 444
systemd-tmpfiles --root="$dir" --create synos-cpufreq.conf || failed=1
for p in 0 1 2 3; do
  check "policy$p" "$(stat -c %a "$cpu/policy$p/scaling_governor" "$cpu/policy$p/energy_performance_preference" "$cpu/policy$p/scaling_cur_freq" | tr '\n' ' ')" "664 664 644 "
done
check service "$(systemd-analyze verify "$share/systemd/system/synos-cpufreq.service" 2>&1 | grep synos-cpufreq)" ""
rm "$dir/etc/group"
if out=$(systemd-sysusers --root="$dir" --dry-run "$share/sysusers.d/synos.conf" 2>&1); then
  case $out in *synos*) ;; *) check sysusers "$out" "a group synos" ;; esac
elif ! echo "$out" | grep -q 'unrecognized option'; then check sysusers "$out" "it runs"
else
  # Before systemd 250 there is no --dry-run; the root is private, so make the group.
  systemd-sysusers --root="$dir" "$share/sysusers.d/synos.conf" || failed=1
  check sysusers "$(grep -c '^synos:' "$dir/etc/group")" 1
fi
[ $failed = 0 ] && echo "share: all good"
exit $failed
