# True Position — requirements

Moved 2026-12-04 from the DSP library's `docs/requirements.md` with the instrument (each arstro instrument is one folder:
Solaris R-UI-30). The ids are unchanged. Its math: [`../dsp/README.md`](../dsp/README.md). Solaris's side of it: the
R- lines named here, in `apps/solaris/REQUIREMENTS.md`.

### TruePosition — a sound placed in a room (source: user request, 2026-12-04: *"Here is my trueposition https://github.com/kpnn0100/TruePosition bring it to arstro and solaris using artboard and native dsp of arstro … the goal is porting from juce to arstro framework"*)

- **REQ-trueposition-1** **The room and the ears.** A box of 1 … 40 m a side; the listener at its centre, two ears 20 cm
  apart on x; the source at (p + 1)·L/2, p ∈ [−1, 1]³ — the original plugin's mapping (`trueposition/dsp/README.md` (T1), (T2)).
- **REQ-trueposition-2** **Every path is a delay and a distance.** The direct path and the six first-order wall images
  (T3), each to each ear: delayed by its length over 343 m/s, quieter by 1/d (T4); no path under 10 cm.
- **REQ-trueposition-3** **The head shadows.** Each path's share above 500 Hz falls with how far it comes from behind the
  ear — the original's piecewise-linear shadow, the right ear the left's mirror (T5; the original's right ear was fixed by
  a bug, here mirrored).
- **REQ-trueposition-4** **The mix.** Dry (the direct path), wet (the reflections through a low cut and a high cut) and
  the library's reverb sized by the reflections (T7)–(T9); keep gain holds the louder ear's direct path at unity (T6).
- **REQ-trueposition-5** **A move is heard, not clicked.** Paths glide to a new geometry with τ = 20 ms (T10); before the
  first sample nothing glides.
- **REQ-trueposition-6** **A device.** Registry type `trueposition` (an Effect), its thirteen parameters the original's
  with its ranges and defaults; a stereo input averaged into the source; the same samples however a host cuts time; no
  allocation while playing. Amends REQ-device-14.
- **REQ-trueposition-7** **A VST3 plugin.** `ArstroTruePosition.vst3` ("True Position by arstro", `Fx|Spatial`, kind 5, frozen
  ids in `apps/vst3/README.md`): a stereo input bus worked on in place, stereo out; equal to the device sample for sample
  (`vst3_equivalence`, two tones in, the source moved and the room changed off the block's grid); passes the SDK's
  validator. Its editor is Solaris's True Position face (Solaris R-UI-28) when the umbrella builds it.
