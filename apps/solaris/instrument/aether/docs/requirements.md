# Aether — requirements

Source: user request, 2026-12-21 — *"now make me Arstro Aether / this will be a filter use for vocal / it will include /
- de es / - pitch correction / - eq / - compressor / - chorus / - harmony (like pitch correction but in send) / - delay /
- reverb / add more if needed / propose the design first, give me 5 option"*.

**State: designing.** Five faces are on [`design-options.html`](design-options.html) (a sketch — no sound). Nothing is
built, and nothing is to be built, until the user picks a face. The lines below are a DRAFT, to be fixed with that choice.

- **REQ-aether-1** **One device for a voice.** "Aether by arstro" (type `aether`, an Effect): everything between the
  microphone and the mix, in one device, every value a parameter.
- **REQ-aether-2** **The modules the user named**, each with an on/off: a de-esser, pitch correction to a key and scale,
  an equaliser, a compressor, a chorus, harmony voices, a delay, a reverb.
- **REQ-aether-3** **Harmony is a send.** *"like pitch correction but in send"*: voices pitched to intervals of the key,
  made beside the dry voice and mixed in by a level — never replacing it. (Proposed: up to three voices, each with its
  interval, level and pan.)
- **REQ-aether-4** **Proposed additions** (*"add more if needed"*) — each awaits the user's yes: a gate before the chain,
  a warmth (soft saturation) after the compressor, an output stage (level and a limiter).
- **REQ-aether-5** **Its engines are the suite's.** The equaliser, compressor and reverb reuse what Prism, Venturi and
  Entangle are built from; pitch detection and pitch shifting are new building blocks of the DSP library (none exists
  since 2026-12-03).
- **REQ-aether-6** **A face the user chose** from the design page, in a window in Solaris and in its VST3.

Open, on the page: which additions stay; a "Live" low-latency mode for singing through it; a fixed or a draggable order;
one device or a rack of small ones.
