# synos.monitor — how the machine is doing: sound, processor, clock, real time (REQUIREMENTS.md).
#
#   synos_monitor_model   the services' lines in, what the cards say out; no window
#   synos-app-monitor     the app
# ServiceFeed.h and Parts.h are Patchbay's (../patchbay/shared).
set(SYNOS_APP_SHARED ${CMAKE_CURRENT_SOURCE_DIR}/../patchbay/shared)
add_library(synos_monitor_model STATIC src/MonitorModel.cpp)
target_include_directories(synos_monitor_model PUBLIC src ${SYNOS_APP_SHARED})
target_link_libraries(synos_monitor_model PUBLIC synos_app synos_svc)
target_compile_options(synos_monitor_model PRIVATE -Wall)

add_executable(synos-app-monitor src/main.cpp)
target_link_libraries(synos-app-monitor PRIVATE synos_monitor_model)
synos_bundle(synos-app-monitor synos.monitor ${CMAKE_CURRENT_SOURCE_DIR})

# ── tests ────────────────────────────────────────────────────────────────────────────────────
add_executable(synos_monitor_model_tests tests/modelTests.cpp)
target_link_libraries(synos_monitor_model_tests PRIVATE synos_monitor_model)
add_test(NAME synos_monitor_model COMMAND synos_monitor_model_tests ${CMAKE_CURRENT_SOURCE_DIR}/tests/dumps)

add_executable(synos_monitor_view_tests tests/viewTests.cpp)
target_link_libraries(synos_monitor_view_tests PRIVATE synos_monitor_model)
add_test(NAME synos_monitor_view COMMAND synos_monitor_view_tests)

if(TARGET synos-shell)
  # The real app on the real shell with the real guard on a made-up machine, no screen.
  add_test(NAME synos_monitor_live
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/live.py $<TARGET_FILE_DIR:synos-shell>)
  set_tests_properties(synos_monitor_live PROPERTIES TIMEOUT 120)
endif()
