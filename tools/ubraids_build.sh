#!/bin/sh
# Build the uBraids firmware and its audio update file.
# Usage: tools/ubraids_build.sh <name> [extra -D flags...]
#   tools/ubraids_build.sh profile-load -DPROFILE_LOAD
# Output: ../microBraids-builds/ubraids-<name>.{bin,wav}, copied to the
# OneDrive library and to firmware/<version>/ in this repo (version = name
# without "-profile"), then committed and pushed to GitHub (remote lnx if it
# exists, else origin).
# The firmware source must be committed first, so every pushed .wav names the
# exact commit it was built from. NO_PUSH=1 skips the commit and push.
# Needs: arm-none-eabi-gcc 10.3 (TOOLCHAIN_PATH) and Node.js (tools/qpsk_encode.js,
# a port of stm_audio_bootloader/qpsk/encoder.py: same signal to +-1 LSB).
set -e
cd "$(dirname "$0")/.."
NAME=${1:?name}; shift
if [ -z "$NO_PUSH" ] && [ -n "$(git status --porcelain -- . ':!firmware')" ]; then
  echo "Uncommitted source changes: commit them first (or NO_PUSH=1)." >&2
  git status --short -- . ':!firmware' >&2
  exit 1
fi
TP=${TOOLCHAIN_PATH:-/c/Users/leavi/AppData/Local/Programs/gcc-arm-none-eabi/gcc-arm-none-eabi-10.3-2021.10/}
OUT=../microBraids-builds
mkdir -p "$OUT"
rm -rf build/braids
make -f braids/makefile TOOLCHAIN_PATH="$TP" PROJECT_CONFIGURATION="-Wno-error $*" -j8 > "$OUT/ubraids-$NAME.build.log" 2>&1 \
  || { tail -20 "$OUT/ubraids-$NAME.build.log"; exit 1; }
"$TP/bin/arm-none-eabi-objcopy" -O binary build/braids/braids.elf "$OUT/ubraids-$NAME.bin"
"$TP/bin/arm-none-eabi-size" build/braids/braids.elf
# The image starts at 0x8004000 and must end below the presets (0x801E400,
# see braids/preset.h): the linker script allows up to 0x8020000, where the
# presets and the settings would be overwritten by the update.
BIN_SIZE=$(wc -c < "$OUT/ubraids-$NAME.bin")
BIN_MAX=$((0x801E400 - 0x8004000))
echo "image $BIN_SIZE of $BIN_MAX bytes ($((BIN_MAX - BIN_SIZE)) free)"
if [ "$BIN_SIZE" -gt "$BIN_MAX" ]; then
  echo "Image too large: it would overwrite the presets." >&2
  exit 1
fi
node tools/qpsk_encode.js -s 48000 -b 12000 -c 6000 -p 256 \
  -o "$OUT/ubraids-$NAME.wav" "$OUT/ubraids-$NAME.bin"
ls -la "$OUT/ubraids-$NAME".*
# Copy the update file to the OneDrive eurorack library (skip if absent).
ONEDRIVE=${UBRAIDS_ONEDRIVE:-/d/OneDrive/CodeLibraries/eurorack/uBraids}
if [ -d "$ONEDRIVE" ]; then
  cp "$OUT/ubraids-$NAME.wav" "$ONEDRIVE/" && echo "copied to $ONEDRIVE"
fi

# Commit the update files into firmware/<version>/ and push.
if [ -z "$NO_PUSH" ]; then
  VERSION=${NAME%-profile}
  mkdir -p "firmware/$VERSION"
  cp "$OUT/ubraids-$NAME.wav" "$OUT/ubraids-$NAME.bin" "firmware/$VERSION/"
  SOURCE=$(git rev-parse --short HEAD)
  git add "firmware/$VERSION/ubraids-$NAME.wav" "firmware/$VERSION/ubraids-$NAME.bin"
  if git diff --cached --quiet; then
    echo "firmware/$VERSION/ubraids-$NAME: unchanged, nothing to push"
  else
    git commit -q -m "firmware/$VERSION: ubraids-$NAME built from $SOURCE"
    REMOTE=lnx
    git remote get-url lnx > /dev/null 2>&1 || REMOTE=origin
    git push -q "$REMOTE" HEAD:main
    echo "pushed firmware/$VERSION/ubraids-$NAME.{wav,bin} (source $SOURCE)"
  fi
fi
