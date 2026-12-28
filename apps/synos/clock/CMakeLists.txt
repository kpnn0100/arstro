# synos-clock — one tempo and transport for the machine (REQUIREMENTS.md).
#
#   synos_clock_client   static library, for apps: arstro::clock, reads the shared page
#   synos_clock_core     static library: the service without its main, for the tests here and in ../control
#   synos-clock          the service
cmake_minimum_required(VERSION 3.16)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(synos_clock CXX)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  enable_testing()
endif()
if(NOT TARGET synos_svc)
  add_subdirectory(../svc ${CMAKE_BINARY_DIR}/svc)
endif()

add_library(synos_clock_client STATIC src/Clock.cpp)
target_include_directories(synos_clock_client PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(synos_clock_client PUBLIC cxx_std_17)
target_compile_options(synos_clock_client PRIVATE -Wall -Wextra)
target_link_libraries(synos_clock_client PRIVATE synos_svc)

add_library(synos_clock_core STATIC src/PageWriter.cpp src/Followers.cpp src/ClockService.cpp)
target_include_directories(synos_clock_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(synos_clock_core PRIVATE -Wall -Wextra)
target_link_libraries(synos_clock_core PUBLIC synos_clock_client synos_svc)

synos_add_service(clock SOURCES main.cpp LIBS synos_clock_core)
synos_add_api_doc_test(synos-clock docs)

foreach(suite page transport service program)
  add_executable(synos_clock_${suite}_tests tests/${suite}Tests.cpp)
  target_link_libraries(synos_clock_${suite}_tests PRIVATE synos_clock_core)
  target_compile_options(synos_clock_${suite}_tests PRIVATE -Wall -Wextra)
endforeach()
add_test(NAME synos_clock_page COMMAND synos_clock_page_tests)
add_test(NAME synos_clock_transport COMMAND synos_clock_transport_tests)
add_test(NAME synos_clock_service COMMAND synos_clock_service_tests)
add_test(NAME synos_clock_program COMMAND synos_clock_program_tests $<TARGET_FILE:synos-clock>)
set_tests_properties(synos_clock_page synos_clock_transport synos_clock_service synos_clock_program PROPERTIES TIMEOUT 60)
