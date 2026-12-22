# Aether by arstro — the vocal chain: its sound and device (a library), its unit tests, its VST3. Its face is built into
# Solaris's app (apps/solaris/app/CMakeLists.txt takes instrument/*/face/*.cpp). Built a module at a time
# (skill arstro.solaris.aether.continue): a new module is a new dsp/<Module>.cpp here and parameters APPENDED to the device.
arstro_instrument(aether dsp/Aether.cpp dsp/Gate.cpp dsp/Ear.cpp dsp/Tune.cpp dsp/DeEss.cpp dsp/Eq.cpp dsp/Compress.cpp dsp/Warmth.cpp dsp/Chorus.cpp dsp/Harmony.cpp device/AetherDevice.cpp)
target_link_libraries(arstro_instrument_aether PUBLIC arstro_instrument_prism arstro_instrument_venturi) # the EQ's filters (REQ-aether-20), the compressor (REQ-aether-21)
arstro_instrument_tests(aether tests/aetherTests.cpp)
include(vst3/plugin.cmake)
