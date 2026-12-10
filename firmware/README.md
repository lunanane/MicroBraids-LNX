# Firmware builds

Each folder is one version. Flash the `.wav` with the audio updater (see the main
README); the `.bin` is the same firmware for an ST-Link at `0x08004000`.

| Version | Source | Files |
|---|---|---|
| [step1](step1) | `fd52132` | `ubraids-step1.wav`; `ubraids-step1-profile.wav` adds the CPU load display (`L xx`) |
| [step2](step2) | see git log | `ubraids-step2.wav`; `ubraids-step2-profile.wav` with the load display |
| [step3](step3) | see git log | `ubraids-step3.wav`; `ubraids-step3-profile.wav` with the load display |
| [step4](step4) | see git log | `ubraids-step4.wav`; `ubraids-step4-profile.wav` with the load display |
| [step5](step5) | see git log | `ubraids-step5.wav`; `ubraids-step5-profile.wav` with the load display; [overview.html](step5/overview.html) |

**step1:** pitch always snapped to semitones; FINE = envelope morph
([shapes](step1/step1-envelope-morph.png)); menu `VCA` = depth 0–15, `ASYM` added,
`ATT`/`DEC`/`DRFT` removed. Not yet tested on hardware.

**step2:** filter. TIMBRE = cutoff, COLOR = timbre/colour path, menu `FILT`
(`LP12` `LP24` `BP12` `HP12` `OFF`), `RESO` 0–15, `FLT` = envelope → cutoff
([response curves](step2/step2-filter-response.png)). The menu's version entry
reads `LNX2`. Out-of-range settings are clipped instead of resetting everything,
so calibration survives. Not yet tested on hardware.

Note: the load display in `ubraids-step1-profile` never appears (every display
refresh reset its idle timer). Fixed in `ubraids-step2-profile`.

**step3:** the filter costs about half the CPU of step2 (crackle on heavy models such
as `SUB-`, `WTx4`, `WMAP`, `//x3`, `-_x3` came from the render running over budget).
FINE walks nine envelope states (`STRIKE` `DRUM` `PLUCK` `RING` `BOW` `SWELL` `PAD`
`BREATH` `REVERSE`), all inside step2's usable 20–60% range, with a membrane-like
punch at the percussive end. New menu entry `JITR` (0–15): per-strike variation of
level, timing, punch and a stick bounce, strongest just before the next state.
`ASYM` now pulls the VCA (opens early, lingers) and the filter envelope (opens
late, closes early) apart. The display briefly shows the envelope as a small line
plot when FINE moves, the cutoff in Hz when TIMBRE moves, and the note when it
changes. The `-profile` build shows the average load (`L xx`), with `!` instead of
`L` if the audio has dropped out. The menu's version entry reads `LNX3`.
Tested on hardware: the crackle is gone except on `-_x3`; the filter sounds good;
the envelope felt lush rather than snappy, and with decays of 0.7–3 s it hardly
closed between notes, so the `VCA` depth seemed to do nothing and the punch
(55% of the level) made the percussive states quieter.

**step4:** a snappier envelope: `STRIKE` 0.15 s, `DRUM` 0.25 s, `PLUCK` 0.4 s,
`RING` 0.8 s, attacks up to 0.75 s, everything over within about 1.3 s, so the
envelope closes between notes and `VCA` depth is audible again. The punch takes at
most a quarter of the level. `ASYM` bends the VCA half as much as the filter and
its floor is lower (-24 dB at most), so a high `ASYM` no longer holds the VCA
open. Jitter is stronger: half the `JITR` depth everywhere (a third before), all
of it just before the next state, default 6. The square oscillator has a fast
path when nothing syncs it (same output, fewer cycles), for `-_x3`. The menu's
version entry reads `LNX4`. Not yet tested on hardware.

**step5:** new menu entry `PATH` (after `RESO`) picks the COLOR knob's path through
the oscillator's timbre × colour plane when the filter is on: `LINE` (as before),
`MIRR` (colour leads, timbre follows), `SERP` (serpentine: colour rises steadily
while timbre sweeps up and down four times, within 10% of 64% of all combinations
against 28% for `LINE`) and `ANTI` (the other diagonal, from bright/plain to
dark/coloured). All four together come within 10% of 87%. The path byte takes
one more marquee character (52 at most). The menu's version entry reads `LNX5`.
Plots: [overview.html](step5/overview.html). Not yet tested on hardware.
