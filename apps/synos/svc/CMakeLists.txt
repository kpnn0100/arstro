# synos_svc — the shape every synos service shares (REQUIREMENTS.md).
#
#   synos_svc    static library: spec tables, codec, control socket, client, settings file, main
#   synos-echo   the example service of README.md, built and tested so the guide cannot rot
#
# Works inside the repository build and alone: cmake -S apps/synos/svc -B /dev/shm/synos-svc
cmake_minimum_required(VERSION 3.16)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(synos_svc CXX)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  enable_testing()
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/SynosService.cmake)
find_package(Threads REQUIRED)

add_library(synos_svc STATIC
  src/Spec.cpp src/Codec.cpp src/ApiDoc.cpp src/Paths.cpp src/Settings.cpp src/Log.cpp
  src/Service.cpp src/Client.cpp src/Main.cpp)
target_include_directories(synos_svc PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(synos_svc PUBLIC cxx_std_17)
target_compile_options(synos_svc PRIVATE -Wall -Wextra)
target_link_libraries(synos_svc PUBLIC Threads::Threads)

# ── the example ──────────────────────────────────────────────────────────────────────────────
synos_add_service(echo SOURCES tests/echo/main.cpp NO_INSTALL)
synos_add_api_doc_test(synos-echo ${CMAKE_CURRENT_SOURCE_DIR}/tests/echo/docs NAME synos_svc_echo_api_doc)

# ── tests ────────────────────────────────────────────────────────────────────────────────────
foreach(suite codec service socket client settings log)
  add_executable(synos_svc_${suite}_tests tests/${suite}Tests.cpp)
  target_link_libraries(synos_svc_${suite}_tests PRIVATE synos_svc)
  target_compile_options(synos_svc_${suite}_tests PRIVATE -Wall -Wextra)
  add_test(NAME synos_svc_${suite} COMMAND synos_svc_${suite}_tests)
  set_tests_properties(synos_svc_${suite} PROPERTIES TIMEOUT 60)
endforeach()
add_test(NAME synos_svc_program COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/program.sh $<TARGET_FILE:synos-echo>)
add_test(NAME synos_svc_drift COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/drift.sh
  ${CMAKE_COMMAND} ${CMAKE_CURRENT_SOURCE_DIR} $<TARGET_FILE:synos-echo>)
set_tests_properties(synos_svc_program synos_svc_drift PROPERTIES TIMEOUT 60)
