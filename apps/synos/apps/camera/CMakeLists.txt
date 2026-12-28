# synos.camera — photo, video and raw, with a gallery: the front end of synos-video (REQUIREMENTS.md).
#
#   synos_camera_model   the service's lines in, a page out; a touch in, a command line out; no window
#   synos-app-camera     the app
# ServiceFeed.h and Parts.h are Patchbay's (../patchbay/shared).
add_library(synos_camera_model STATIC model/CameraModel.cpp)
target_include_directories(synos_camera_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../patchbay/shared)
target_link_libraries(synos_camera_model PUBLIC synos_app synos_svc)
target_compile_options(synos_camera_model PRIVATE -Wall -Wextra)

add_executable(synos-app-camera main.cpp)
target_link_libraries(synos-app-camera PRIVATE synos_camera_model synos_video_preview)
target_compile_options(synos-app-camera PRIVATE -Wall -Wextra)
synos_bundle(synos-app-camera synos.camera ${CMAKE_CURRENT_SOURCE_DIR})

# ── tests ────────────────────────────────────────────────────────────────────────────────────
add_executable(synos_camera_model_tests tests/modelTests.cpp)
target_link_libraries(synos_camera_model_tests PRIVATE synos_camera_model)
add_test(NAME synos_camera_model COMMAND synos_camera_model_tests ${CMAKE_CURRENT_SOURCE_DIR}/tests/dumps)

add_executable(synos_camera_view_tests tests/viewTests.cpp)
target_link_libraries(synos_camera_view_tests PRIVATE synos_camera_model synos_video_preview)
add_test(NAME synos_camera_view COMMAND synos_camera_view_tests ${CMAKE_CURRENT_SOURCE_DIR}/tests/dumps)

if(TARGET synos-shell AND TARGET synos-video)
  # The real app on the real shell with the real synos-video on its test pattern, no screen, no camera: a finger
  # takes a photo and a raw take, and the service and the disk are asked whether it happened.
  add_test(NAME synos_camera_live
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/live.py $<TARGET_FILE_DIR:synos-shell>)
  set_tests_properties(synos_camera_live PROPERTIES TIMEOUT 180)
endif()
