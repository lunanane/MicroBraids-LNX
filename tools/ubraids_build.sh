#!/bin/sh
# Build the uBraids firmware and its audio update file.
# Usage: tools/ubraids_build.sh <name> [extra -D flags...]
#   tools/ubraids_build.sh profile-load -DPROFILE_LOAD
# Output: ../microBraids-builds/ubraids-<name>.{bin,wav}
# Needs: arm-none-eabi-gcc 10.3 (TOOLCHAIN_PATH), Python 2.7 with numpy (py -2.7).
set -e
cd "$(dirname "$0")/.."
NAME=${1:?name}; shift
TP=${TOOLCHAIN_PATH:-/c/Users/leavi/AppData/Local/Programs/gcc-arm-none-eabi/gcc-arm-none-eabi-10.3-2021.10/}
OUT=../microBraids-builds
mkdir -p "$OUT"
rm -rf build/braids
make -f braids/makefile TOOLCHAIN_PATH="$TP" PROJECT_CONFIGURATION="-Wno-error $*" -j8 > "$OUT/ubraids-$NAME.build.log" 2>&1 \
  || { tail -20 "$OUT/ubraids-$NAME.build.log"; exit 1; }
"$TP/bin/arm-none-eabi-objcopy" -O binary build/braids/braids.elf "$OUT/ubraids-$NAME.bin"
"$TP/bin/arm-none-eabi-size" build/braids/braids.elf
PYTHONPATH=. py -2.7 stm_audio_bootloader/qpsk/encoder.py -s 48000 -b 12000 -c 6000 -p 256 \
  -o "$OUT/ubraids-$NAME.wav" "$OUT/ubraids-$NAME.bin"
ls -la "$OUT/ubraids-$NAME".*
# Copy the update file to the OneDrive eurorack library (skip if absent).
ONEDRIVE=${UBRAIDS_ONEDRIVE:-/d/OneDrive/CodeLibraries/eurorack/uBraids}
if [ -d "$ONEDRIVE" ]; then
  cp "$OUT/ubraids-$NAME.wav" "$ONEDRIVE/" && echo "copied to $ONEDRIVE"
fi
