# Aether — requirements

Source: user request, 2026-12-21 — *"now make me Arstro Aether / this will be a filter use for vocal / it will include /
- de es / - pitch correction / - eq / - compressor / - chorus / - harmony (like pitch correction but in send) / - delay /
- reverb / add more if needed / propose the design first, give me 5 option"*.

**State: designing — face A (Rack) chosen; awaiting the word to build.** The current round is [`design-options-4.html`](design-options-4.html) (a sketch — no sound); rounds 1–2 were [`design-options.html`](design-options.html). Nothing is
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

Second request, 2026-12-21 (on round 1 of the page) — *"not correct, each filter need to have detail of it, example tune
need to select key and scale type / harmony will follow tune and user can add a voice at +5th or -5th or +3rd fully
custom, dynamic voice count / the same for every other / and need 2 mode, realtime mode and full mode, so that i can use
this for performance"*.

- **REQ-aether-7** **Every module has its own controls**, in its own units — not one amount. Tune: key, scale type (and
  a scale of the user's own notes), retune speed, humanize, vibrato kept, transpose, fine tune, reference, formant. The
  others likewise (the page lists each module's proposed set; the user's corrections fix it).
- **REQ-aether-8** **Harmony follows Tune** (its key and scale) **and is a list of voices the user adds and removes**,
  each at an interval of its own above or below (+3rd, +5th, −5th, … an octave or more), with level, pan and detune.
  (**AMENDS REQ-aether-3**'s "up to three". Proposed for the build: up to 8, a fixed parameter list with a switch each,
  as a host stores parameter ids.)
- **REQ-aether-9** **Two modes.** **Realtime** — for performing through it: no look-ahead anywhere, the least delay
  (target under about 10 ms, to be measured). **Full** — for the mix: look-ahead, finer pitch tracking, linear-phase EQ
  and oversampling on offer; its delay reported so Solaris compensates it.

Third request, 2026-12-21 (on round 2) — *"the UI is hard to watch, can you make it fixed size, color seperated for each,
and visual more easy to watch, so that user can immediately clock in what they want, and no unwanted space"*. Round 3 is
[`design-options-3.html`](design-options-3.html): three faces (Rack, Board, Perform).

- **REQ-aether-10** **One fixed size.** The face never grows, scrolls or leaves empty space; a module's controls open
  inside it.
- **REQ-aether-11** **A colour a module**, the same wherever the module appears, so it is found by colour first.
- **REQ-aether-12** **Read at a glance.** Each module shows a picture of what it does, drawn from its own values, and
  its main value in words; nothing moves unless the user moves it.

Fourth request, 2026-12-21 — *"try to fill the UI of each item, so that it don't have vacancy in the UI / currently text
is overlapped (the text send) fix that"*: REQ-aether-10 made exact — **a module's controls share its whole panel**,
whatever their number (and Harmony's eight voice places are always drawn, the free ones as "+ Add voice"); no label may
touch another.

Fifth request, 2026-12-21 — *"option A good but box will not work, every knob don't have to be same size, make big,
medium, small knob and slider for more diversity and use correctly, some important knob need to be bigger than other,
you decide"*. **The user chose face A, the Rack.** Round 4 is [`design-options-4.html`](design-options-4.html).

- **REQ-aether-13** **The face is the Rack**: the modules as one coloured row in chain order, the selected module's
  controls in the panel below.
- **REQ-aether-14** **Controls by importance and by kind**, no equal boxes: a module's one or two main controls are big
  knobs, the next medium, set-once ones small; an amount from nothing to all is a slider; a level is a fader (the EQ's
  gains, each module's Amount / Send at the right edge); a choice of a few is a row of buttons; an on/off is a switch.
  Which is which, per module: `LAY` in the page (the user: "you decide").

Open, on the page: which additions stay; a "Live" low-latency mode for singing through it; a fixed or a draggable order;
one device or a rack of small ones.
