#!/usr/bin/env bash
set -euo pipefail

kit=build/windows-kit
bash pocket/check_runtime.sh "$kit/runtime"
test -f "$kit/navit-update.exe"
bash pocket/stage_windows_tools.sh "$kit" build/windows-maptool
mkdir -p "$kit/pocket"
cp pocket/{build_map,install_export,map_builder,map_profiles,map_sources,map_update,sd_image}.py "$kit/pocket/"
cp pocket/map-rules-car.txt "$kit/pocket/"
cp {COPYING,COPYRIGHT,GPL-2,LGPL-2} "$kit/licenses/"
cp pocket/start_map_builder.cmd "$kit/Start Map Builder.cmd"

cat > "$kit/README.txt" <<'TEXT'
Navit Pocket Map Builder for Windows x64

Install a full Windows Python 3.10 or later with Tcl/Tk and the Python launcher.
Extract the whole archive to a folder on your PC and open Start Map Builder.cmd.
Choose or download a map, then export the Windows Mobile install from the builder.

Save image files on an NTFS volume. Use an image writer to put the image on a
spare SD card. Copyable folders can be transferred to an existing card.

The Windows Mobile runtime and updater are supplied with the kit. See the
project README for installation and update instructions.

Navit Pocket source and licence information:
https://github.com/roge-rm/navit-pocket

MSYS2 package versions and licences are in the licenses folder. The mtools
source package is in sources. The MSYS2 package sources are available at:
https://repo.msys2.org/mingw/sources/
TEXT

revision="${GITHUB_SHA:-$(git rev-parse HEAD)}"
printf '\nWindows Map Builder source for this build:\nhttps://github.com/roge-rm/navit-pocket/archive/%s.tar.gz\n' \
  "$revision" >> "$kit/README.txt"
printf 'Windows Mobile runtime source:\nhttps://github.com/roge-rm/navit-pocket/tree/%s\n' \
  "$RUNTIME_TAG" >> "$kit/README.txt"
