#!/bin/bash
set -eu
src=$(cd "$(dirname "$0")" && pwd)
navit=$src/../../upstream/navit
sdk=${PALM_SDK:?Set PALM_SDK to the Palm OS 5 SDK}
mkdir -p "$1"
cd "$1"
z=$navit/support/zlib
arm-palmos-gcc -O2 -marm -mthumb-interwork -march=armv4t -fno-pic -fno-builtin -fno-strict-aliasing -DNO_GZIP -DNO_ERRNO_H \
    -I"$navit" -I"$z" -c "$src/map.c" "$z"/{inflate,inffast,inftrees,crc32,adler32}.c
arm-palmos-ld -Ttext=0 --emit-relocs -nostdlib -e entry -o map.elf map.o inflate.o inffast.o inftrees.o crc32.o adler32.o
arm-palmos-objcopy -O binary map.elf armc03e8.bin
python3 "$src/relocs.py"
flags=()
if [[ ${PALM_BENCH:-0} == 1 ]]; then flags+=(-DPALM_BENCH); fi
while read -r dir; do flags+=("-I$dir"); done < <(find "$sdk/include" -type d)
# Keep the latitude table out of the 32 KiB launcher code resource.
python3 - <<'TABLE'
import math, struct
with open("npYt03e8.bin", "wb") as out:
    for i in range(343):
        y = 6371000 * math.asinh(math.tan(math.radians(i / 4)))
        out.write(struct.pack(">i", round(y)))
TABLE
python3 "$src/art.py"
pilrc -q launcher.rcp
m68k-palmos-gcc -Os -Wall -Wno-unknown-pragmas "${flags[@]}" -L"$sdk/lib/m68k-palmos-coff" "$src/main.c" -o launcher
build-prc Navit.prc "Navit Pocket" rmrf launcher armc03e8.bin npRL03e8.bin npUI03e8.bin npYt03e8.bin tAIB03e8.bin tAIB03e9.bin tver0001.bin tAIN03e8.bin
