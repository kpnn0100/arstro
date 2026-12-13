# Grand by arstro — the physically modelled grand piano: its sound and device (a library), its unit tests, its VST3. It has
# no face of its own yet: Solaris and the plugin show its parameters on the default panel.
arstro_instrument(grand dsp/Grand.cpp device/GrandDevice.cpp)
arstro_instrument_tests(grand tests/grandTests.cpp)
include(vst3/plugin.cmake)
# what docs/calibration.md measures the model with (tools/*.py compare its WAVs with a real grand's)
add_executable(grand_render tools/grand_render.cpp)
target_link_libraries(grand_render PRIVATE arstro_instrument_grand)
