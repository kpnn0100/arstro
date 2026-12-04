# Drum Factory by arstro — its sound and device (a library), its unit tests, its VST3. Its face is built into Solaris's app
# (apps/solaris/app/CMakeLists.txt takes instrument/*/face/*.cpp).
arstro_instrument(drumfactory dsp/DrumFactory.cpp device/DrumFactoryDevice.cpp)
arstro_instrument_tests(drumfactory tests/drumFactoryTests.cpp)
include(vst3/plugin.cmake)
