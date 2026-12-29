#!/bin/sh
set -eu
if [ "$#" -ne 2 ]; then
    echo "Usage: $0 runtime.zip output.exe" >&2
    exit 2
fi
work=$(mktemp -d "$(dirname "$2")/setup.XXXXXXXX")
trap 'rm -f "$work/today.dll" "$work/today.rc" "$work/today.res" "$work/setup.exe" "$work/icon.res"; rmdir "$work"' EXIT
toolchain=${MINGW32CE_PATH:-/opt/mingw32ce}
export PATH="$toolchain/bin:$PATH"
export LD_LIBRARY_PATH="$toolchain/compat${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
resources=upstream/navit/gui/win32/resources
arm-mingw32ce-windres -O coff -I "$resources" -i "$resources/pocket-icon.rc" -o "$work/icon.res"
arm-mingw32ce-gcc -std=gnu99 -Wall -static-libgcc -shared -Os -s -march=armv4 -D_WIN32_WCE=0x0501 \
    -DUNICODE -D_UNICODE -o "$work/today.dll" pocket/today.c pocket/today.def "$work/icon.res"
python3 -B pocket/normalise_today.py "$work/today.dll"
# CeGCC expects all resources for an executable in one directory.
cat "$resources/pocket-icon.rc" > "$work/today.rc"
printf '\n501 RCDATA "today.dll"\n' >> "$work/today.rc"
arm-mingw32ce-windres -O coff -I "$resources" -I "$work" -i "$work/today.rc" -o "$work/today.res"
arm-mingw32ce-gcc -std=gnu99 -Wall -static-libgcc -mwin32 -Wl,--subsystem,wince -Os -s -march=armv4 -D_WIN32_WCE=0x0501 \
    -DUNICODE -D_UNICODE -Iupstream/navit -Iupstream/navit/support/zlib -o "$work/setup.exe" \
    "$work/today.res" pocket/setup_wince.c pocket/setup_install.c upstream/navit/support/zlib/crc32.c -lceshell
python3 -B pocket/package_setup.py "$1" "$work/setup.exe" "$2"
