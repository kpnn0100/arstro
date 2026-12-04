# True Position by arstro's VST3 (REQ-trueposition-7 — formerly kind 5, ids unchanged). The class ids are FROZEN: a host stores them in every
# project that uses the plugin — a changed id is a plugin that went missing. Its editor is attached by
# apps/solaris/plugins (the face in face/, through face/*InPlugin.h).
arstro_instrument_vst3(trueposition ArstroTruePosition
  TYPE trueposition NAME "True Position by arstro" CATEGORY kFxSpatial
  PROCESSOR 0x4B3969F0 0x8DFD4B15 0x86B192E2 0xF0443C6B
  CONTROLLER 0x172AA1D8 0x811A4AD9 0x838CD93E 0xB4CD1122)
