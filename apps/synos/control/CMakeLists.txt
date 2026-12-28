# synos-control — MIDI devices, routes, MIDI clock in and out (REQUIREMENTS.md).
#
#   synos_control_core   static library: the service without its main, for the tests
#   synos-control        the service
cmake_minimum_required(VERSION 3.16)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(synos_control CXX)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  enable_testing()
endif()
if(NOT TARGET synos_svc)
  add_subdirectory(../svc ${CMAKE_BINARY_DIR}/svc)
endif()
if(NOT TARGET synos_clock_core)
  add_subdirectory(../clock ${CMAKE_BINARY_DIR}/clock)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(SYNOS_ALSA IMPORTED_TARGET alsa)
if(NOT SYNOS_ALSA_FOUND)
  message(WARNING "synos-control: alsa (libasound) not found — the unit is skipped.")
  return()
endif()

add_library(synos_control_core STATIC src/FakeBackend.cpp src/AlsaBackend.cpp src/ClockOut.cpp src/ControlService.cpp)
target_include_directories(synos_control_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(synos_control_core PRIVATE -Wall -Wextra)
target_link_libraries(synos_control_core PUBLIC synos_clock_client synos_svc PkgConfig::SYNOS_ALSA)

synos_add_service(control SOURCES main.cpp LIBS synos_control_core)
synos_add_api_doc_test(synos-control docs)

foreach(suite service clockout alsa program)
  add_executable(synos_control_${suite}_tests tests/${suite}Tests.cpp)
  target_link_libraries(synos_control_${suite}_tests PRIVATE synos_control_core synos_clock_core)
  target_compile_options(synos_control_${suite}_tests PRIVATE -Wall -Wextra)
endforeach()
add_test(NAME synos_control_service COMMAND synos_control_service_tests)
add_test(NAME synos_control_clockout COMMAND synos_control_clockout_tests)
add_test(NAME synos_control_alsa COMMAND synos_control_alsa_tests)
add_test(NAME synos_control_program COMMAND synos_control_program_tests $<TARGET_FILE:synos-control> $<TARGET_FILE:synos-clock>)
set_tests_properties(synos_control_service synos_control_clockout synos_control_alsa synos_control_program PROPERTIES TIMEOUT 60)
# No sequencer, or no right to it: the test says so and ctest shows "Skipped", not "Passed".
set_tests_properties(synos_control_alsa PROPERTIES SKIP_RETURN_CODE 77)
