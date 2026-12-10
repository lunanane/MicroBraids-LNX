# MicroBraids-LNX

Custom firmware for the **uBraids / microBraids** (Magpie Modular, rev 2), an 8HP
build of Mutable Instruments Braids. It is based on the original Braids firmware
by Émilie Gillet ([pichenettes/eurorack](https://github.com/pichenettes/eurorack),
MIT licence) and runs on any hardware that runs stock Braids. No hardware
modifications are needed.

Firmware updates are in [firmware/](firmware).

## What is different from stock Braids

| Control | Stock Braids | MicroBraids-LNX |
|---|---|---|
| V/OCT + COARSE | pitch | pitch, **always snapped to semitones** |
| FINE | fine tune | **envelope morph**: click → ringing pluck → pad → reverse swell |
| TIMBRE knob + jack | timbre | **filter cutoff**, 20 Hz – 13 kHz (the small knob next to it is the jack's attenuverter, as before) |
| COLOR knob + jack | colour | one **timbre/colour path**: timbre leads, colour follows (filter `OFF`: TIMBRE and COLOR as stock) |
| FM jack | pitch FM | preset CV input (planned); no longer moves the pitch |
| Menu `VCA` | envelope → VCA on/off | envelope → VCA **depth 0–15** |
| Menu `ASYM` | (was `DRFT`, VCO drift) | envelope asymmetry on the VCA: floor offset + curve bend |
| Menu `ATT`, `DEC` | attack, decay | removed (set by FINE) |
| Menu `FILT` | – | filter type: `LP12`, `LP24`, `BP12`, `HP12`, `OFF` |
| Menu `RESO` | – | filter resonance 0–15 (`LP24` self-oscillates at 15) |
| Menu `FLT` | (was `TIM`, envelope → timbre) | envelope → cutoff, up to +8 octaves (→ timbre when `FILT` is `OFF`) |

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

Planned: up to 127 presets recalled by the CV on the FM jack.

## Installing (audio update)

1. Turn the FM knob fully clockwise (the updater listens on the FM jack).
2. Hold the encoder while powering on; the display shows `RDY`.
3. Patch your computer's audio out to the FM jack and play the `.wav` loud,
   with no effects or EQ.
4. When it finishes, press the encoder.

The `-profile` builds show the CPU load of the current model: pick a model,
leave the encoder alone for 1.5 s, and the display shows `L xx` (percent of the
time available per audio block).

## Building

```
tools/ubraids_build.sh <name> [-DPROFILE_LOAD]
```

Needs `arm-none-eabi-gcc` (tested with 10.3-2021.10; set `TOOLCHAIN_PATH`) and
Python 2.7 with numpy for the audio encoder. Writes
`../microBraids-builds/ubraids-<name>.{bin,wav}`. Host checks for the envelope
and the quantizer: `test_host/morph_test.cc`; for the filter:
`test_host/filter_test.cc` (coefficient tables come from `tools/filter_tables.py`).

Only the `braids/` firmware is changed. This repository keeps just what the build
needs (`braids/`, plus the `stmlib` and `stm_audio_bootloader` submodules); the
other Mutable Instruments modules are in the original repository
([README.eurorack.md](README.eurorack.md)).

## Licence

Code: MIT, © Émilie Gillet (original Braids firmware) and the MicroBraids-LNX
changes. Mutable Instruments is a trademark of its owner; this project is not
affiliated with or supported by Mutable Instruments. Please do not ask Mutable
Instruments or Magpie Modular for support with this firmware.
