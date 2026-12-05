# Solaris — the Arstro DAW. See REQUIREMENTS.md and docs/architecture.md.
#
# Its sound is the DSP library's (R-DSP-1): the engine links arstro_dsp and hosts its devices;
# nothing below this directory implements DSP.
add_subdirectory(model)    # the .slp: no sound, no I/O
add_subdirectory(strings)  # the window's words in the user's language (R-ACCESS-2): no dependencies
if(TARGET arstro_dsp)
  add_subdirectory(instrument) # the arstro instruments, each one folder; their catalog is what Solaris offers (R-UI-30)
  add_subdirectory(engine) # the MixGraph renderer: hosts arstro_dsp's devices
  add_subdirectory(core)   # the service: grammar, events, model, compile, render
  add_subdirectory(host)   # files (FFmpeg decode, WAV write); devices and settings later
  add_subdirectory(cli)    # solaris-cc: the whole app with no window
  add_subdirectory(app)    # the UI over AppHooks — links no service
else()
  message(STATUS "solaris: engine skipped (needs the DSP library, ARSTRO_BUILD_DSP=ON)")
endif()

# The GTK window: the app's hooks bound to the service. The ONLY OS code in the GUI.
if(TARGET solaris_app AND TARGET solaris_host)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SOLARIS_GTK3 IMPORTED_TARGET gtk+-3.0)
  if(SOLARIS_GTK3_FOUND)
    add_executable(solaris ${CMAKE_CURRENT_SOURCE_DIR}/linux_main.cpp)
    target_link_libraries(solaris PRIVATE solaris_app solaris_host PkgConfig::SOLARIS_GTK3)
    if(TARGET solaris_control)
      target_link_libraries(solaris PRIVATE solaris_control) # --control (R-SVC-5)
    endif()
  else()
    message(STATUS "solaris: the window skipped (no GTK3); solaris-cc and the tests still build")
  endif()
endif()

# other makers' VST3 plugins, each out of process (R-VST-6): the helper, where the SDK was found
# R-WEB-1: Solaris in a browser on this machine — the SAME app as the window (its frames streamed to a page, the page's
# hand sent back): `solaris-web [--port 8796] [song.slp]`, then http://127.0.0.1:8796/
if(TARGET solaris_app AND TARGET solaris_host)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SOLARIS_WEB_GLIB IMPORTED_TARGET glib-2.0)
  pkg_check_modules(SOLARIS_WEB_CAIRO IMPORTED_TARGET cairo)
  pkg_check_modules(SOLARIS_WEB_ZLIB IMPORTED_TARGET zlib)
  if(SOLARIS_WEB_GLIB_FOUND AND SOLARIS_WEB_CAIRO_FOUND AND SOLARIS_WEB_ZLIB_FOUND)
    add_executable(solaris-web ${CMAKE_CURRENT_SOURCE_DIR}/web_main.cpp ${CMAKE_SOURCE_DIR}/core/Artboard/src/adapter/native/CairoTarget.cpp)
    target_link_libraries(solaris-web PRIVATE solaris_app solaris_host PkgConfig::SOLARIS_WEB_GLIB PkgConfig::SOLARIS_WEB_CAIRO PkgConfig::SOLARIS_WEB_ZLIB)
    target_compile_definitions(solaris-web PRIVATE SOLARIS_WEBFACE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/webface")
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND AND TARGET solaris-cc)
      add_test(NAME solaris_web COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/web/webFaceTest.py $<TARGET_FILE:solaris-web>)
    endif()
  endif()
endif()

add_subdirectory(plughost)

# Basic Synth and Drum Machine as VST3 plugins: their own editor, in the Arstro look (R-VST-7)
if(TARGET solaris_app)
  add_subdirectory(plugins)
endif()

# the faces proved equal (R-SVC-5…7): the control channel and attach, the web adapter, and the
# equivalence test — one script through solaris-cc and through a live window (tests/acceptance)
if(TARGET solaris-cc)
  add_subdirectory(tests)
endif()
