#!/bin/sh
# build-package.sh — make the synos package: synos_<version>_<arch>.deb and synos-<version>-linux-<arch>.tar.gz.
#
#   build-package.sh [--build-dir <dir>] [--out <dir>] [--skip-tests] [-- <cmake option>...]
#
#   --build-dir   where to build (default /dev/shm/synos-pkg, in memory; needs about 1 GB). Never in the repository.
#   --out         where to put the two files (default <build-dir>/out)
#   --skip-tests  do not run the synos tests first
# Needs: cmake, ninja, pkg-config, python3, dpkg-dev, a C++17 compiler, and the headers of cairo, freetype, SDL3, ALSA, PipeWire, libjpeg.
set -eu
here=$(dirname "$(readlink -f "$0")")
repo=$(readlink -f "$here/../../..")
die() { echo "build-package.sh: $*" >&2; exit 1; }
step() { echo; echo "── $*"; }
build=/dev/shm/synos-pkg out= tests=1
while [ $# -gt 0 ]; do
  case $1 in
    --build-dir) build=${2:-}; [ -n "$build" ] || die "--build-dir needs a folder"; shift ;;
    --out) out=${2:-}; [ -n "$out" ] || die "--out needs a folder"; shift ;;
    --skip-tests) tests= ;;
    -h|--help) sed -n '2,/^set/{/^#/s/^# \{0,1\}//p}' "$0"; exit 0 ;;
    --) shift; break ;;
    *) die "unknown option '$1'" ;;
  esac
  shift
done
build=$(readlink -m "$build"); out=$(readlink -m "${out:-$build/out}")
for dir in "$build" "$out"; do case $dir/ in "$repo"/*) die "$dir is inside the repository" ;; esac; done
for tool in cmake ninja pkg-config python3 dpkg-deb dpkg-shlibdeps dpkg-architecture readelf; do
  command -v $tool > /dev/null || die "$tool is not here"
done
# A package with a part missing must not look like a whole one (R-PKGS-1).
for lib in cairo:libcairo2-dev freetype2:libfreetype-dev sdl3:libsdl3-dev alsa:libasound2-dev libpipewire-0.3:libpipewire-0.3-dev zlib:zlib1g-dev libjpeg:libjpeg-dev libpulse:libpulse-dev; do
  pkg-config --exists "${lib%%:*}" || die "${lib%%:*} is not here (package ${lib#*:}; for SDL3 before Debian 13 and Ubuntu 25.04: build it from its source)"
done

step "configure in $build"
cmake -S "$repo" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
  -DARSTRO_BUILD_SHELL=ON -DARSTRO_BUILD_COSMO=OFF -DARSTRO_BUILD_INTERSTELLAR=OFF -DARSTRO_BUILD_SOLARIS=OFF \
  -DARSTRO_BUILD_PULSAR=OFF -DARSTRO_BUILD_GENESIS=OFF -DARSTRO_BUILD_ANDROID_SHELL=OFF -DARSTRO_BUILD_DSP=OFF \
  -DARSTRO_BUILD_ARSTROBENCH=OFF -DARSTRO_BUILD_PIANO_UI=OFF "$@"
step "build synos"
cmake --build "$build" --target apps/synos/all
if [ -n "$tests" ]; then
  step "the synos tests"
  # Without a display no test can open a window. The package's own tests come last, on the package.
  DISPLAY= WAYLAND_DISPLAY= ctest --test-dir "$build" -R '^synos_' -E '^synos_package' --output-on-failure -j 4
fi

pkg=$build/apps/synos/packaging stage=$build/apps/synos/packaging/stage dist=$build/apps/synos/packaging/dist
version=$(cat "$here/../VERSION")
cxx=$(sed -n 's/^CMAKE_CXX_COMPILER:[A-Z]*=//p' "$build/CMakeCache.txt")
machine=$("$cxx" -dumpmachine); machine=${machine%%-*}
case $machine in x86_64) arch=amd64 ;; aarch64) arch=arm64 ;; armv7*|arm) arch=armhf ;; *) arch=$(dpkg-architecture -qDEB_BUILD_ARCH) ;; esac

step "install into $stage"
rm -rf "$stage" "$dist"; mkdir -p "$dist"
DESTDIR=$stage cmake --install "$build" --component synos --strip > "$pkg/install.log"
for p in shell cc pm session setup $(sed -n 's/^Wants=//p' "$here/systemd/user/synos.target" | tr ' ' '\n' | sed 's/^synos-\(.*\)\.service$/\1/'); do
  [ -x "$stage/usr/bin/synos-$p" ] || die "synos-$p was not installed: the package would not be whole"
done
[ -n "$(ls "$stage/usr/lib/synos/apps")" ] || die "no system app was installed"
[ ! -e "$stage/usr/lib/synos/libSDL3.so.0" ] || [ -s "$stage/usr/share/doc/synos/SDL3-LICENSE.txt" ] || die "SDL3 is inside without its licence"
if [ -e "$stage/usr/lib/synos/libSDL3.so.0" ]; then
  # --strip above is for our own programs only.
  "$(sed -n 's/^CMAKE_STRIP:[A-Z]*=//p' "$build/CMakeCache.txt")" --strip-unneeded "$stage/usr/lib/synos/libSDL3.so.0"
fi
gzip -9nc > "$stage/usr/share/doc/synos/changelog.gz" <<T
synos ($version) unstable; urgency=low

  * Built from $(git -C "$repo" describe --always --dirty --exclude '*' 2> /dev/null || echo "an unknown commit").

 -- arstro <noreply@arstro.invalid>  $(LC_ALL=C date -R)
T
find "$stage" -type d -exec chmod 755 {} +
find "$stage" -type f -perm /111 -exec chmod 755 {} +
find "$stage" -type f ! -perm /111 -exec chmod 644 {} +

step "the tarball"
name=synos-$version-linux-$arch
rm -rf "$pkg/tar"; mkdir -p "$pkg/tar/$name"
cp -R "$stage/usr" "$pkg/tar/$name/tree"
cp "$here/tarball/install.sh" "$here/tarball/uninstall.sh" "$here/docs/INSTALL.md" "$pkg/tar/$name/"
echo "$machine" > "$pkg/tar/$name/machine"
tar -C "$pkg/tar" --owner=0 --group=0 --sort=name -czf "$dist/$name.tar.gz" "$name"
rm -rf "$pkg/tar"

step "the .deb"
mkdir -p "$stage/etc/security/limits.d"
mv "$stage/usr/share/synos/system/95-synos.conf" "$stage/etc/security/limits.d/"
rm -r "$stage/usr/share/synos"
find "$stage/etc" -type d -exec chmod 755 {} +
SYNOS_ARCH=$arch cpack --config "$pkg/cpack.cmake" > "$pkg/cpack.log" 2>&1 || { cat "$pkg/cpack.log"; die "cpack"; }
rm -rf "$dist/_CPack_Packages"
deb=$dist/synos_${version}_$arch.deb
[ -f "$deb" ] || { cat "$pkg/cpack.log"; die "cpack did not make $deb"; }

step "check what was made"
DISPLAY= WAYLAND_DISPLAY= ctest --test-dir "$build" -R '^synos_package' --output-on-failure
mkdir -p "$out"
cp "$deb" "$dist/$name.tar.gz" "$out/"
echo
dpkg-deb -f "$deb" Package Version Architecture Installed-Size Depends Recommends
echo
cd "$out" && ls -l "synos_${version}_$arch.deb" "$name.tar.gz" && sha256sum "synos_${version}_$arch.deb" "$name.tar.gz"
