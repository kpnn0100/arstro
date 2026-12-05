# Venturi by arstro's VST3 (REQ-venturi-7 — new 2026-12-05). The class ids are FROZEN: a host stores them in every project
# that uses the plugin — a changed id is a plugin that went missing. Its editor is attached by apps/solaris/plugins (the
# face in face/, through face/VenturiInPlugin.h).
arstro_instrument_vst3(venturi ArstroVenturi
  TYPE venturi NAME "Venturi by arstro" CATEGORY kFxDynamics
  PROCESSOR 0xCC2B232D 0xA54A4025 0xA4970E8C 0x2E8D1AF6
  CONTROLLER 0x1C1B02A6 0x757446AD 0x9431B63C 0x8B8220C9)
