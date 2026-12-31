# Settings — the settings of the machine, one page for each part of it (REQUIREMENTS.md).
#
#   synos_settings_model   static library: state in, rows out; a row and a value in, a command out
#   synos-app-settings     the app, bundle synos.settings
add_library(synos_settings_model STATIC model/Row.cpp model/World.cpp model/Pages.cpp model/Pending.cpp)
target_include_directories(synos_settings_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(synos_settings_model PRIVATE -Wall -Wextra)
target_link_libraries(synos_settings_model PUBLIC synos_svc arstro_ntwb)

# The design's icons that the kit does not have, made into tables by the kit's own generator.
set(SETTINGS_ICON_HEADER ${CMAKE_CURRENT_BINARY_DIR}/gen/SettingsIcons.h)
set(KIT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../kit)
file(GLOB SETTINGS_ICON_SVGS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/icons/*.svg)
add_custom_command(OUTPUT ${SETTINGS_ICON_HEADER}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/gen
  COMMAND ${Python3_EXECUTABLE} ${KIT_DIR}/icons-svg-to-header.py ${CMAKE_CURRENT_SOURCE_DIR}/icons ${SETTINGS_ICON_HEADER}
  DEPENDS ${KIT_DIR}/icons-svg-to-header.py ${SETTINGS_ICON_SVGS}
  COMMENT "synos settings: generating icon path tables" VERBATIM)

add_executable(synos-app-settings main.cpp Links.cpp Facts.cpp ${SETTINGS_ICON_HEADER})
target_include_directories(synos-app-settings PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/gen)
target_link_libraries(synos-app-settings PRIVATE synos_app synos_settings_model)
target_compile_options(synos-app-settings PRIVATE -Wall -Wextra)
synos_bundle(synos-app-settings synos.settings ${CMAKE_CURRENT_SOURCE_DIR})

# ── tests ────────────────────────────────────────────────────────────────────────────────────
add_executable(synos_settings_model_tests tests/modelTests.cpp)
target_link_libraries(synos_settings_model_tests PRIVATE synos_settings_model)
target_compile_options(synos_settings_model_tests PRIVATE -Wall -Wextra)
foreach(suite pages absent audio video live midi devices network rest pending)
  add_test(NAME synos_settings_${suite} COMMAND synos_settings_model_tests ${CMAKE_CURRENT_SOURCE_DIR}/../.. ${suite})
endforeach()
# The real app in the real shell beside the real services on fake back ends; no display.
# tests/shots.py on the same stand makes a picture of every page.
if(TARGET synos-shell AND TARGET synos-video)
  find_package(Python3 COMPONENTS Interpreter QUIET)
endif()
if(Python3_FOUND)
  add_test(NAME synos_settings_live_app
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/live.py $<TARGET_FILE_DIR:synos-shell> ${CMAKE_CURRENT_BINARY_DIR}/live)
  set_tests_properties(synos_settings_live_app PROPERTIES TIMEOUT 180)
endif()
