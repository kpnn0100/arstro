# Venturi by arstro — the compressor: its sound and device (a library), its unit tests, its VST3. Its face is built into
# Solaris's app (apps/solaris/app/CMakeLists.txt takes instrument/*/face/*.cpp).
arstro_instrument(venturi dsp/Venturi.cpp device/VenturiDevice.cpp)
arstro_instrument_tests(venturi tests/venturiTests.cpp)
include(vst3/plugin.cmake)
