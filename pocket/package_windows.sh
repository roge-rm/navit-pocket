#!/usr/bin/env bash
set -euo pipefail

kit=build/windows-kit
tools="$kit/tools"
test -f "$kit/runtime/navit.exe"
test -f "$kit/navit-update.exe"
cmake -S . -B build/windows-maptool -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DSAMPLE_MAP=OFF -DBUILD_MAPTOOL=ON \
  -DUSE_PLUGINS=OFF -Dgraphics/svg_debug=OFF -Dgraphics/win32=OFF \
  -Dgui/internal=OFF -Dosd/core=OFF -Dbinding/win32=OFF -Dspeech/cmdline=OFF \
  -Dvehicle/file=OFF -DPROTOBUF_C_PROTOC_EXECUTABLE="$(cygpath -m /ucrt64/bin/protoc.exe)"
cmake --build build/windows-maptool --target maptool --parallel 4 -- -k 0

mkdir -p "$tools" "$kit/pocket" "$kit/licenses"
cp build/windows-maptool/navit/maptool/maptool.exe "$tools/"
cp -L /ucrt64/bin/{mformat,mcopy}.exe "$tools/"
cp pocket/{build_map,install_export,map_builder,map_profiles,map_sources,map_update,sd_image}.py "$kit/pocket/"
cp pocket/map-rules-car.txt "$kit/pocket/"
cp {COPYING,COPYRIGHT,GPL-2,LGPL-2} "$kit/licenses/"
cp pocket/start_map_builder.cmd "$kit/Start Map Builder.cmd"

owners=(mingw-w64-ucrt-x86_64-mtools)
queue=("$tools/maptool.exe" "$tools/mformat.exe" "$tools/mcopy.exe")
for ((i=0; i<${#queue[@]}; i++)); do
  while IFS= read -r name; do
    source="/ucrt64/bin/$name"
    if [[ -f "$source" && ! -e "$tools/$name" ]]; then
      cp -L "$source" "$tools/"
      owners+=("$(pacman -Qoq "$source")")
      queue+=("$tools/$name")
    fi
  done < <(objdump -p "${queue[i]}" | awk '/DLL Name:/ {print $3}' | tr -d '\r')
done

printf '%s\n' "${owners[@]}" | sort -u | while IFS= read -r owner; do
  pacman -Q "$owner"
  while IFS= read -r path; do
    dest="$kit/licenses/$owner/${path#*/share/licenses/}"
    mkdir -p "$(dirname "$dest")"
    cp "$path" "$dest"
  done < <(pacman -Qlq "$owner" | awk '/\/share\/licenses\// && !/\/$/')
done > "$kit/licenses/MSYS2-packages.txt"

mtools_version=$(pacman -Q mingw-w64-ucrt-x86_64-mtools | cut -d ' ' -f 2)
mtools_source="mingw-w64-mtools-${mtools_version#*:}.src.tar.zst"
mkdir -p "$kit/sources"
curl --fail --silent --show-error --location   "https://mirror.msys2.org/mingw/sources/$mtools_source" -o "$kit/sources/$mtools_source"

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
