# synos-cc's reach over every service, and its MCP server (REQUIREMENTS.md).
#
#   synos_cc   static library: ../cli/Services (find, run, merge) and the agent's front end on it
#
# The program itself is declared in ../CMakeLists.txt with the shell; this unit gives it the library.
add_library(synos_cc STATIC ../cli/Services.cpp Agent.cpp Tools.cpp)
target_compile_options(synos_cc PRIVATE -Wall -Wextra)
target_link_libraries(synos_cc PUBLIC synos_svc synos_shell_core arstro_ntwb arstro_mcp)
target_link_libraries(synos-cc PRIVATE synos_cc)

# ── the tool catalogue: committed, and compared with what the program prints ─────────────────
set(TOOLS_DOC ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools.sh $<TARGET_FILE:synos-cc> ${CMAKE_CURRENT_SOURCE_DIR}/docs)
add_test(NAME synos_mcp_tools_doc COMMAND sh ${TOOLS_DOC})
add_custom_target(synos-cc-tools-doc COMMAND sh ${TOOLS_DOC} --write DEPENDS synos-cc VERBATIM)

# ── tests ────────────────────────────────────────────────────────────────────────────────────
# The real synos-cc as a child process, against services made of svc/ in the test itself.
foreach(suite cc mcp)
  add_executable(synos_${suite}_tests tests/${suite}Tests.cpp)
  target_link_libraries(synos_${suite}_tests PRIVATE synos_svc arstro_ntwb)
  target_compile_options(synos_${suite}_tests PRIVATE -Wall -Wextra)
  add_test(NAME synos_${suite}_services COMMAND synos_${suite}_tests $<TARGET_FILE:synos-cc>)
  set_tests_properties(synos_${suite}_services PROPERTIES TIMEOUT 120)
endforeach()
if(TARGET synos-shell)
  # The same program against the REAL shell, headless: its own socket grammar, Live mode, and a real picture.
  add_test(NAME synos_mcp_real_shell COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/realShell.sh
    $<TARGET_FILE:synos-shell> $<TARGET_FILE:synos-cc>)
  set_tests_properties(synos_mcp_real_shell PROPERTIES TIMEOUT 120)
endif()
if(TARGET synos-video)
  # A camera frame from the REAL synos-video, on its test pattern: the source starts for it.
  add_test(NAME synos_mcp_real_video COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/realVideo.py
    $<TARGET_FILE:synos-video> $<TARGET_FILE:synos-cc>)
  set_tests_properties(synos_mcp_real_video PROPERTIES TIMEOUT 60)
endif()
