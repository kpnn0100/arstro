# CMake helpers for synos services. Included by svc/CMakeLists.txt; the functions are then known to
# every unit added after it.
include(GNUInstallDirs)
set(SYNOS_SVC_CMAKE_DIR ${CMAKE_CURRENT_LIST_DIR} CACHE INTERNAL "synos_svc: where ApiDoc.cmake is")

# synos_add_service(<name> SOURCES <file>... [LIBS <lib>...] [NO_INSTALL])
#   The program synos-<name>, linked with synos_svc, installed with COMPONENT synos.
function(synos_add_service name)
  cmake_parse_arguments(ARG "NO_INSTALL" "" "SOURCES;LIBS" ${ARGN})
  if(ARG_UNPARSED_ARGUMENTS OR NOT ARG_SOURCES)
    message(FATAL_ERROR "synos_add_service(${name}): expected SOURCES <file>... [LIBS <lib>...] [NO_INSTALL], got '${ARGN}'")
  endif()
  add_executable(synos-${name} ${ARG_SOURCES})
  target_link_libraries(synos-${name} PRIVATE synos_svc ${ARG_LIBS})
  target_compile_options(synos-${name} PRIVATE -Wall -Wextra)
  if(NOT ARG_NO_INSTALL)
    install(TARGETS synos-${name} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT synos)
  endif()
endfunction()

# synos_add_api_doc_test(<target> <docs dir> [NAME <test name>])
#   A test that compares <docs dir>/API.md and api.json with what the program prints, and the
#   target <target>-api-doc that rewrites them. Default test name: synos-clock -> synos_clock_api_doc.
function(synos_add_api_doc_test target docs)
  cmake_parse_arguments(ARG "" "NAME" "" ${ARGN})
  if(NOT ARG_NAME)
    string(REPLACE "-" "_" ARG_NAME "${target}_api_doc")
  endif()
  get_filename_component(docs "${docs}" ABSOLUTE)
  set(script ${SYNOS_SVC_CMAKE_DIR}/ApiDoc.cmake)
  add_test(NAME ${ARG_NAME} COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:${target}> -DDOCS=${docs} -P ${script})
  add_custom_target(${target}-api-doc
    COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:${target}> -DDOCS=${docs} -DWRITE=ON -P ${script}
    DEPENDS ${target} VERBATIM COMMENT "Writing ${docs}/API.md and api.json")
endfunction()
