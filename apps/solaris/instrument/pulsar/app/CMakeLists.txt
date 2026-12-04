# Pulsar — the analog synth as its own application (README.md here; Pulsar's folder is apps/solaris/instrument/pulsar).
#
# The sound is Pulsar's (../dsp, ../device); the face is Solaris's instrument editor in its Hardware skin
# (the one the VST3 plugin shows). This directory adds the engine that plays the device live, the deck with the
# keybed, and the window. Built after apps/solaris, whose editor library it links; without that library (no VST3
# SDK, no X11) only the engine and its tests are built.
add_library(pulsar_engine STATIC PulsarEngine.cpp)
target_include_directories(pulsar_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/core/DigitalSignalProcessing/src)
target_link_libraries(pulsar_engine PUBLIC arstro_instruments arstro_dsp) # the catalog: Pulsar
set(PULSAR_PRESETS_DIR "${CMAKE_SOURCE_DIR}/apps/solaris/presets/pulsar")

add_executable(pulsar_engine_tests tests/engineTests.cpp)
target_link_libraries(pulsar_engine_tests PRIVATE pulsar_engine)
target_compile_definitions(pulsar_engine_tests PRIVATE PULSAR_PRESETS_DIR="${PULSAR_PRESETS_DIR}")
add_test(NAME pulsar_engine COMMAND pulsar_engine_tests)

if(NOT TARGET solaris_instrument_editor)
  message(STATUS "pulsar: the engine only (its window needs Solaris's instrument editor: the VST3 SDK and X11)")
  return()
endif()
add_library(pulsar_app STATIC PulsarApp.cpp PulsarCompact.cpp)
target_include_directories(pulsar_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pulsar_app PUBLIC pulsar_engine solaris_instrument_editor)

find_package(PkgConfig REQUIRED)
pkg_check_modules(PULSAR_CAIRO IMPORTED_TARGET cairo)
if(PULSAR_CAIRO_FOUND)
  add_executable(pulsar_app_tests tests/appTests.cpp ${CMAKE_SOURCE_DIR}/core/Artboard/src/adapter/native/CairoTarget.cpp)
  target_link_libraries(pulsar_app_tests PRIVATE pulsar_app PkgConfig::PULSAR_CAIRO)
  target_compile_definitions(pulsar_app_tests PRIVATE PULSAR_PRESETS_DIR="${PULSAR_PRESETS_DIR}")
  add_test(NAME pulsar_app COMMAND pulsar_app_tests)
endif()

pkg_check_modules(PULSAR_GTK IMPORTED_TARGET gtk+-3.0)
pkg_check_modules(PULSAR_PULSE IMPORTED_TARGET libpulse-simple)
if(PULSAR_GTK_FOUND AND PULSAR_PULSE_FOUND)
  add_executable(pulsar linux_main.cpp ${CMAKE_SOURCE_DIR}/core/Artboard/src/adapter/native/CairoTarget.cpp)
  target_link_libraries(pulsar PRIVATE pulsar_app PkgConfig::PULSAR_GTK PkgConfig::PULSAR_PULSE)
  target_compile_definitions(pulsar PRIVATE PULSAR_PRESETS_DIR="${PULSAR_PRESETS_DIR}")
  pkg_check_modules(PULSAR_ALSA IMPORTED_TARGET alsa)
  if(PULSAR_ALSA_FOUND)
    target_link_libraries(pulsar PRIVATE PkgConfig::PULSAR_ALSA)
    target_compile_definitions(pulsar PRIVATE PULSAR_HAVE_ALSA=1)
  endif()
else()
  message(STATUS "pulsar: no window (needs GTK3 and libpulse-simple) — the engine, the app library and their tests still build")
endif()
