# synos — the Arstro touch stack: a shell that owns the screen, an SDK apps are written
# against, and the apps themselves (apps/synos/REQUIREMENTS.md).
#
#   synos_shell_core   the service: commands in, model + events out. No display, no toolkit.
#   synos_kit          tokens, fonts, icons and touch controls shared by the shell and every app.
#   synos_app          the app SDK: an app is an Artboard tree; this puts it on the shell's screen.
#   synos-shell        the host: SDL3 window or headless, compositor, app socket.
#   synos-cc     the shell with no screen: the API document, scripts, a control client.
#   synos-pm           pack, install, list and remove app bundles.
#
# POSIX today (a unix socket and shared memory carry the app protocol). The seam for Windows is
# protocol/Channel.* — see docs/architecture.md.

find_package(PkgConfig REQUIRED)
include(GNUInstallDirs)
pkg_check_modules(SHELL_CAIRO REQUIRED IMPORTED_TARGET cairo)
pkg_check_modules(SHELL_FREETYPE REQUIRED IMPORTED_TARGET freetype2)
pkg_check_modules(SHELL_SDL3 IMPORTED_TARGET sdl3)
find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(SHELL_DIR ${CMAKE_CURRENT_SOURCE_DIR})
set(COSMO_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../cosmo)
set(ARTBOARD_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../core/Artboard)

# ── the service ──────────────────────────────────────────────────────────────────────────────
add_library(synos_shell_core STATIC
  core/Command.cpp core/Navigator.cpp core/ShellService.cpp core/AppRegistry.cpp core/Paths.cpp core/Media.cpp
  core/Keyboard.cpp)
