# synos.patchbay — what is connected to what: sound, picture, MIDI (REQUIREMENTS.md).
#
#   synos_patchbay_model   the services' lines in, a page out; no window
#   synos-app-patchbay     the app
#   shared/                headers Monitor uses too
add_library(synos_patchbay_model STATIC src/PatchModel.cpp)
target_include_directories(synos_patchbay_model PUBLIC src shared)
target_link_libraries(synos_patchbay_model PUBLIC synos_app synos_svc)
target_compile_options(synos_patchbay_model PRIVATE -Wall)

add_executable(synos-app-patchbay src/main.cpp)
target_link_libraries(synos-app-patchbay PRIVATE synos_patchbay_model)
synos_bundle(synos-app-patchbay synos.patchbay ${CMAKE_CURRENT_SOURCE_DIR})

# ── tests ────────────────────────────────────────────────────────────────────────────────────
add_executable(synos_patchbay_model_tests tests/modelTests.cpp)
target_link_libraries(synos_patchbay_model_tests PRIVATE synos_patchbay_model)
add_test(NAME synos_patchbay_model COMMAND synos_patchbay_model_tests ${CMAKE_CURRENT_SOURCE_DIR}/tests/dumps)

add_executable(synos_patchbay_view_tests tests/viewTests.cpp)
target_link_libraries(synos_patchbay_view_tests PRIVATE synos_patchbay_model)
add_test(NAME synos_patchbay_view COMMAND synos_patchbay_view_tests)

if(TARGET synos-shell)
  # The real app on the real shell with the real services, no screen: a finger makes a route, a loop is refused.
  add_test(NAME synos_patchbay_live
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/live.py $<TARGET_FILE_DIR:synos-shell>)
  set_tests_properties(synos_patchbay_live PROPERTIES TIMEOUT 120)
endif()
