#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
export MINGW32CE_PATH="${MINGW32CE_PATH:-/opt/mingw32ce}"
export PATH="$MINGW32CE_PATH/bin:$PATH" LD_LIBRARY_PATH="$MINGW32CE_PATH/compat${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
dest=build/ce
resources=upstream/navit/gui/win32/resources
cmake -S upstream -B "$dest" -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
 -DTARGET_ARCH=arm-mingw32ce -DCMAKE_SYSTEM_NAME=WindowsCE \
 -DCMAKE_TOOLCHAIN_FILE="$PWD/upstream/Toolchain/mingw.cmake" -DXSLTS=windows,wince \
 -DCACHE_SIZE=2097152 -Dsvg2png_scaling:STRING=16,32 -Dsvg2png_scaling_nav:STRING=32 \
 -Dsvg2png_scaling_flag=16 -DSAMPLE_MAP=n -DCMAKE_BUILD_TYPE=Release
cmake --build "$dest" --target navit -j4
arm-mingw32ce-strip --strip-debug -o "$dest/navit.exe" "$dest/navit/navit.exe"
arm-mingw32ce-windres -O coff -I "$resources" -i "$resources/pocket-icon.rc" \
 -o "$dest/pocket-icon.res"
arm-mingw32ce-gcc -Os -s -march=armv4 -mwin32 -Wl,--subsystem,wince \
 -D_WIN32_WCE=0x0501 -DUNICODE -D_UNICODE -o "$dest/navit-sd.exe" pocket/sd_launch.c \
 "$dest/pocket-icon.res"
arm-mingw32ce-gcc -Os -s -march=armv4 -mwin32 -Wl,--subsystem,wince \
 -D_WIN32_WCE=0x0501 -DUNICODE -D_UNICODE -Iupstream/navit -Iupstream/navit/support/zlib -o "$dest/navit-update.exe" \
 pocket/map_update_wince.c upstream/navit/support/zlib/crc32.c "$dest/pocket-icon.res"
