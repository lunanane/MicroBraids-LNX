# MicroBraids-LNX

Custom firmware for the **uBraids / microBraids** (Magpie Modular, rev 2), an 8HP
build of Mutable Instruments Braids. It is based on the original Braids firmware
by Émilie Gillet ([pichenettes/eurorack](https://github.com/pichenettes/eurorack),
MIT licence) and runs on any hardware that runs stock Braids. No hardware
modifications are needed.

Firmware updates are in [firmware/](firmware). The manual, with plots of every
envelope, AMOD mode and filter: [docs/index.html](docs/index.html)
([PDF](docs/MicroBraids-LNX.pdf)).

## What is different from stock Braids

| Control | Stock Braids | MicroBraids-LNX |
|---|---|---|
| V/OCT + COARSE | pitch | pitch, **always snapped to semitones** |
| FINE | fine tune | **envelope**: with `ENV` on `MRPH` the morph strike → drum → pluck → ring → bow → swell → pad → breath → reverse; on the other slots the time scale, 8 ms – 6 s |
| TIMBRE knob + jack | timbre | **filter cutoff**, 20 Hz – 13 kHz (the small knob next to it is the jack's attenuverter, as before) |
| COLOR knob + jack | colour | a **timbre/colour path**, chosen with `PATH`, kept inside each model's bass-safe range (filter `OFF`: TIMBRE and COLOR as stock) |
| FM jack | pitch FM | **preset CV**: a saved preset loads when the CV comes back to where it was saved (`META` on: shape select, as stock); no longer moves the pitch |
| Menu `SAVE`, `LOAD` | – | voice presets, 99 slots, see below |
| Menu `MORF` | – | how long a preset recalled by CV glides in: `OFF`, 0.1–10 s (default 5 s) |
| Menu `ENV` | – | the envelope, 16 slots: `MRPH` (the FINE morph) and 15 shapes, see below |
| Menu `VCA` | envelope → VCA on/off | envelope → VCA **depth 0–15** |
| Menu `ASYM` | (was `DRFT`, VCO drift) | amount 0–15 of the `AMOD` mode (0: the envelope reaches VCA and filter unchanged) |
| Menu `AMOD` | – | how the envelope reaches VCA and filter: `LAG` (filter up to 25 ms late, rounded, on a contrast curve, full level kept: pressure first, then the wind), `SPLT` (VCA opens early and lingers, filter opens late and closes early), `WOBL` (3–9 Hz filter wobble), `SLOW` (0.1–0.8 s filter glide with a slow drift), `FLUT` (20–80 Hz flutter, a growl), `FOLD` (folded filter envelope), `STEP` (staircase, 16 to 2 steps), `INVR` (filter closes on the hit), `BALL` (VCA chops faster and faster, a bouncing ball) |
| Menu `JITR` | – | per-strike jitter 0–15: level, timing, punch, stick bounce |
| Menu `PATH` | – | COLOR's path through the oscillator's timbre × colour: `LINE` (timbre leads, colour follows), `MIRR` (colour leads), `SERP` (serpentine: colour rises while timbre sweeps up and down four times), `ANTI` (the other diagonal) |
| Menu `ATT`, `DEC` | attack, decay | removed (set by FINE) |
| Menu `FILT` | – | filter type: `LP12`, `LP24`, `BP12`, `HP12`, `OFF` |
| Menu `RESO` | – | filter resonance 0–15 (`LP24` self-oscillates at 15) |
| Menu `FLT` | (was `TIM`, envelope → timbre) | envelope → cutoff, up to +8 octaves (→ timbre when `FILT` is `OFF`) |
| Menu `DRIV` | – | drive 0–15 before the filter: +1 to +18 dB into a soft clipper (thicker, louder) |
| Menu `SUB` | – | sine one octave down, 0–15, mixed after the filter and before the VCA |
| Menu `ZERO` | – | long press with COARSE fully down and nothing in V/OCT: that position becomes an exact C |

The quantizer is never off: `QNTZ` at the first position snaps to semitones, the
other scales work as before, with a little more hysteresis so a noisy CV or a
nudged COARSE knob does not flip between notes. Saved calibration is kept.

**The filter** sits after the oscillator (and after `BITS`/`RATE`), before the
VCA. `LP12`/`BP12`/`HP12` are a 2-pole state-variable filter in the spirit of
an SEM: round, no self-oscillation, and the bass stays full at any resonance.
`LP24` is a 4-pole cascade with bass compensation and soft saturation, more
Jupiter than MS-20: it loses about 5 dB of bass at high resonance and
self-oscillates in tune at `RESO` 15. The cutoff follows the played note at
half rate around middle C. Response curves: `tools/plot_filter.py`, checks:
`test_host/filter_test.cc`.

**The envelope** (FINE) runs through nine states: a 0.2 s strike with a little
snap ("punch") at the start, a drum, a 0.7 s pluck, then rings, bowed and
swelling notes and pads that decay for 1.3–2.7 s, and a reverse swell.
Explore it (with jitter, ASYM, VCA depth and notes in a row) in
`firmware/step9/envelope.html`, made by `node tools/plot_envelope.js`. `JITR` makes each strike a little
different, like a hand on a drum: softer or harder, a little early or late, and
sometimes a stick bounce right after the hit.

**Envelope slots** (`ENV`): `MRPH` is the morph above. The other fifteen are
shapes made of segments, in the spirit of breakpoint envelope generators (the
Xaoc Devices Zadar's bounces, staircases, ratchets and random shapes) and of
the WMD Javelin's punchy hold and accent stacking. FINE sets their time scale
T, from 8 ms to 6 s, live, also during a note; a few parts keep fixed times
(a clap's spacing, a punch's hold), so each shape keeps its character at any
T. `AMOD`, `ASYM`, `VCA`, `FLT` and `JITR` (softer or harder, a little
shorter or longer) work on every slot, and the display draws the chosen shape.

| Slot | Shape |
|---|---|
| `MRPH` | the nine-state morph on FINE |
| `PNCH` | punch: instant attack, a 6 ms hold at the top, then an exponential decay over T |
| `STAK` | accent stack: like `PNCH`, but a hit that comes while the last one still sounds climbs a rung (55, 70, 85, 100%); after a rest it starts low again, so fast notes build up |
| `CLAP` | four hits 9 ms apart, then the tail |
| `BNCE` | a bouncing ball: each bounce lower and sooner, a little different at every strike |
| `GHST` | a hit and a ghost note at 38% three quarters of T later |
| `BLOM` | a hit that dips to a third, blooms back to 60%, then a long tail (2 T) |
| `GATE` | a gate T long with soft 3 ms / 20 ms edges: organ, held notes |
| `BELL` | a smooth bell curve, rise and fall T/2 each |
| `HUMP` | two swells, the second bigger ("wah-WAH"), then a release |
| `SWEL` | a rushing swell over T, cut off in 15 ms, like a reversed cymbal |
| `STRS` | a staircase down: six levels, each held T/6 |
| `VIBE` | a long decay (1.5 T) with a 5.5 Hz tremolo that deepens as the note fades |
| `LOOP` | attack and decay again and again, one cycle per T, until the next trigger: pulses, a slow LFO, or a buzz at short T |
| `RAND` | a new organic contour at every strike: three swells of random height and length, falling |
| `GLTC` | glitch: the gate cut into nine random slices (some repeated, a stutter), each on or off, trending down |

**The display** shows, for a moment, what you are turning: the envelope as a tiny
line plot (FINE), the cutoff in Hz (TIMBRE), or the note being played (V/OCT +
COARSE). Turning the encoder brings the model name back at once.

**Presets** hold every menu setting of a voice (not the calibration, the
marquee (47 characters at most) or the display brightness; the knobs are where they are). 99 slots,
kept through firmware updates.

- `SAVE`: click, turn to a slot (`S 12`; `S*12` is in use and will be
  replaced), click to save, long press to cancel. The CV on the FM jack at that
  moment is saved with it (`S CV`): when the CV comes back there, the preset
  loads. At 0 V (nothing patched) it is saved without a CV (`S OK`), to be
  dialled in with `LOAD` only. A CV belongs to one preset: saving another one
  at the same CV takes it over. While `SAVE` is open, the CV does not load
  anything, so you can set it up first.
- `LOAD`: click, turn to a saved preset (`L 12`; `L=12` is tied to a CV;
  turning does not change the sound), click to load it (`L OK`, back to the
  menu), long press to leave without loading.
- CV recall: the CV must stay still for 1 ms; it then loads the preset saved
  nearest to it (within 24 of the input's 4096 steps: about 60 mV if the jack
  spans ±5 V with the FM knob fully clockwise), and the
  display shows `P 12` for a moment. Noise or a held CV never reloads it, so
  you can tweak the loaded sound; it loads again when the CV leaves and comes
  back. Keep the FM knob where it was when you saved: it scales the CV. A
  preset loaded by CV is not saved as the power-on sound; one kept with
  `LOAD` is. With `META` on, the FM jack selects the shape and recall is off.
  `TDLY` delays the trigger, if a note should start after its preset loads.
- Morph (`MORF`): a preset recalled by CV glides in. Its amounts (`FLT`,
  `RESO`, `FM`, `COL`, `VCA`, `DRIV`, `SUB`, `ASYM`, `JITR`) move in a
  straight line from where the sound is to the preset over the `MORF` time;
  the switches (`WAVE`, `FILT`, `AMOD`, `PATH`, ...) change at once. A new
  recall mid-glide starts from where the sound is. `LOAD` is always instant.

## Installing (audio update)

1. Turn the FM knob fully clockwise (the updater listens on the FM jack).
2. Hold the encoder while powering on; the display shows `RDY`.
3. Patch your computer's audio out to the FM jack and play the `.wav` loud,
   with no effects or EQ.
4. When it finishes, press the encoder.

The `-profile` builds show the CPU load of the current model: pick a model,
leave the encoder alone for 1.5 s, and the display shows `L xx` (average percent
of the time available per audio block). `!xx` means the audio has dropped out
(a click) since the model was selected.

## Building

```
tools/ubraids_build.sh <name> [-DPROFILE_LOAD]
```

Needs `arm-none-eabi-gcc` (tested with 10.3-2021.10; set `TOOLCHAIN_PATH`) and
Node.js for the audio encoder (`tools/qpsk_encode.js`). Writes
`../microBraids-builds/ubraids-<name>.{bin,wav}`. Host checks for the envelope
and the quantizer: `test_host/morph_test.cc`; for the filter:
`test_host/filter_test.cc` (coefficient tables come from `tools/filter_tables.py`).
Overview plots: `node tools/plot_overview.js` after running both tests.

Only the `braids/` firmware is changed. This repository keeps just what the build
needs (`braids/`, plus the `stmlib` and `stm_audio_bootloader` submodules); the
other Mutable Instruments modules are in the original repository
([README.eurorack.md](README.eurorack.md)).

## Licence

Code: MIT, © Émilie Gillet (original Braids firmware) and the MicroBraids-LNX
changes. Mutable Instruments is a trademark of its owner; this project is not
affiliated with or supported by Mutable Instruments. Please do not ask Mutable
Instruments or Magpie Modular for support with this firmware.