target_include_directories(synos_shell_core PUBLIC ${SHELL_DIR})
# One version for the whole of synos: the package, the shell and synos-cc --version read apps/synos/VERSION.
file(STRINGS ${SHELL_DIR}/VERSION SYNOS_VERSION LIMIT_COUNT 1)
target_compile_definitions(synos_shell_core PUBLIC SYNOS_VERSION="${SYNOS_VERSION}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SHELL_DIR}/VERSION)

# ── the kit ──────────────────────────────────────────────────────────────────────────────────
# Icons: kit/icons-src/*.svg -> one generated header of path tables (not committed).
set(KIT_ICON_HEADER ${CMAKE_CURRENT_BINARY_DIR}/gen/GeneratedIcons.h)
file(GLOB KIT_ICON_SVGS CONFIGURE_DEPENDS ${SHELL_DIR}/kit/icons-src/*.svg)
add_custom_command(OUTPUT ${KIT_ICON_HEADER}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/gen
  COMMAND ${Python3_EXECUTABLE} ${SHELL_DIR}/kit/icons-svg-to-header.py ${SHELL_DIR}/kit/icons-src ${KIT_ICON_HEADER}
  DEPENDS ${SHELL_DIR}/kit/icons-svg-to-header.py ${KIT_ICON_SVGS}
  COMMENT "synos kit: generating icon path tables" VERBATIM)
add_custom_target(synos_kit_icons DEPENDS ${KIT_ICON_HEADER})

# Fonts: the family's faces, compiled into the binary by cosmo's own generator (its R-FONT-1), so
# the touch stack and the desktop apps cannot end up drawing different type.
set(KIT_FONT_DIR ${COSMO_DIR}/assets/fonts)
set(KIT_FONT_LIST
    "Roboto|${KIT_FONT_DIR}/Roboto/Roboto-Regular.ttf"
    "Roboto Medium|${KIT_FONT_DIR}/Roboto/Roboto-Medium.ttf"
    "Roboto SemiBold|${KIT_FONT_DIR}/Roboto/Roboto-SemiBold.ttf"
    "DM Sans SemiBold|${KIT_FONT_DIR}/DMSans/DMSans-SemiBold.ttf"
    "JetBrains Mono|${KIT_FONT_DIR}/JetBrainsMono/JetBrainsMono-Regular.ttf"
    "JetBrains Mono Medium|${KIT_FONT_DIR}/JetBrainsMono/JetBrainsMono-Medium.ttf")
set(KIT_EMBEDDED_FONTS ${CMAKE_CURRENT_BINARY_DIR}/gen/EmbeddedFonts.generated.cpp)
add_custom_command(OUTPUT ${KIT_EMBEDDED_FONTS}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/gen
  COMMAND ${CMAKE_COMMAND} "-DFONTS=${KIT_FONT_LIST}" -DOUT=${KIT_EMBEDDED_FONTS} -P ${COSMO_DIR}/cmake/embed_fonts.cmake
  DEPENDS ${COSMO_DIR}/cmake/embed_fonts.cmake
          ${KIT_FONT_DIR}/Roboto/Roboto-Regular.ttf ${KIT_FONT_DIR}/Roboto/Roboto-Medium.ttf
          ${KIT_FONT_DIR}/Roboto/Roboto-SemiBold.ttf ${KIT_FONT_DIR}/JetBrainsMono/JetBrainsMono-Regular.ttf
          ${KIT_FONT_DIR}/JetBrainsMono/JetBrainsMono-Medium.ttf ${KIT_FONT_DIR}/DMSans/DMSans-SemiBold.ttf
  VERBATIM COMMENT "synos kit: embedding the typeface")

add_library(synos_kit STATIC
  kit/Fonts.cpp
  ${COSMO_DIR}/EmbeddedFonts.cpp
  ${KIT_EMBEDDED_FONTS}
  ${ARTBOARD_DIR}/src/adapter/native/CairoTarget.cpp)
add_dependencies(synos_kit synos_kit_icons)
# ARTBOARD_CAIRO_FT is PUBLIC: everything that includes CairoTarget.h must see the same class.
target_compile_definitions(synos_kit PUBLIC ARTBOARD_CAIRO_FT)
target_include_directories(synos_kit PUBLIC ${SHELL_DIR} ${SHELL_DIR}/kit ${CMAKE_CURRENT_BINARY_DIR}/gen ${COSMO_DIR})
target_link_libraries(synos_kit PUBLIC artboard_core PkgConfig::SHELL_CAIRO PkgConfig::SHELL_FREETYPE)

# ── the app SDK ──────────────────────────────────────────────────────────────────────────────
add_library(synos_app STATIC sdk/App.cpp protocol/Channel.cpp)
target_include_directories(synos_app PUBLIC ${SHELL_DIR}/sdk)
target_link_libraries(synos_app PUBLIC synos_kit)

# ── the shell without a screen ───────────────────────────────────────────────────────────────
add_executable(synos-cc cli/main.cpp protocol/Channel.cpp)
target_link_libraries(synos-cc PRIVATE synos_shell_core)

add_executable(synos-pm pm/main.cpp)
target_link_libraries(synos-pm PRIVATE synos_shell_core)

# ── apps ─────────────────────────────────────────────────────────────────────────────────────
# Each app is built straight into a bundle directory under <build>/bundles, laid out exactly as an
# installed one, so `synos-shell --apps <build>/bundles` runs the tree as built.
set(SHELL_BUNDLES ${CMAKE_CURRENT_BINARY_DIR}/bundles)
# synos_bundle(<target> <id> <dir>): the program <target> and <dir>/manifest.synos are the bundle
# <id>, in the build tree and in the package. Every system app's CMakeLists.txt calls this.
# A program is synos-app-<name>: plain synos-<name> is a service's (synos-clock is the tempo).
function(synos_bundle target id dir)
  set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${SHELL_BUNDLES}/${id}/bin)
  add_custom_command(TARGET ${target} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${dir}/manifest.synos ${SHELL_BUNDLES}/${id}/manifest.synos VERBATIM)
  install(TARGETS ${target} RUNTIME DESTINATION lib/synos/apps/${id}/bin COMPONENT synos)
  install(FILES ${dir}/manifest.synos DESTINATION lib/synos/apps/${id} COMPONENT synos)
endfunction()

add_executable(synos-app-clock apps/clock/main.cpp)
target_link_libraries(synos-app-clock PRIVATE synos_app)
synos_bundle(synos-app-clock synos.clock ${SHELL_DIR}/apps/clock)

# ── the host ─────────────────────────────────────────────────────────────────────────────────
if(SHELL_SDL3_FOUND)
  add_executable(synos-shell host/main.cpp host/ShellHost.cpp host/Scene.cpp host/Views.cpp host/Overlays.cpp
    host/KeyboardView.cpp host/Services.cpp host/Machine.cpp protocol/Channel.cpp)
  target_link_libraries(synos-shell PRIVATE synos_shell_core synos_kit synos_svc PkgConfig::SHELL_SDL3)
  add_dependencies(synos-shell synos-app-settings synos-app-clock)
else()
  message(WARNING "synos-shell: SDL3 not found — the host is skipped; the service, CLI, SDK and apps still build.")
endif()

# ── install ──────────────────────────────────────────────────────────────────────────────────
# COMPONENT synos is what the package holds: the programs here and the bundles above. The libraries
# are static and already inside them, so none ships (R-SYNOS-8, R-SYNOS-12).
install(TARGETS synos-cc synos-pm RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT synos)
if(SHELL_SDL3_FOUND)
  install(TARGETS synos-shell RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT synos)
endif()

# ── tests ────────────────────────────────────────────────────────────────────────────────────
add_executable(synos_shell_core_tests tests/coreTests.cpp)
target_link_libraries(synos_shell_core_tests PRIVATE synos_shell_core)
add_test(NAME synos_shell_core COMMAND synos_shell_core_tests)
# The committed API document must equal what the tables generate (arstro.rule §5).
add_test(NAME synos_shell_api_doc COMMAND synos_shell_core_tests --api-check ${SHELL_DIR}/docs)

add_executable(synos_shell_scene_tests tests/sceneTests.cpp host/Scene.cpp host/Views.cpp)
target_link_libraries(synos_shell_scene_tests PRIVATE synos_shell_core synos_kit)
add_test(NAME synos_shell_scene COMMAND synos_shell_scene_tests)

# The battery and what is plugged in, from a tree of files made by the test.
add_executable(synos_shell_machine_tests tests/machineTests.cpp host/Machine.cpp)
target_link_libraries(synos_shell_machine_tests PRIVATE synos_shell_core)
add_test(NAME synos_shell_machine COMMAND synos_shell_machine_tests)

# The text field and the keyboard: the rules, the layouts, the kit's field and how it all moves.
add_executable(synos_shell_keyboard_tests tests/keyboardTests.cpp host/KeyboardView.cpp host/Overlays.cpp host/Views.cpp)
target_link_libraries(synos_shell_keyboard_tests PRIVATE synos_shell_core synos_kit)
if(SHELL_SDL3_FOUND)
  target_compile_definitions(synos_shell_keyboard_tests PRIVATE SYNOS_HAVE_SDL)
  target_link_libraries(synos_shell_keyboard_tests PRIVATE PkgConfig::SHELL_SDL3)
endif()
add_test(NAME synos_shell_keyboard COMMAND synos_shell_keyboard_tests)

add_test(NAME synos_shell_pm
  COMMAND ${SHELL_DIR}/tests/pm.sh $<TARGET_FILE:synos-pm> ${SHELL_BUNDLES} ${CMAKE_CURRENT_BINARY_DIR}/pmtest)

# A stand-in for a media service, for the tests of what the shell shows and sends.
add_executable(synos_shell_fake_service tests/fakeService.cpp)
target_link_libraries(synos_shell_fake_service PRIVATE synos_svc)
# An app that asks a question, for the test of what the shell offers any app.
add_executable(synos_shell_ask_app tests/askApp.cpp)
target_link_libraries(synos_shell_ask_app PRIVATE synos_app)
# An app that is all text fields, for the test of the keyboard.
add_executable(synos_shell_fields_app tests/fieldsApp.cpp)
target_link_libraries(synos_shell_fields_app PRIVATE synos_app)
# An app that is woken without drawing.
add_executable(synos_shell_wake_app tests/wakeApp.cpp)
target_link_libraries(synos_shell_wake_app PRIVATE synos_app)

if(SHELL_SDL3_FOUND)
  # A real app process typed into through the real shell.
  add_test(NAME synos_shell_typing
    COMMAND ${Python3_EXECUTABLE} ${SHELL_DIR}/tests/typing.py $<TARGET_FILE:synos-shell> $<TARGET_FILE:synos_shell_fields_app>
            $<TARGET_FILE:synos_shell_wake_app> ${SHELL_BUNDLES} ${CMAKE_CURRENT_BINARY_DIR}/typing)
  # The real host, headless, with real app processes attached: launch, gestures, lifecycle.
  add_test(NAME synos_shell_live
    COMMAND ${SHELL_DIR}/tests/live.sh $<TARGET_FILE:synos-shell> ${SHELL_BUNDLES} ${CMAKE_CURRENT_BINARY_DIR}/live)
  # The same host beside stand-in services: what it reads from them and what it tells them.
  add_test(NAME synos_shell_services
    COMMAND ${Python3_EXECUTABLE} ${SHELL_DIR}/tests/services.py $<TARGET_FILE:synos-shell> $<TARGET_FILE:synos_shell_fake_service>
            $<TARGET_FILE:synos_shell_ask_app> ${SHELL_BUNDLES} ${CMAKE_CURRENT_BINARY_DIR}/services)
  # The same programs laid out as an installed tree, in a prefix nobody told them about.
  add_test(NAME synos_shell_relocate
    COMMAND ${SHELL_DIR}/tests/relocate.sh $<TARGET_FILE_DIR:synos-shell> ${SHELL_BUNDLES} ${CMAKE_CURRENT_BINARY_DIR}/relocate)
  # set autostart= writes and removes the start-at-login entry, in a folder of the test's own.
  add_test(NAME synos_shell_autostart
    COMMAND ${SHELL_DIR}/tests/autostart.sh $<TARGET_FILE:synos-shell> ${CMAKE_CURRENT_BINARY_DIR}/autostart)
endif()

# ── synos units ──────────────────────────────────────────────────────────────────────────────
# Every other part of synos is its own folder with its own CMakeLists.txt, so two people (or two
# agents) adding units never edit this file. A folder listed here that does not exist yet is
# skipped. Order matters only where one unit links another: svc is first.
set(SYNOS_DIR ${CMAKE_CURRENT_SOURCE_DIR})
foreach(unit svc clock control audio video guard net mcp
             apps/settings apps/patchbay apps/monitor apps/camera apps/files apps/terminal apps/browser packaging)
  if(EXISTS ${SYNOS_DIR}/${unit}/CMakeLists.txt)
    add_subdirectory(${unit})
  endif()
endforeach()
