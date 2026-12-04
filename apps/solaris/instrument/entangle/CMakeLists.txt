# Entangle by arstro — the reverb: its sound and device (a library), its unit tests, its VST3. Its face is built into
# Solaris's app (apps/solaris/app/CMakeLists.txt takes instrument/*/face/*.cpp).
arstro_instrument(entangle dsp/Entangle.cpp device/EntangleDevice.cpp)
arstro_instrument_tests(entangle tests/entangleTests.cpp)
include(vst3/plugin.cmake)
