# Prism by arstro's VST3 (REQ-prism-8 — new 2026-12-04). The class ids are FROZEN: a host stores them in every
# project that uses the plugin — a changed id is a plugin that went missing. Its editor is attached by
# apps/solaris/plugins (the face in face/, through face/*InPlugin.h).
arstro_instrument_vst3(prism ArstroPrism
  TYPE prism NAME "Prism by arstro" CATEGORY kFxEQ
  PROCESSOR 0x0157EBC4 0x7CE444AB 0xA4FF4779 0xCFCA26E5
  CONTROLLER 0x6CF8C0AA 0x177E4B39 0xAEC49DEA 0x21447C26)
