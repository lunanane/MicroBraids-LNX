# Firmware builds

Each folder is one version. Flash the `.wav` with the audio updater (see the main
README); the `.bin` is the same firmware for an ST-Link at `0x08004000`.

| Version | Source | Files |
|---|---|---|
| [step1](step1) | `fd52132` | `ubraids-step1.wav`; `ubraids-step1-profile.wav` adds the CPU load display (`L xx`) |

**step1:** pitch always snapped to semitones; FINE = envelope morph
([shapes](step1/step1-envelope-morph.png)); menu `VCA` = depth 0–15, `ASYM` added,
`ATT`/`DEC`/`DRFT` removed. Not yet tested on hardware.
