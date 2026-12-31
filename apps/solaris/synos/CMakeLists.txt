# solaris-synos — Solaris on the touch stack (R-SYNOS): the SAME app as the window, drawn into the buffer synos gives it.
# Added after apps/synos (the top CMakeLists), because it needs the SDK's target.
set(SOLARIS_SYNOS_BUNDLE ${CMAKE_CURRENT_BINARY_DIR}/bundle/arstro.solaris)
add_executable(solaris-synos main.cpp)
# synos_app first: both sides embed cosmo's typeface, and the kit's table holds one face more
target_link_libraries(solaris-synos PRIVATE synos_app solaris_app solaris_host solaris_core)
if(TARGET solaris_control)
  target_link_libraries(solaris-synos PRIVATE solaris_control)
endif()
target_compile_options(solaris-synos PRIVATE -Wall -Wextra)
set_target_properties(solaris-synos PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${SOLARIS_SYNOS_BUNDLE}/bin)
# The bundle stands by itself (R-PKG-1): the factory presets and templates go with it.
add_custom_command(TARGET solaris-synos POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/manifest.synos ${CMAKE_CURRENT_SOURCE_DIR}/icon.png ${SOLARIS_SYNOS_BUNDLE}
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/../presets ${SOLARIS_SYNOS_BUNDLE}/share/presets
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/../templates ${SOLARIS_SYNOS_BUNDLE}/share/templates
  VERBATIM)
# The agent reaches the open song through solaris-cc, looked for beside this program (R-AGENT-3, R-SYNOS-6).
if(TARGET solaris-cc)
  add_custom_command(TARGET solaris-synos POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:solaris-cc> ${SOLARIS_SYNOS_BUNDLE}/bin/solaris-cc VERBATIM)
  add_dependencies(solaris-synos solaris-cc)
endif()

add_executable(solaris_synos_hands_tests tests/handsTests.cpp)
target_link_libraries(solaris_synos_hands_tests PRIVATE synos_kit)
add_test(NAME solaris_synos_hands COMMAND solaris_synos_hands_tests)
if(TARGET synos-shell)
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  add_test(NAME solaris_synos_live COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/live.py
           $<TARGET_FILE_DIR:synos-shell> ${SOLARIS_SYNOS_BUNDLE} ${CMAKE_CURRENT_BINARY_DIR}/live)
  set_tests_properties(solaris_synos_live PROPERTIES TIMEOUT 120)
endif()
