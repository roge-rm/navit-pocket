#!/bin/bash
set -eu
: "${WINEPREFIX:?Use the Wine prefix containing the Series 80 SDK}"
export WINEARCH=win32 EPOCROOT='\' WINEPATH='C:\epoc32\gcc\bin;C:\epoc32\tools;C:\epoc32\release\wins\udeb'
root=$(cd "$(dirname "$0")" && pwd)
out=$WINEPREFIX/drive_c/build
"$root/stage.sh" "$out"
cd "$out/s80"
run() { wine cmd /c "$*"; }
flags="-march=armv4t -mthumb-interwork -c -O2 -nostdinc -Wno-ctor-dtor-privacy -I. -I../zlib -I/epoc32/include -I/epoc32/include/libc -D__SYMBIAN32__ -D__GCC32__ -D__MARM__ -D__EPOC32__ -D__MARM_ARMI__ -D_UNICODE -D__SUPPORT_CPP_EXCEPTIONS__ -DNO_GZIP -DNO_ERRNO_H -fno-builtin"
if [[ ${PALM_BENCH:-0} == 1 ]]; then flags="$flags -DPALM_BENCH"; fi
run gcc $flags Navit.cpp ui.c icons.c gps.c engine.c ../zlib/inflate.c ../zlib/inffast.c ../zlib/inftrees.c ../zlib/adler32.c ../zlib/crc32.c
run "gcc -nostdinc -I/epoc32/include -D_UNICODE -x c -E Navit.rss -o Navit.rpp"
run 'rcomp -u -sNavit.rpp -oNavit.rsc'
wine cmd /c desk.bat
python3 desk.py
echo 'EXPORTS
NewApplication__Fv @ 1 NONAME' > Navit.def
l='\epoc32\release\armi\urel'
libs="$l\edll.lib Navit.o ui.o icons.o gps.o engine.o inflate.o inffast.o inftrees.o adler32.o crc32.o"
for i in edllstub egcc euser apparc cone eikcore efsrv fbscli bitgdi gdi ws32 esock btextnotifiers sdpagent sdpdatabase bluetooth hal; do libs="$libs $l\\$i.lib"; done
dll='dlltool -m arm_interwork --def Navit.def --dllname Navit[0e4e5054].app --output-exp Navit.exp'
ld='ld -s -e _E32Dll -u _E32Dll --dll Navit.exp'
cat > link.bat <<BAT
@echo off
$dll || exit /b 1
$ld --base-file Navit.bas -o temp.app $libs || exit /b 1
$dll --base-file Navit.bas || exit /b 1
$ld -Map Navit.map -o Navit.pe $libs || exit /b 1
petran Navit.pe Navit.app -nocall -uid1 0x10000079 -uid2 0x100039ce -uid3 0x0e4e5054 || exit /b 1
makesis Navit.pkg Navit.sis || exit /b 1
echo Complete
BAT
wine cmd /c link.bat
python3 "$root/verify.py"
