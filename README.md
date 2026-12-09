# MicroBraids-LNX

Custom firmware for the **uBraids / microBraids** (Magpie Modular, rev 2), an 8HP
build of Mutable Instruments Braids. It is based on the original Braids firmware
by Émilie Gillet ([pichenettes/eurorack](https://github.com/pichenettes/eurorack),
MIT licence) and runs on any hardware that runs stock Braids. No hardware
modifications are needed.

Firmware updates are in [Releases](../../releases).

## What is different from stock Braids

| Control | Stock Braids | MicroBraids-LNX |
|---|---|---|
| V/OCT + COARSE | pitch | pitch, **always snapped to semitones** |
| FINE | fine tune | **envelope morph**: click → ringing pluck → pad → reverse swell |
| FM jack | pitch FM | preset CV input (planned); no longer moves the pitch |
| Menu `VCA` | envelope → VCA on/off | envelope → VCA **depth 0–15** |
| Menu `ASYM` | (was `DRFT`, VCO drift) | envelope asymmetry on the VCA: floor offset + curve bend |
| Menu `ATT`, `DEC` | attack, decay | removed (set by FINE) |

The quantizer is never off: `QNTZ` at the first position snaps to semitones, the
other scales work as before, with a little more hysteresis so a noisy CV or a
nudged COARSE knob does not flip between notes. Saved calibration is kept.

Planned: filter (cutoff on TIMBRE, resonance and type in the menu, separate
envelope depth), a combined timbre/colour path on COLOR, and up to 127 presets
recalled by the CV on the FM jack.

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
and the quantizer: `test_host/morph_test.cc`.

Only the `braids/` firmware is changed; the rest of the original repository is
kept as it was ([README.eurorack.md](README.eurorack.md)).

## Licence

Code: MIT, © Émilie Gillet (original Braids firmware) and the MicroBraids-LNX
changes. Mutable Instruments is a trademark of its owner; this project is not
affiliated with or supported by Mutable Instruments. Please do not ask Mutable
Instruments or Magpie Modular for support with this firmware.
