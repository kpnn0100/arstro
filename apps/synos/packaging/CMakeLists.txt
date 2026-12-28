# packaging — what makes the installed tree a package (REQUIREMENTS.md). build-package.sh is the way to run it.
#
# Everything is installed below the prefix, in the places systemd, udev and the display managers read when that
# is /usr. The one file that must be elsewhere, /etc/security/limits.d/95-synos.conf, goes to share/synos/system/
# and build-package.sh (or the tarball's install.sh) puts it in its place.
set(PKG ${CMAKE_CURRENT_SOURCE_DIR})
set(GUARD_SHARE ${SYNOS_DIR}/guard/share)
file(STRINGS ${SYNOS_DIR}/VERSION SYNOS_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SYNOS_DIR}/VERSION)

install(PROGRAMS bin/synos-session bin/synos-setup DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT synos)

file(GLOB USER_UNITS CONFIGURE_DEPENDS ${PKG}/systemd/user/*.service ${PKG}/systemd/user/*.target)
install(FILES ${USER_UNITS} DESTINATION lib/systemd/user COMPONENT synos)
install(FILES ${GUARD_SHARE}/systemd/system/synos-cpufreq.service DESTINATION lib/systemd/system COMPONENT synos)
install(FILES ${GUARD_SHARE}/sysusers.d/synos.conf DESTINATION lib/sysusers.d COMPONENT synos)
install(FILES ${GUARD_SHARE}/tmpfiles.d/synos-cpufreq.conf DESTINATION lib/tmpfiles.d COMPONENT synos)
install(FILES ${GUARD_SHARE}/udev/90-synos.rules DESTINATION lib/udev/rules.d COMPONENT synos)
install(FILES ${GUARD_SHARE}/limits.d/95-synos.conf DESTINATION share/synos/system COMPONENT synos)

install(FILES session/synos.desktop DESTINATION share/wayland-sessions COMPONENT synos)
install(FILES session/synos-x11.desktop DESTINATION share/xsessions COMPONENT synos)
install(FILES session/synos-window.desktop DESTINATION share/applications COMPONENT synos)

install(FILES docs/INSTALL.md debian/copyright DESTINATION share/doc/synos COMPONENT synos)
set(FONTS ${SYNOS_DIR}/../cosmo/assets/fonts)
foreach(face Roboto DMSans JetBrainsMono)
  install(FILES ${FONTS}/${face}/OFL.txt DESTINATION share/doc/synos RENAME ${face}-OFL.txt COMPONENT synos)
endforeach()

# ── SDL3 (R-PKGS-5) ──────────────────────────────────────────────────────────────────────────
# The distribution's own when the build used that; else the library itself, beside the apps.
if(TARGET synos-shell)
  pkg_get_variable(SDL3_LIBDIR sdl3 libdir)
  pkg_get_variable(SDL3_PREFIX sdl3 prefix)
  get_filename_component(SDL3_REAL ${SDL3_LIBDIR}/libSDL3.so.0 REALPATH)
  if(NOT SDL3_REAL MATCHES "^/(usr/)?lib/")
    set(SYNOS_BUNDLES_SDL3 TRUE)
    install(FILES ${SDL3_REAL} DESTINATION lib/synos RENAME libSDL3.so.0 COMPONENT synos)
    install(FILES ${SDL3_PREFIX}/share/licenses/SDL3/LICENSE.txt DESTINATION share/doc/synos
      RENAME SDL3-LICENSE.txt COMPONENT synos)
    # sdl3.pc puts its own directory in the program as an -rpath option, which CMake would keep on install. The
    # build tree still runs: CMake adds a build path for a library it is given by full name.
    get_target_property(options PkgConfig::SHELL_SDL3 INTERFACE_LINK_OPTIONS)
    if(options)
      list(FILTER options EXCLUDE REGEX "rpath|enable-new-dtags")
      set_target_properties(PkgConfig::SHELL_SDL3 PROPERTIES INTERFACE_LINK_OPTIONS "${options}")
    endif()
    set_target_properties(synos-shell PROPERTIES INSTALL_RPATH "$ORIGIN/../lib/synos")
  endif()
endif()

# ── what build-package.sh reads ──────────────────────────────────────────────────────────────
# Not include(CPack): that writes the root's CPackConfig.cmake, which another part of the repository uses too.
set(SYNOS_STAGE ${CMAKE_CURRENT_BINARY_DIR}/stage)
set(SYNOS_DIST ${CMAKE_CURRENT_BINARY_DIR}/dist)
if(SYNOS_BUNDLES_SDL3)
  # What SDL opens by name when it runs, which no tool can see in the program (tests/sdl-libraries.sh compares).
  set(SYNOS_EXTRA_DEPENDS "libdrm2, libgbm1, libegl1, libgles2, libudev1, libxkbcommon0, libx11-6, libxext6, libwayland-client0, libwayland-cursor0, libwayland-egl1")
  set(SYNOS_EXTRA_RECOMMENDS ", libxcursor1, libxfixes3, libxi6, libxrandr2, libxss1, libdecor-0-0")
endif()
configure_file(cpack.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/cpack.cmake @ONLY)

# ── tests ────────────────────────────────────────────────────────────────────────────────────
add_test(NAME synos_package_files COMMAND sh ${PKG}/tests/files.sh ${PKG})
add_test(NAME synos_package_user_install COMMAND sh ${PKG}/tests/tarball.sh ${SYNOS_DIST})
add_test(NAME synos_package_installed COMMAND sh ${PKG}/tests/package.sh ${SYNOS_DIST})
set_tests_properties(synos_package_files synos_package_user_install synos_package_installed
  PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180)
if(SYNOS_BUNDLES_SDL3)
  add_test(NAME synos_package_sdl_libraries COMMAND sh ${PKG}/tests/sdl-libraries.sh
    ${SDL3_REAL} "${SYNOS_EXTRA_DEPENDS}${SYNOS_EXTRA_RECOMMENDS}")
endif()
