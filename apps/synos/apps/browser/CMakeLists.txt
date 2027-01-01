# synos.browser — a web browser for a finger (REQUIREMENTS.md).
#
#   synos_browser_model    addresses, places, the engine's process and its tabs; no window
#   synos-app-browser      the app, bundle synos.browser
#   synos-browser-engine   gets and renews the engine for one user, without root
find_package(JPEG)
if(NOT JPEG_FOUND)
  message(WARNING "synos.browser: libjpeg not found (package libjpeg-dev) — the browser is skipped.")
  return()
endif()
find_package(Threads REQUIRED)
# Linked in whole where there is an archive, like the rest of what the package holds (R-SYNOS-12).
find_library(BROWSER_JPEG NAMES libjpeg.a)
if(NOT BROWSER_JPEG)
  set(BROWSER_JPEG ${JPEG_LIBRARIES})
endif()
add_library(synos_browser_model STATIC model/Address.cpp model/Places.cpp model/Pipe.cpp model/Engine.cpp)
target_include_directories(synos_browser_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} PRIVATE ${JPEG_INCLUDE_DIR})
target_link_libraries(synos_browser_model PUBLIC arstro_ntwb Threads::Threads PRIVATE ${BROWSER_JPEG})
target_compile_options(synos_browser_model PRIVATE -Wall -Wextra)

set(BROWSER_GEN ${CMAKE_CURRENT_BINARY_DIR}/gen)
set(KIT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../kit)
file(GLOB BROWSER_ICON_SVGS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/icons/*.svg)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_custom_command(OUTPUT ${BROWSER_GEN}/BrowserIcons.h
  COMMAND ${CMAKE_COMMAND} -E make_directory ${BROWSER_GEN}
  COMMAND ${Python3_EXECUTABLE} ${KIT_DIR}/icons-svg-to-header.py ${CMAKE_CURRENT_SOURCE_DIR}/icons ${BROWSER_GEN}/BrowserIcons.h
  DEPENDS ${KIT_DIR}/icons-svg-to-header.py ${BROWSER_ICON_SVGS}
  COMMENT "synos browser: generating icon path tables" VERBATIM)
add_custom_target(synos_browser_icons DEPENDS ${BROWSER_GEN}/BrowserIcons.h)

add_executable(synos-app-browser main.cpp)
add_dependencies(synos-app-browser synos_browser_icons)
target_include_directories(synos-app-browser PRIVATE ${BROWSER_GEN})
target_link_libraries(synos-app-browser PRIVATE synos_app synos_browser_model)
target_compile_options(synos-app-browser PRIVATE -Wall -Wextra)
synos_bundle(synos-app-browser synos.browser ${CMAKE_CURRENT_SOURCE_DIR})
install(PROGRAMS synos-browser-engine DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT synos)

add_executable(synos_browser_model_tests tests/modelTests.cpp)
target_link_libraries(synos_browser_model_tests PRIVATE synos_browser_model)
add_test(NAME synos_browser_model COMMAND synos_browser_model_tests ${CMAKE_CURRENT_BINARY_DIR}/places)
if(TARGET synos-shell)
  # The real app in the real shell with the real engine, on pages of a server of the test's own. Skipped without an engine.
  add_test(NAME synos_browser_live COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/live.py $<TARGET_FILE_DIR:synos-shell> ${CMAKE_CURRENT_BINARY_DIR}/live)
  set_tests_properties(synos_browser_live PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
endif()
