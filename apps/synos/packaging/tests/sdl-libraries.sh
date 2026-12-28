#!/bin/sh
# SDL opens libraries by name when it runs. Each one its file names is either in the package's lists or below as
# not needed, with the reason; a new SDL that wants another one fails here.   sdl-libraries.sh <libSDL3.so.0> "<packages>"
set -u
packages=" $(echo "${2:?}" | tr -d ,) "
failed=0
for lib in $(strings "${1:?}" | grep -oE '^lib[A-Za-z0-9_+-]+(-[0-9.]+)?\.so(\.[0-9]+)*$' | sort -u); do
  case $lib in
    libc.so.6|libm.so.6|libSDL3.so.0) continue ;;                              # itself, and libc6
    libasound.so.2|libpipewire-0.3.so.0|libpulse.so.0) continue ;;             # SDL's sound: the shell starts only its video
    libGL.so.1|libOpenGL.so.0|libGLES_CM.so.1|libGLESv1_CM.so.1|libvulkan.so.1) continue ;;  # other renderers: GLES 2 is there
    libgtk-3.so.0|libgdk-3.so.0|libappindicator3.so.1|libayatana-appindicator3.so.1) continue ;;  # tray icons
    libdbus-1.so.3|libX11-xcb.so.1|libusb-1.0.so.0|libsteam_api.so|libudev.so.0) continue ;;  # optional, or an old name
    libdrm.so.2) p=libdrm2 ;; libgbm.so.1) p=libgbm1 ;; libEGL.so.1) p=libegl1 ;; libGLESv2.so.2) p=libgles2 ;;
    libudev.so.1) p=libudev1 ;; libxkbcommon.so.0) p=libxkbcommon0 ;; libdecor-0.so.0) p=libdecor-0-0 ;;
    libX11.so.6) p=libx11-6 ;; libXext.so.6) p=libxext6 ;; libXcursor.so.1) p=libxcursor1 ;; libXfixes.so.3) p=libxfixes3 ;;
    libXi.so.6) p=libxi6 ;; libXrandr.so.2) p=libxrandr2 ;; libXss.so.1) p=libxss1 ;;
    libwayland-client.so.0) p=libwayland-client0 ;; libwayland-cursor.so.0) p=libwayland-cursor0 ;; libwayland-egl.so.1) p=libwayland-egl1 ;;
    *) echo "FAIL: SDL opens $lib and nobody decided about it"; failed=1; continue ;;
  esac
  case $packages in *" $p "*) ;; *) echo "FAIL: $lib needs $p, which the package does not name"; failed=1 ;; esac
done
[ $failed = 0 ] && echo "sdl libraries: all good"
exit $failed
