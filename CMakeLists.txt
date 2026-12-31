# Arstro umbrella build.
#
# Cross-platform CMake for the cosmo photo editor and the libraries it uses.
# Builds on Linux and on Windows (MSYS2 / MinGW-w64, which provides GTK3, Cairo,
# GdkPixbuf, LibRaw and pkg-config) — the same GTK3 + Cairo native backend on both.
#
#   Linux:            cmake -S . -B build && cmake --build build -j
#   Windows (MSYS2):  in the "MSYS2 MINGW64" shell:
#                       pacman -S --needed mingw-w64-x86_64-{toolchain,cmake,ninja,gtk3,libraw,pkgconf}
#                       cmake -S . -B build -G Ninja && cmake --build build
#
# The cosmo GUI needs GTK3 (window + dialogs + GdkPixbuf decode) and Cairo (the
# Artboard native render adapter). RAW decode (LibRaw) is optional and auto-detected.
cmake_minimum_required(VERSION 3.16)
project(arstro LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# MinGW's <cmath> hides M_PI and friends under strict -std=c++17 (CMAKE_CXX_EXTENSIONS OFF)
# unless this is defined; the DSP library and Solaris use them throughout.
if(WIN32)
  add_compile_definitions(_USE_MATH_DEFINES)
endif()

option(ARSTRO_BUILD_COSMO "Build the cosmo photo editor GUI" ON)
option(ARSTRO_BUILD_INTERSTELLAR "Build Interstellar (interstellar_core, interstellar-cc, GUI)" ON)
option(ARSTRO_BUILD_SOLARIS "Build Solaris (the DAW: solaris_model, engine, core, solaris-cc, GUI)" ON)
option(ARSTRO_BUILD_PULSAR "Build Pulsar (the analog synth: pulsar_engine, its window; its VST3 is the DSP library's)" ON)
option(ARSTRO_BUILD_GENESIS "Build Genesis (animation designer: genesis_core, genesis-cc, GUI)" ON)
option(ARSTRO_BUILD_ANDROID_SHELL "Build the Android-theme touch shell (apps/launcher/android-shell)" ON)
option(ARSTRO_BUILD_SHELL "Build synos, the Arstro touch stack: synos-shell, its app SDK and apps (apps/synos)" ON)
option(ARSTRO_BUILD_DSP "Build the Arstro DSP library + synth/kitchen-sink/piano-demo apps" ON)
option(ARSTRO_BUILD_ARSTROBENCH "Build Arstrobench (the ImageProcessing + DSP benchmark GUI)" ON)
option(ARSTRO_BUILD_PIANO_UI "Build the interactive piano-keyboard UI demo (examples/piano; needs GTK3+ALSA, skipped gracefully if absent)" ON)

enable_testing()  # aggregate the subprojects' unit tests so top-level `ctest` sees them

# Portable, dependency-free library targets (artboard_core, arstro_image) reused
# by the app. Each subproject also defines its own unit-test executable.
add_subdirectory(core/Artboard)
add_subdirectory(core/ImageProcessing)

# gene_core: Gene, the shared binding language (an expression instead of a number for any
# authored field). Promoted out of genesis_core so Interstellar could use the same parser
# rather than grow a second one. Dependency-free, so it sits beside Artboard rather than
# under it, and both genesis and interstellar link it.
add_subdirectory(core/Gene)
# NTWB, the native-to-web bridge: how an Arstro app shows its UI in Arstro Remote's browser
# front end (core/Ntwb/README.md). Dependency-free, so it is always built.
add_subdirectory(core/Ntwb)
# MCP, the Model Context Protocol: how an agent drives an Arstro app the way a person drives its
# window - each app's CLI serves its grammar, model and pictures as tools (core/Mcp/README.md).
add_subdirectory(core/Mcp)

# arstro_dsp: the channel-aware DSP/synth library (ESP32DigitalSynth) — physical-
# modeling piano (physical/PianoVoice), oscillators, effects. Also defines the
# arstro_kitchen_sink and arstro_piano_demo executables (selectable/launchable
# targets) and a `demo` convenience target that renders the piano showcase WAV.
if(ARSTRO_BUILD_DSP)
  # The submodule must be at the commit this tree records: after a pull without
  # `git submodule update`, its older checkout lacks headers the instruments include
  # (device/Device.h, instrument/Instrument.h) and the build fails file by file.
  if(NOT EXISTS "${CMAKE_SOURCE_DIR}/core/DigitalSignalProcessing/src/device/Device.h")
    message(FATAL_ERROR "core/DigitalSignalProcessing is missing or out of date. Run:\n"
                        "  git submodule update --init --recursive\n"
                        "then configure again.")
  endif()
  add_subdirectory(core/DigitalSignalProcessing)
endif()

# examples/piano: play PianoVoice live off the computer keyboard (Artboard UI +
# ALSA audio thread). Depends on artboard_core + arstro_dsp, so it's added
# after both; the target itself is optional and self-skips without GTK3/ALSA
# (see examples/piano/CMakeLists.txt) rather than failing this configure.
if(ARSTRO_BUILD_PIANO_UI AND ARSTRO_BUILD_DSP)
  add_subdirectory(examples/piano)
endif()

# genesis: the animation designer whose deliverable is source code. genesis_core (model +
# Gene language + code emitter + preview runtime + verifier) is UI-free and depends only on
# artboard_core, so it is added right after Artboard; the GUI self-skips without GTK3.
if(ARSTRO_BUILD_GENESIS)
  add_subdirectory(apps/genesis)
endif()

# cosmo: the Figma-exact editor GUI. Its UI-free session/editing/history/decode
# logic lives in apps/cosmo/core (target cosmo_core), added by apps/cosmo/CMakeLists.txt.
if(ARSTRO_BUILD_COSMO)
  add_subdirectory(apps/cosmo)
endif()

# arstrobench: the benchmark that scores this machine on the two engines cosmo depends
# on (arstro_image + arstro_dsp) and reports chip/RAM/OS alongside the scores. Added
# after cosmo because it compiles cosmo's Theme.cpp for its design tokens (R-G-2), and
# after the DSP library because its signal workload links arstro_dsp. Same GTK3 + Cairo
# native backend as cosmo, so it builds on Linux and on Windows via MSYS2; the GUI
# self-skips without pkg-config/GTK3 while its core + unit tests still build.
# solaris: the DAW. AFTER the DSP library — its engine hosts arstro_dsp's devices, and every
# instrument and effect it plays is that library's (apps/solaris R-DSP-1) — and after cosmo, whose
# widgets its UI reuses. BEFORE interstellar, which hosts a Solaris song (R-SONG) and can only see
# `solaris_core` once it is defined.
if(ARSTRO_BUILD_SOLARIS)
  add_subdirectory(apps/solaris)
endif()

# pulsar: the analog synth as its own application. AFTER apps/solaris: its face is Solaris's instrument editor
# (`solaris_instrument_editor`, the one the VST3 plugin shows) and its presets are Solaris's for the `pulsar` device.
if(ARSTRO_BUILD_PULSAR AND ARSTRO_BUILD_DSP)
  add_subdirectory(apps/solaris/instrument/pulsar/app) # Pulsar's standalone app lives with Pulsar (R-UI-30)
endif()

# interstellar: a video colour tool with an editor attached. AFTER apps/cosmo, because its rack
# hosts a real CosmoService and `if(TARGET cosmo_core)` can only see a target already defined;
# after apps/solaris, for the same reason: a song clip is a hosted SolarisService (R-SONG).
if(ARSTRO_BUILD_INTERSTELLAR)
  add_subdirectory(apps/interstellar)
endif()

if(ARSTRO_BUILD_ARSTROBENCH)
  if(ARSTRO_BUILD_DSP)
    add_subdirectory(apps/arstrobench)
  else()
    message(STATUS "arstrobench: skipped (needs ARSTRO_BUILD_DSP=ON for the signal workload)")
  endif()
endif()

# synos: the touch stack — a shell that owns the screen (SDL3), the SDK apps are written
# against, and the apps. It REPLACES the GNOME/Plasma android-shell below as the launcher's
# direction (apps/synos/REQUIREMENTS.md, R-SCOPE-1). POSIX today: the app protocol is a
# unix socket and shared memory; the Windows seam is protocol/Channel.
if(ARSTRO_BUILD_SHELL)
  if(UNIX)
    add_subdirectory(apps/synos)
  else()
    message(STATUS "synos: skipped (the app protocol is POSIX-only today; host is ${CMAKE_SYSTEM_NAME})")
  endif()
endif()

# Solaris as an app of synos (R-SYNOS): both sides must exist by now.
if(TARGET synos_app AND TARGET solaris_app AND TARGET solaris_host)
  add_subdirectory(apps/solaris/synos)
endif()

# arstro-android-shell: the Android-theme touch shell (launcher, status bar, quick
# settings, notifications, gesture nav) for GNOME/Plasma. Depends only on artboard_core
# + GTK3/Cairo. See apps/launcher/docs/android-theme-plan.md and android-theme-progress.md.
# It's a Linux desktop shell by nature (GNOME Shell/KWin bridges, D-Bus system
# services, systemd unit, .deb/.rpm packaging) — nothing here has a Windows
# equivalent, so it's skipped outright on other hosts rather than attempted and
# failing partway through (unlike cosmo, which genuinely can build on Windows
# via MSYS2 and so degrades per-dependency instead — see apps/cosmo/core/CMakeLists.txt).
if(ARSTRO_BUILD_ANDROID_SHELL)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_subdirectory(apps/launcher/android-shell)
  else()
    message(STATUS "arstro-android-shell: skipped (Linux-only GNOME/Plasma desktop shell; host is ${CMAKE_SYSTEM_NAME})")
  endif()
endif()
