# synos.terminal — the shells of Arstro Remote on this screen (REQUIREMENTS.md).
#
#   synos_terminal_model   the emulator, the keys and the remote's protocol; no window
#   synos-app-terminal     the app, bundle synos.terminal
add_library(synos_terminal_model STATIC model/Screen.cpp model/Keys.cpp model/Remote.cpp)
target_include_directories(synos_terminal_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(synos_terminal_model PUBLIC arstro_ntwb)
target_compile_options(synos_terminal_model PRIVATE -Wall -Wextra)

add_executable(synos-app-terminal main.cpp)
target_link_libraries(synos-app-terminal PRIVATE synos_app synos_terminal_model)
target_compile_options(synos-app-terminal PRIVATE -Wall -Wextra)
synos_bundle(synos-app-terminal synos.terminal ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(synos_terminal_model_tests tests/modelTests.cpp)
target_link_libraries(synos_terminal_model_tests PRIVATE synos_terminal_model)
add_test(NAME synos_terminal_model COMMAND synos_terminal_model_tests)
if(TARGET synos-shell)
  # The real app in the real shell, with a stand-in for Arstro Remote that runs a real bash.
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  add_test(NAME synos_terminal_live COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/live.py $<TARGET_FILE_DIR:synos-shell> ${CMAKE_CURRENT_BINARY_DIR}/live)
  set_tests_properties(synos_terminal_live PROPERTIES TIMEOUT 90)
endif()
