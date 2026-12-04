# Pulsar by arstro — its sound and device (a library), its unit tests, its VST3. Its face is built into Solaris's app
# (apps/solaris/app/CMakeLists.txt takes instrument/*/face/*.cpp).
arstro_instrument(pulsar dsp/AnalogSynth.cpp device/PulsarDevice.cpp)
arstro_instrument_tests(pulsar tests/analogTests.cpp tests/pulsarTests.cpp tests/expressionTests.cpp)
include(vst3/plugin.cmake)
