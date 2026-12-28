# synos-guard — the real-time guard (REQUIREMENTS.md).
#
#   synos_rt      header only: arstro::rt, promote your own thread (include/rt/Rt.h). Any unit may link it.
#   synos-guard   the service.
#
# Works inside the repository build and alone: cmake -S apps/synos/guard -B /dev/shm/synos-guard
cmake_minimum_required(VERSION 3.16)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(synos_guard CXX)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  enable_testing()
endif()
if(NOT TARGET synos_svc)
  add_subdirectory(../svc ${CMAKE_BINARY_DIR}/svc)
endif()

add_library(synos_rt INTERFACE)
target_include_directories(synos_rt INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(synos_rt INTERFACE cxx_std_17)
find_package(Threads REQUIRED)
target_link_libraries(synos_rt INTERFACE Threads::Threads)

add_library(synos_guard_core STATIC
  src/Machine.cpp src/Threads.cpp src/Keeper.cpp src/Doctor.cpp src/Jitter.cpp src/Guard.cpp)
target_include_directories(synos_guard_core PUBLIC src)
target_compile_options(synos_guard_core PRIVATE -Wall -Wextra)
target_link_libraries(synos_guard_core PUBLIC synos_svc synos_rt)

synos_add_service(guard SOURCES src/main.cpp LIBS synos_guard_core)
synos_add_api_doc_test(synos-guard docs)

# share/ is installed by packaging/ (R-SYNOS-8), which owns where it goes. See share/README.md.

# ── tests ────────────────────────────────────────────────────────────────────────────────────
foreach(suite rt machine live)
  add_executable(synos_guard_${suite}_tests tests/${suite}Tests.cpp)
  target_link_libraries(synos_guard_${suite}_tests PRIVATE synos_guard_core)
  target_compile_options(synos_guard_${suite}_tests PRIVATE -Wall -Wextra)
  add_test(NAME synos_guard_${suite} COMMAND synos_guard_${suite}_tests)
  set_tests_properties(synos_guard_${suite} PROPERTIES TIMEOUT 60)
endforeach()
target_compile_definitions(synos_guard_rt_tests PRIVATE DESIGN="${CMAKE_CURRENT_SOURCE_DIR}/../docs/synos/synos.js"
  SHARE="${CMAKE_CURRENT_SOURCE_DIR}/share")
add_executable(synos_guard_make_tree tests/makeTree.cpp)
target_link_libraries(synos_guard_make_tree PRIVATE synos_guard_core)
add_test(NAME synos_guard_program COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/program.sh
  $<TARGET_FILE:synos-guard> $<TARGET_FILE:synos_guard_make_tree>)
add_test(NAME synos_guard_share COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/share.sh
  ${CMAKE_CURRENT_SOURCE_DIR}/share $<TARGET_FILE:synos_guard_make_tree>)
set_tests_properties(synos_guard_program synos_guard_share PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
