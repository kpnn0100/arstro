# synos-net — Wi-Fi and Bluetooth, over NetworkManager and BlueZ (REQUIREMENTS.md).
#
#   synos_net_core   static library: the service without its main, for the tests
#   synos-net        the service
cmake_minimum_required(VERSION 3.16)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(synos_net CXX)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  enable_testing()
endif()
if(NOT TARGET synos_svc)
  add_subdirectory(../svc ${CMAKE_BINARY_DIR}/svc)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(SYNOS_GIO IMPORTED_TARGET gio-2.0)
if(NOT SYNOS_GIO_FOUND)
  message(WARNING "synos-net: gio-2.0 (libglib2.0-dev) not found — the unit is skipped.")
  return()
endif()

add_library(synos_net_core STATIC src/FakeBackend.cpp src/BusBackend.cpp src/NetService.cpp)
target_include_directories(synos_net_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(synos_net_core PRIVATE -Wall -Wextra)
target_link_libraries(synos_net_core PUBLIC synos_svc PkgConfig::SYNOS_GIO)

synos_add_service(net SOURCES main.cpp LIBS synos_net_core)
synos_add_api_doc_test(synos-net docs)

add_executable(synos_net_service_tests tests/serviceTests.cpp)
target_link_libraries(synos_net_service_tests PRIVATE synos_net_core)
add_test(NAME synos_net_service COMMAND synos_net_service_tests)
# The real back end against stand-ins of NetworkManager and BlueZ on a bus of the test's own.
find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_test(NAME synos_net_bus COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/bus.py $<TARGET_FILE:synos-net>)
set_tests_properties(synos_net_service synos_net_bus PROPERTIES TIMEOUT 60)
set_tests_properties(synos_net_bus PROPERTIES SKIP_RETURN_CODE 77)
