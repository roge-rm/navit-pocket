#!/bin/bash
set -eu
src=$(cd "$(dirname "$0")" && pwd)
navit=$src/../../upstream/navit
sdk=${PALM_SDK:?Set PALM_SDK to the Palm OS 5 SDK}
mkdir -p "$1"
cd "$1"
z=$navit/support/zlib
flags=()
if [[ ${PALM_BENCH:-0} == 1 ]]; then flags+=(-DPALM_BENCH); fi
arm-palmos-gcc -O2 -marm -mthumb-interwork -march=armv4t -fno-pic -fno-builtin -fno-strict-aliasing -DNO_GZIP -DNO_ERRNO_H "${flags[@]}" \
    -I"$navit" -I"$z" -c "$src/map.c" "$z"/{inflate,inffast,inftrees,crc32,adler32}.c
arm-palmos-ld -Ttext=0 --emit-relocs -nostdlib -e entry -o map.elf map.o inflate.o inffast.o inftrees.o crc32.o adler32.o
arm-palmos-objcopy -O binary map.elf armc03e8.bin
python3 "$src/relocs.py"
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
pack=(Navit.prc "Navit Pocket" rmrf)
parts=()
if [[ ${PALM_BENCH:-0} == 1 ]]; then
    printf 'application { "Navit Pocket" rmrf }\nmultiple code { "bench" }\n' > bench.def
    m68k-palmos-multigen bench.def
    m68k-palmos-gcc -c bench-sections.s
    parts=(bench-sections.o bench-sections.ld)
    pack=(-o Navit.prc bench.def)
fi
m68k-palmos-gcc -Os -Wall -Wno-unknown-pragmas "${flags[@]}" -L"$sdk/lib/m68k-palmos-coff" "$src/main.c" "${parts[@]}" -o launcher
build-prc "${pack[@]}" launcher armc03e8.bin npRL03e8.bin npUI03e8.bin npYt03e8.bin tAIB03e8.bin tAIB03e9.bin tver0001.bin tAIN03e8.bin
