#!/bin/bash
# Prepare the Series 80 sources on the same drive as the SDK.
set -eu
src=$(cd "$(dirname "$0")" && pwd)
navit=$src/../../upstream/navit
out=$1
test -n "$out"
mkdir -p "$out"/{s80,palm,zlib}
cp "$src"/{*.cpp,*.c,*.h,Navit.mmp,Navit.rss,Navit.pkg,bld.inf} "$out/s80/"
cp "$src"/../palm/{*.inc,map.c,receiver.h,probe.h,bench.h} "$out/palm/"
cp "$navit"/{item_def,attr_def,pocket_search}.h "$out/s80/"
cp "$navit"/support/zlib/{*.h,inflate.c,inffast.c,inftrees.c,crc32.c,adler32.c} "$out/zlib/"
python3 "$src/icons.py" > "$out/s80/icons.inc"
python3 "$src/north.py" > "$out/s80/north.inc"
for size in 16 32 48; do
    icon="$navit/gui/win32/resources/navit-pocket.ico"
    convert "$icon" -delete 0,1 -resize "${size}x${size}" -alpha off "BMP3:$out/s80/icon$size.bmp"
    convert "$icon" -delete 0,1 -resize "${size}x${size}" -alpha extract -threshold 50% -negate "BMP3:$out/s80/mask$size.bmp"
done
cp "$src"/{Desk.rss,desk.py} "$out/s80/"
cp "$src/desk.bat" "$out/s80/"
