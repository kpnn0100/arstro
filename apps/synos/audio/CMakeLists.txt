# synos-audio — the manager of the machine's sound, and the library apps make sound with (REQUIREMENTS.md).
#
#   synos-audio          the service; PipeWire carries the samples
#   synos_audio_client   arstro::audio::Stream, for apps (include/audio/Stream.h)
#   synos-tone           a test tone, the delay through a cable; the example of that library
#
# Works inside the repository build and alone: cmake -S apps/synos/audio -B /dev/shm/synos-audio
cmake_minimum_required(VERSION 3.16)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(synos_audio C CXX)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  enable_testing()
endif()
if(NOT TARGET synos_svc)
  add_subdirectory(../svc ${CMAKE_BINARY_DIR}/svc)
endif()

find_package(Threads REQUIRED)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(SYNOS_PIPEWIRE IMPORTED_TARGET libpipewire-0.3>=0.3.48)
  pkg_check_modules(SYNOS_PULSE IMPORTED_TARGET libpulse)
endif()

# ── for apps ─────────────────────────────────────────────────────────────────────────────────
add_library(synos_audio_client STATIC src/Stream.cpp)
target_include_directories(synos_audio_client PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(synos_audio_client PUBLIC cxx_std_17)
target_compile_options(synos_audio_client PRIVATE -Wall -Wextra)

add_executable(synos-tone examples/tone.cpp)
target_link_libraries(synos-tone PRIVATE synos_audio_client Threads::Threads)
target_compile_options(synos-tone PRIVATE -Wall -Wextra)
install(TARGETS synos-tone RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT synos)
# PipeWire for one user without root, where the system has none (R-AUDIO-24).
install(PROGRAMS synos-sound-engine DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT synos)
install(FILES mono-inputs.lua DESTINATION ${CMAKE_INSTALL_DATADIR}/synos COMPONENT synos) # R-AUDIO-25

# ── the service ──────────────────────────────────────────────────────────────────────────────
add_library(synos_audio_core STATIC src/Audio.cpp src/Graph.cpp src/Routes.cpp src/FakeBackend.cpp)
target_include_directories(synos_audio_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(synos_audio_core PUBLIC synos_svc)
target_compile_options(synos_audio_core PRIVATE -Wall -Wextra)

if(SYNOS_PIPEWIRE_FOUND)
  target_sources(synos_audio_core PRIVATE src/PipewireBackend.cpp)
  # Its own headers do not survive -Wextra in C++: they come in as system headers.
  target_link_libraries(synos_audio_core PUBLIC PkgConfig::SYNOS_PIPEWIRE)
  target_link_libraries(synos_audio_client PRIVATE PkgConfig::SYNOS_PIPEWIRE)
  target_compile_definitions(synos_audio_client PRIVATE SYNOS_HAVE_PIPEWIRE)
else()
  message(STATUS "synos-audio: libpipewire-0.3 (0.3.48 or newer) is not here; the service will say so and manage nothing")
  target_sources(synos_audio_core PRIVATE src/NoPipewire.cpp)
endif()

# A machine whose sound server is PulseAudio (R-AUDIO-23).
if(SYNOS_PULSE_FOUND)
  target_sources(synos_audio_core PRIVATE src/PulseBackend.cpp)
  target_link_libraries(synos_audio_core PUBLIC PkgConfig::SYNOS_PULSE)
else()
  message(STATUS "synos-audio: libpulse is not here; a machine with PulseAudio cannot be managed")
  target_sources(synos_audio_core PRIVATE src/NoPulse.cpp)
endif()

synos_add_service(audio SOURCES src/main.cpp LIBS synos_audio_core)
synos_add_api_doc_test(synos-audio docs)

# ── tests (the fake graph only; `live` reads the machine's own and changes nothing) ──────────
foreach(suite core routes stream)
  add_executable(synos_audio_${suite}_tests tests/${suite}Tests.cpp)
  target_link_libraries(synos_audio_${suite}_tests PRIVATE $<IF:$<STREQUAL:${suite},stream>,synos_audio_client,synos_audio_core>)
  target_compile_options(synos_audio_${suite}_tests PRIVATE -Wall -Wextra)
  add_test(NAME synos_audio_${suite} COMMAND synos_audio_${suite}_tests)
  set_tests_properties(synos_audio_${suite} PROPERTIES TIMEOUT 60)
endforeach()
add_test(NAME synos_audio_program COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/program.sh $<TARGET_FILE:synos-audio>)
set_tests_properties(synos_audio_program PROPERTIES TIMEOUT 60)
if(SYNOS_PULSE_FOUND)
  add_test(NAME synos_audio_pulse COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/pulse.sh $<TARGET_FILE:synos-audio>)
  set_tests_properties(synos_audio_pulse PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
endif()
if(SYNOS_PIPEWIRE_FOUND)
  add_executable(synos_audio_live_tests tests/liveTests.cpp)
  target_link_libraries(synos_audio_live_tests PRIVATE synos_audio_core)
  target_compile_options(synos_audio_live_tests PRIVATE -Wall -Wextra)
  add_test(NAME synos_audio_live COMMAND synos_audio_live_tests)
  set_tests_properties(synos_audio_live PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
endif()
