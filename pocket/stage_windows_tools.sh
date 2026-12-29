#!/usr/bin/env bash
set -euo pipefail

kit=${1:?Choose the destination kit}
build=${2:?Choose the native build folder}
tools="$kit/tools"
cmake -S upstream -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DSAMPLE_MAP=OFF -DBUILD_MAPTOOL=ON \
  -DUSE_PLUGINS=OFF -Dgraphics/svg_debug=OFF -Dgraphics/win32=OFF \
  -Dgui/internal=OFF -Dosd/core=OFF -Dbinding/win32=OFF -Dspeech/cmdline=OFF \
  -Dvehicle/file=OFF -DPROTOBUF_C_PROTOC_EXECUTABLE="$(cygpath -m /ucrt64/bin/protoc.exe)"
cmake --build "$build" --target maptool --parallel 4 -- -k 0

mkdir -p "$tools" "$kit/licenses"
cp "$build/navit/maptool/maptool.exe" "$tools/"
cp -L /ucrt64/bin/{mformat,mcopy}.exe "$tools/"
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
