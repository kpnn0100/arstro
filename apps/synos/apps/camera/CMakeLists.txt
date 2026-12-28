# synos.camera — photo, video and raw, with a gallery: the front end of synos-video (REQUIREMENTS.md).
#
#   synos_camera_model   the service's lines in, a page out; a touch in, a command line out; no window
#   synos-app-camera     the app
# ServiceFeed.h and Parts.h are Patchbay's (../patchbay/shared).
add_library(synos_camera_model STATIC model/CameraModel.cpp model/Screen.cpp)
target_include_directories(synos_camera_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../patchbay/shared)
target_link_libraries(synos_camera_model PUBLIC synos_app synos_svc)
target_compile_options(synos_camera_model PRIVATE -Wall -Wextra)

# The proposal's icons that the kit does not have, made into tables by the kit's own generator.
set(CAMERA_GEN ${CMAKE_CURRENT_BINARY_DIR}/gen)
set(KIT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../kit)
file(GLOB CAMERA_ICON_SVGS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/icons/*.svg)
add_custom_command(OUTPUT ${CAMERA_GEN}/CameraIcons.h
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CAMERA_GEN}
  COMMAND ${Python3_EXECUTABLE} ${KIT_DIR}/icons-svg-to-header.py ${CMAKE_CURRENT_SOURCE_DIR}/icons ${CAMERA_GEN}/CameraIcons.h
  DEPENDS ${KIT_DIR}/icons-svg-to-header.py ${CAMERA_ICON_SVGS}
  COMMENT "synos camera: generating icon path tables" VERBATIM)
add_custom_target(synos_camera_icons DEPENDS ${CAMERA_GEN}/CameraIcons.h)

# the views are headers
add_library(synos_camera_view INTERFACE)
add_dependencies(synos_camera_view synos_camera_icons)
target_include_directories(synos_camera_view INTERFACE ${CAMERA_GEN})
target_link_libraries(synos_camera_view INTERFACE synos_camera_model synos_video_preview)

add_executable(synos-app-camera main.cpp)
target_link_libraries(synos-app-camera PRIVATE synos_camera_view)
target_compile_options(synos-app-camera PRIVATE -Wall -Wextra)
synos_bundle(synos-app-camera synos.camera ${CMAKE_CURRENT_SOURCE_DIR})

# ── tests ────────────────────────────────────────────────────────────────────────────────────
add_executable(synos_camera_model_tests tests/modelTests.cpp)
target_link_libraries(synos_camera_model_tests PRIVATE synos_camera_model)
add_test(NAME synos_camera_model COMMAND synos_camera_model_tests ${CMAKE_CURRENT_SOURCE_DIR}/tests/dumps)

add_executable(synos_camera_view_tests tests/viewTests.cpp)
target_link_libraries(synos_camera_view_tests PRIVATE synos_camera_view)
add_test(NAME synos_camera_view COMMAND synos_camera_view_tests ${CMAKE_CURRENT_SOURCE_DIR}/tests/dumps)

if(TARGET synos-shell AND TARGET synos-video)
  # The real app on the real shell with the real synos-video on its test pattern, no screen, no camera: a finger
  # takes a photo and a raw take, and the service and the disk are asked whether it happened.
  add_test(NAME synos_camera_live
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/live.py $<TARGET_FILE_DIR:synos-shell>)
  set_tests_properties(synos_camera_live PROPERTIES TIMEOUT 180)
endif()
