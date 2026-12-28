#!/bin/sh
# A real install on a clean system: apt install, run, update, remove, purge; then the tarball with --system.
#   container.sh <image> [<folder of the packages>]     e.g. container.sh debian:12 /dev/shm/synos-dist
#   RECOMMENDS=1   also what the package recommends (larger)
#   SYSTEMD=1      also start systemd in the container and log a user in: the units, the kiosk, the rights
# Needs docker without sudo, and the network. The container is not privileged and is deleted at the end.
set -eu
here=$(dirname "$(readlink -f "$0")")
image=${1:?which image? for example debian:12}
dist=$(readlink -f "${2:-/dev/shm/synos-pkg/out}")
ls "$dist"/synos_*.deb > /dev/null
name=synos-test-$$
trap 'docker rm -f $name > /dev/null 2>&1 || true' EXIT
if [ -n "${SYSTEMD:-}" ]; then
  # writable-cgroups: systemd needs its own cgroup tree. Not privileged: /sys and /proc/sys stay read only.
  # SYS_RESOURCE: PAM may then raise a limit, as on a real machine; without it limits.d could not be proven.
  docker run -d --name $name --cap-add SYS_RESOURCE --security-opt writable-cgroups=true --cgroupns=private --tmpfs /run --tmpfs /run/lock --shm-size 256m \
    -v "$dist:/dist:ro" -v "$here:/tests:ro" -e container=docker "$image" sh /tests/in-container.sh boot > /dev/null
  up() {
    n=0
    until docker exec $name sh -c '[ -d /run/systemd/system ] && systemctl is-system-running 2>/dev/null | grep -qE "running|degraded"'; do
      n=$((n+1)); [ $n -lt 300 ] || { docker logs $name | tail -20; echo "FAIL: systemd did not start"; exit 1; }
      sleep 1
    done
  }
  up; docker exec $name sh /tests/in-container.sh systemd
  docker restart -t 10 $name > /dev/null
  up; docker exec $name sh /tests/in-container.sh kiosk
else
  docker run --rm --name $name --shm-size 256m -v "$dist:/dist:ro" -v "$here:/tests:ro" -e RECOMMENDS="${RECOMMENDS:-}" "$image" sh /tests/in-container.sh plain
fi
