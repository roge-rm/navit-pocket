#!/usr/bin/env bash
set -euo pipefail

# Map Builder chooses the launcher when exporting an install.
kit=${1:?Choose the extracted runtime kit}
if [[ -d $kit/navit ]]; then
    test ! -e "$kit/runtime"
    test ! -e "$kit/navit/navit-sd.exe"
    test -s "$kit/navit/navit-core.exe"
    mv "$kit/navit/navit.exe" "$kit/navit/navit-sd.exe"
    mv "$kit/navit/navit-core.exe" "$kit/navit/navit.exe"
    mv "$kit/navit" "$kit/runtime"
fi
bash "$(dirname "$0")/check_runtime.sh" "$kit/runtime"
test -s "$kit/navit-update.exe"
