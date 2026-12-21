# Aether by arstro's VST3 (REQ-aether-16 — new 2026-12-21). The class ids are FROZEN: a host stores them in every project
# that uses the plugin — a changed id is a plugin that went missing. Its editor is attached by apps/solaris/plugins (the
# face in face/, through face/AetherInPlugin.h).
arstro_instrument_vst3(aether ArstroAether
  TYPE aether NAME "Aether by arstro" CATEGORY kFxVocals
  PROCESSOR 0xA2452B34 0xA82E40B9 0x9404CE75 0xE4F63A5A
  CONTROLLER 0x186219B7 0x4FD04726 0x877BF67D 0xF8417888)
