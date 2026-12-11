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
| [step6](step6) | see git log | `ubraids-step6.wav`; `ubraids-step6-profile.wav` with the load display; [envelope.html](step6/envelope.html) (interactive), [overview.html](step6/overview.html) |
| [step7](step7) | see git log | `ubraids-step7.wav`; `ubraids-step7-profile.wav` with the load display; [envelope.html](step7/envelope.html) (interactive) |
| [step8](step8) | see git log | `ubraids-step8.wav`; `ubraids-step8-profile.wav` with the load display; [envelope.html](step8/envelope.html) (interactive, all `AMOD` modes) |
| [step9](step9) | see git log | `ubraids-step9.wav`; `ubraids-step9-profile.wav` with the load display; [envelope.html](step9/envelope.html) (interactive) |
| [step10](step10) | see git log | `ubraids-step10.wav`; `ubraids-step10-profile.wav` with the load display |
| [step11](step11) | see git log | `ubraids-step11.wav`; `ubraids-step11-profile.wav` with the load display |
| [step12](step12) | see git log | `ubraids-step12.wav`; `ubraids-step12-profile.wav` with the load display |
| [step13](step13) | see git log | `ubraids-step13.wav`; `ubraids-step13-profile.wav` with the load display |
| [step14](step14) | see git log | `ubraids-step14.wav`; `ubraids-step14-profile.wav` with the load display |
| [step15](step15) | see git log | `ubraids-step15.wav`; `ubraids-step15-profile.wav` with the load display |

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
Plots: [overview.html](step5/overview.html). Tested on hardware (with step4):
on a good trajectory, but step2 sounded better: louder, it drove the next VCA.

**step6:** why step2 was louder: its envelopes were long and nearly linear, so at
two notes a second the VCA averaged -0.1 to -7 dB and the filter envelope sat 6–8
octaves open; step4/5 averaged -2 to -16 dB and 0.4–6 octaves (darker and
quieter), and `ASYM` darkened it further by bending the filter envelope down by
its full amount. Now: the long states decay 2–3 times longer (`RING` 2 s, `BOW`
1.75 s, `PAD` 2.7 s; `STRIKE` 0.2 s, `DRUM` 0.35 s, `PLUCK` 0.7 s), which puts
the middle of FINE within about 1 dB of step2; `ASYM` bends the filter half as
much. New menu entries: `DRIV` (0–15, +1 to +18 dB into a soft clipper before
the filter), `SUB` (0–15, a sine one octave down after the filter) and `ZERO`
(long press with COARSE fully down and nothing in V/OCT: that position becomes an
exact C, saved with the calibration). With the filter on, each model's TIMBRE
and COLOR stay inside the range where its fundamental holds (within 12 dB of
its best, at least half the range; `braids/param_window.h`, generated by
`test_host/param_window_gen.cc`): no more highpass-like thinning on `SWRM`
(COLOR), `BUZZ`, the sync models, `HARM`, `ZBPF`/`ZHPF` and others at the top
of the COLOR path. The marquee is 50 characters at most. The menu's version
entry reads `LNX6`. Interactive envelope: [envelope.html](step6/envelope.html).
Not yet tested on hardware.

**step7:** `ASYM` redone as meant: the filter hears the envelope late, the VCA
not at all. At `ASYM` 15 the filter envelope runs 25 ms behind the VCA (1.7 ms
per step), is rounded in by a smoother with a fifth of that time constant, and is
bent into a gentle expansion (y - a/2 · y(1 - y)): you feel the pressure first,
then hear the wind. The VCA follows the envelope directly (no more bend or
raised floor). The oscillators' render tables moved from RAM to flash (736
bytes), which makes room for the delay line. The menu's version entry reads
`LNX7`. Interactive envelope with the lag: [envelope.html](step7/envelope.html).
Not yet tested on hardware.

**step8:** new menu entry `AMOD` (after `ASYM`) picks how the envelope reaches the
VCA and the filter; `ASYM` is the amount (0 passes it through unchanged in every
mode). `LAG` is step7's, `SPLT` step6's (kept by request), and seven new ones:
`WOBL` (3–9 Hz filter wobble with a little tremolo), `SLOW` (the filter follows
through a 0.1–0.8 s glide, drifting at 0.2 Hz), `FLUT` (20–80 Hz flutter on filter
and VCA), `FOLD` (the filter envelope folded up to 3.8 times: it opens and closes
again as the note decays), `STEP` (a staircase, 16 down to 2 steps, the VCA steps
rounded over a millisecond), `INVR` (the filter closes on the hit and opens as the
note dies) and `BALL` (the VCA chops at 2 Hz on the strike, faster as the note
decays, up to 34 Hz: a bouncing ball coming to rest). All in `braids/asym.h`,
checked by `test_host/morph_test` and matched sample for sample by the envelope
page. The marquee is 49 characters at most. The menu's version entry reads
`LNX8`. Interactive: [envelope.html](step8/envelope.html). Not yet tested on
hardware.

**step9:** `LAG` keeps the filter envelope's level. In step7/8 the smoother that
rounds the late envelope in also shaved the peak (`STRIKE` reached 56% at `ASYM`
14, 73% at 7) and the expansion curve pulled the whole decay down (72% of the
level on average). Now the smoother catches the peak (it rounds the rise and then
lands on the top) and the curve is a contrast curve that is level-neutral at the
middle: it lowers the quiet part a little and lifts the loud part, so the lag
still feels like pressure first, then the wind. Measured on `STRIKE` and `BOW` at `ASYM` 7
and 14, the filter keeps 97–100% of its peak and average level. The menu's version entry reads `LNX9`.
Interactive: [envelope.html](step9/envelope.html). Not yet tested on hardware.

