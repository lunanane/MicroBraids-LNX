# Firmware builds

Each folder is one version. Flash the `.wav` with the audio updater (see the main
README); the `.bin` is the same firmware for an ST-Link at `0x08004000`.

| Version | Source | Files |
|---|---|---|
| [step1](step1) | `fd52132` | `ubraids-step1.wav`; `ubraids-step1-profile.wav` adds the CPU load display (`L xx`) |
| [step2](step2) | see git log | `ubraids-step2.wav`; `ubraids-step2-profile.wav` with the load display |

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
