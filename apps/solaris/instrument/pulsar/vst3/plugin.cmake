# Pulsar by arstro's VST3 (REQ-pulsar-4 — formerly kind 3, ids unchanged). The class ids are FROZEN: a host stores them in every
# project that uses the plugin — a changed id is a plugin that went missing. Its editor is attached by
# apps/solaris/plugins (the face in face/, through face/*InPlugin.h).
arstro_instrument_vst3(pulsar ArstroPulsar
  TYPE pulsar NAME "Pulsar by arstro" CATEGORY kInstrumentSynth
  PROCESSOR 0x8E07A5BA 0x6087428B 0x8AE5F8BD 0x4CE3DF1A
  CONTROLLER 0xF204DAC2 0x24E14018 0xA9B4EBF6 0x280F24DE)
