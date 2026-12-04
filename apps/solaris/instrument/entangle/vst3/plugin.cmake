# Entangle by arstro's VST3 (REQ-entangle-7 — new 2026-12-04). The class ids are FROZEN: a host stores them in every
# project that uses the plugin — a changed id is a plugin that went missing. Its editor is attached by
# apps/solaris/plugins (the face in face/, through face/EntangleInPlugin.h).
arstro_instrument_vst3(entangle ArstroEntangle
  TYPE entangle NAME "Entangle by arstro" CATEGORY kFxReverb
  PROCESSOR 0xD5A1326C 0xD92A4CBD 0x9F9FAD95 0xB79817FA
  CONTROLLER 0x48D62843 0x8B674272 0xAD8E820A 0xAFB78313)