**step10:** voice presets. Menu entries `LOAD` and `SAVE` (after `WAVE`), 99
slots holding every voice setting (all menu entries except calibration,
marquee and brightness), packed into 16 bytes each
(`braids/preset_pack.h`). `SAVE` stores the FM jack's CV with the preset
(none at 0 V); when that CV comes back and holds for 1 ms, the preset loads
(`P 12` on the display). `LOAD` auditions the presets as you turn; click
keeps, long press goes back. The presets live in their own flash pages below
the settings (0x801E400-0x801F000, one of them scratch for rewriting) and
survive firmware updates; the build now fails if the image would reach them
(106016 of 107520 bytes used). Checked on the host against a model of the
flash (`test_host/preset_flash_test.cc`, `test_host/preset_test.cc`). The
menu's version entry reads `LN10`. Not yet tested on hardware.

**step11:** menu order: `WAVE`, `FLT` (filter depth), `FM`, `COL`, `VCA`
(the envelope depths), `ASYM`, `JITR`, `AMOD`, `SAVE`, `LOAD`, then `META`,
`FILT`, `RESO`, `DRIV`, `PATH`, `SUB`, `BITS`, `RATE`, `TSRC`, `TDLY`,
`RANG`, `OCTV`, `QNTZ`, `ROOT`, `FLAT`, `SIGN`, `BRIG`, `CAL.`, `ZERO`,
the CV tester, the marquee and the version (`LN11`). Nothing else changed:
settings and presets carry over. Not yet tested on hardware.

**step12:** menu order again: `WAVE`, `FLT`, `RESO`, `FM`, `COL`, `VCA`, `DRIV`,
`SUB`, `ASYM`, `JITR`, `AMOD`, `SAVE`, `LOAD`, then `META`, `FILT`, `PATH`,
`BITS`, `RATE`, `TSRC`, `TDLY`, `RANG`, `OCTV`, `QNTZ`, `ROOT`, `FLAT`, `SIGN`,
`BRIG`, `CAL.`, `ZERO`, the CV tester, the marquee and the version (`LN12`).
Settings and presets carry over. Not yet tested on hardware.

**step13:** preset morph. New menu entry `MORF` (after `LOAD`): when the CV
recalls a preset, its amounts (`FLT`, `RESO`, `FM`, `COL`, `VCA`, `DRIV`,
`SUB`, `ASYM`, `JITR`) glide there in a straight line over 0.1-10 s (default
5 s, `OFF` = at once); the switches (`WAVE`, `FILT`, `AMOD`, ...) change at
once, and `LOAD` stays instant. A recall mid-glide starts from where the
sound is. To glide smoothly, the sound now reads these amounts in 1/256
steps: the resonance and drive tables are interpolated, and ASYM's formulas
take the finer amount (at whole steps they give exactly what they gave, the
test data is byte-identical). `MORF` is not stored in presets. LP24: the
filter's two saturating curves run without branches (same sound, within 70 dB
of the old output; all filter checks pass), and the audio buffer is six
blocks instead of four, so a heavy block (a strike, LP24 on a dense model)
has 1.25 ms instead of 0.75 ms to catch up. Flash: the menu, settings,
presets and drivers are built for size (-Os), about 1.7 KB more room. The
marquee is 48 characters at most. The menu's version entry reads `LN13`.
Not yet tested on hardware.

**step14:** 16 envelope slots. New menu entry `ENV` (after `SUB`): `MRPH` is
the FINE morph as before (the default, so nothing changes until you pick
another slot); `PNCH`, `STAK`, `CLAP`, `BNCE`, `GHST`, `BLOM`, `GATE`,
`BELL`, `HUMP`, `SWEL`, `STRS`, `VIBE`, `LOOP`, `RAND`, `GLTC` are shapes
made of segments (ideas from the Xaoc Devices Zadar: bounces, staircases,
ratchet-like claps, random and glitch shapes drawn anew at each strike; and
from the WMD Javelin: a hold at the top for punch, accents stacking up on fast
notes, looping), with FINE as their time scale (8 ms - 6 s). `AMOD`, `ASYM`
and `JITR` act on all of them; the display draws the chosen shape. `ENV` is
stored in presets and switches at once on recall. Checks:
`test_host/env_shapes_test.cc` (every shape at three T: starts silent, reaches
its peak, ends or loops without a jump, the display's preview matches the
sound exactly; `STAK` climbs and resets; `LOOP` keeps time). Block-rate
envelope code is built for size. The marquee is 47 characters at most. The
menu's version entry reads `LN14`. Not yet tested on hardware.

**step15:** `LOAD` loads only on a click: turning picks the slot without
changing the sound, a click loads it (`L OK`) and goes back to the menu, a
long press leaves without loading. `SAVE` as before: a click saves and goes
back to the menu, a long press leaves without saving. New: the manual,
[docs/index.html](../docs/index.html) and
[docs/MicroBraids-LNX.pdf](../docs/MicroBraids-LNX.pdf), every plot drawn
from the firmware's code (`node tools/plot_docs.js`). The menu's version
entry reads `LN15`. Settings and presets carry over. Not yet tested on
hardware.
