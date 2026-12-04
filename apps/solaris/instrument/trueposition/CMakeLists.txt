# True Position by arstro — its sound and device (a library), its unit tests, its VST3. Its face is built into Solaris's app
# (apps/solaris/app/CMakeLists.txt takes instrument/*/face/*.cpp).
arstro_instrument(trueposition dsp/TruePosition.cpp device/TruePositionDevice.cpp)
arstro_instrument_tests(trueposition tests/truePositionTests.cpp)
include(vst3/plugin.cmake)
