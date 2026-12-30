@echo off
gcc -nostdinc -I/epoc32/include -D_UNICODE -x c -E Desk.rss -o Desk.rpp || exit /b 1
rcomp -u -sDesk.rpp -oDesk.rsc || exit /b 1
bmconv /q Desk.mbm /c16icon48.bmp /1mask48.bmp /c16icon32.bmp /1mask32.bmp /c16icon16.bmp /1mask16.bmp || exit /b 1
uidcrc 0x101fb032 0 0x0e4e5054 Desk.uid || exit /b 1
