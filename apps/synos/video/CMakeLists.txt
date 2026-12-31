# synos-video — sources, capture, raw and coded takes, jobs, the shared preview (REQUIREMENTS.md).
#
#   synos-video           the service; it runs itself again as the worker of a job
#   synos_video_preview   header only: include/synosvideo/Preview.h, for an app that shows the preview
#
# No media framework is linked: ffmpeg and gst-launch-1.0 are helper processes, found when the service starts.
cmake_minimum_required(VERSION 3.16)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(synos_video C CXX)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  enable_testing()
endif()
if(NOT TARGET synos_svc)
  add_subdirectory(../svc ${CMAKE_BINARY_DIR}/svc)
endif()

add_library(synos_video_preview INTERFACE)
target_include_directories(synos_video_preview INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_library(synos_video_core STATIC
  src/Json.cpp src/Frame.cpp src/Arh.cpp src/Process.cpp src/Coders.cpp src/Worker.cpp src/Timecode.cpp
  src/Look.cpp src/Monitor.cpp src/Png.cpp src/Source.cpp src/V4l2.cpp src/Capture.cpp src/Audio.cpp
  src/Gpio.cpp src/Takes.cpp src/Jobs.cpp src/Player.cpp src/Video.cpp)
target_include_directories(synos_video_core PUBLIC src)
target_compile_features(synos_video_core PUBLIC cxx_std_17)
target_compile_options(synos_video_core PRIVATE -Wall -Wextra)
target_link_libraries(synos_video_core PUBLIC synos_svc synos_video_preview)
target_include_directories(synos_video_core PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../guard/include)  # rt/Rt.h: a header, nothing to link
# the per-pixel loops
set_source_files_properties(src/Frame.cpp src/Look.cpp src/Monitor.cpp PROPERTIES COMPILE_OPTIONS "-O3")
find_package(ZLIB QUIET)
if(ZLIB_FOUND)
  target_link_libraries(synos_video_core PRIVATE ZLIB::ZLIB)
  target_compile_definitions(synos_video_core PRIVATE SYNOS_HAVE_ZLIB)
endif()

synos_add_service(video SOURCES src/main.cpp LIBS synos_video_core)
synos_add_api_doc_test(synos-video docs)

# ── tests ────────────────────────────────────────────────────────────────────────────────────
# All on the test pattern, with small frames, in a private folder on /dev/shm. No test starts a camera.
foreach(suite arh core jobs service player program)
  add_executable(synos_video_${suite}_tests tests/${suite}Tests.cpp)
  target_link_libraries(synos_video_${suite}_tests PRIVATE synos_video_core)
  target_compile_options(synos_video_${suite}_tests PRIVATE -Wall -Wextra)
endforeach()
add_test(NAME synos_video_arh COMMAND synos_video_arh_tests)
add_test(NAME synos_video_core COMMAND synos_video_core_tests)
add_test(NAME synos_video_jobs COMMAND synos_video_jobs_tests)
add_test(NAME synos_video_service COMMAND synos_video_service_tests)
add_test(NAME synos_video_player COMMAND synos_video_player_tests)
add_test(NAME synos_video_program COMMAND synos_video_program_tests $<TARGET_FILE:synos-video>)
set_tests_properties(synos_video_arh synos_video_core synos_video_jobs synos_video_service synos_video_player synos_video_program PROPERTIES TIMEOUT 180)
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
  add_test(NAME synos_video_controller_files
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/compat.py $<TARGET_FILE:synos_video_arh_tests>)
endif()
# What this machine has: asks each /dev/video* what it can do and starts none.
add_executable(synos_video_devices_test tests/devicesTest.cpp)
target_link_libraries(synos_video_devices_test PRIVATE synos_video_core)
add_test(NAME synos_video_devices COMMAND synos_video_devices_test)
set_tests_properties(synos_video_devices PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30)

# Not a test: frames per second of the lossless coders on this machine.
add_executable(synos_video_bench EXCLUDE_FROM_ALL tests/bench.cpp)
target_link_libraries(synos_video_bench PRIVATE synos_video_core)
