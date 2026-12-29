#!/usr/bin/env bash
set -euo pipefail

kit=${1:?Choose the destination kit}
build=${2:?Choose the native build folder}
mkdir -p "$kit/tools" "$kit/licenses" "$kit/sources"
kit=$(cd "$kit" && pwd)
tools="$kit/tools"
sources="$kit/sources"

cmake_args=()
if [[ $(uname -s) == Darwin ]]; then
  protobuf=$(brew --prefix protobuf-c)
  cmake_args+=(-Dvehicle/iphone=OFF -Dgraphics/cocoa=OFF -Dspeech/iphone=OFF -DBUILD_BUNDLE=OFF
    "-DCMAKE_PREFIX_PATH=$(brew --prefix glib);$protobuf"
    "-DPROTOBUF_C_INCLUDE_DIR=$protobuf/include"
    "-DPROTOBUF_C_PROTOC_EXECUTABLE=$(brew --prefix protobuf)/bin/protoc"
    "-DCMAKE_EXE_LINKER_FLAGS=-L$(brew --prefix glib)/lib -L$(brew --prefix gettext)/lib -Wl,-headerpad_max_install_names")
  export PATH="$protobuf/bin:$PATH"
else
  cmake_args+=("-DPROTOBUF_C_PROTOC_EXECUTABLE=$(command -v protoc)")
fi

cmake -S upstream -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DSAMPLE_MAP=OFF -DBUILD_MAPTOOL=ON \
  -DUSE_PLUGINS=OFF -Dgraphics/svg_debug=OFF -Dgraphics/opengl=OFF -Dgui/internal=OFF \
  -Dosd/core=OFF -Dspeech/cmdline=OFF -Dvehicle/file=OFF "${cmake_args[@]}"
cmake --build "$build" --target maptool --parallel 4 -- -k 0

cp "$build/navit/maptool/maptool" "$tools/"
cp -L "$(command -v mformat)" "$(command -v mcopy)" "$tools/"

if [[ $(uname -s) == Linux ]]; then
  packages="$kit/licenses/Ubuntu-packages.txt"
  dpkg-query -W -f='${Package} ${Version} (source: ${source:Package} ${source:Version})\n' mtools > "$packages"
  cp /usr/share/doc/mtools/copyright "$kit/licenses/Ubuntu-mtools.txt"
  for executable in "$tools/maptool" "$tools/mformat" "$tools/mcopy"; do
    dependencies=$(ldd "$executable")
    if [[ $dependencies == *'not found'* ]]; then
      printf '%s\n' "$dependencies" >&2
      exit 1
    fi
    while read -r soname path; do
      case "$soname" in
        libc.so.*|libm.so.*|libpthread.so.*|libdl.so.*|libresolv.so.*|librt.so.*) continue ;;
      esac
      [[ ! -e "$tools/$soname" ]] || continue
      cp -L "$path" "$tools/$soname"
      if [[ $path == /usr/* ]]; then
        alias_path=${path#/usr}
      else
        alias_path="/usr$path"
      fi
      owner=$(dpkg-query -S "$path" 2>/dev/null || dpkg-query -S "$alias_path")
      owner=${owner%%: /*}
      dpkg-query -W -f='${Package} ${Version} (source: ${source:Package} ${source:Version})\n' "$owner" >> "$packages"
      cp "/usr/share/doc/${owner%%:*}/copyright" "$kit/licenses/Ubuntu-${owner%%:*}.txt"
    done < <(awk '$2 == "=>" && $3 ~ /^\// {print $1, $3}' <<< "$dependencies")
  done
  for file in "$tools"/*; do
    chmod u+w "$file"
    patchelf --set-rpath '$ORIGIN' "$file"
  done
  version=$(dpkg-query -W -f='${source:Version}' mtools)
  (cd "$sources" && apt-get source --download-only "mtools=$version")
  exit
fi

prefix=$(brew --prefix)
formulae="$kit/licenses/Homebrew-packages.txt"
queue=("$tools/maptool" "$tools/mformat" "$tools/mcopy")
for ((i=0; i<${#queue[@]}; i++)); do
  file=${queue[i]}
  chmod u+w "$file"
  while IFS= read -r load_name; do
    case "$load_name" in
      /usr/lib/*|/System/*) continue ;;
      "$prefix"/*) dep=$(realpath "$load_name") ;;
      @rpath/*|@loader_path/*) dep=$(realpath "$prefix/lib/${load_name##*/}") ;;
      *) printf 'Unexpected Mach-O dependency: %s\n' "$load_name" >&2; exit 1 ;;
    esac
    if [[ ! -f "$dep" || $dep != "$prefix"/Cellar/* ]]; then
      printf 'Cannot find the Homebrew library for %s\n' "$load_name" >&2
      exit 1
    fi
    name=${load_name##*/}
    if [[ ! -e "$tools/$name" ]]; then
      cp -L "$dep" "$tools/$name"
      queue+=("$tools/$name")
    fi
    if [[ $file == "$tools/$name" ]]; then
      install_name_tool -id "@loader_path/$name" "$file"
    else
      install_name_tool -change "$load_name" "@loader_path/$name" "$file"
    fi
    relative=${dep#"$prefix"/}
    relative=${relative#*/}
    printf '%s\n' "${relative%%/*}" >> "$formulae"
  done < <(otool -L "$file" | awk 'NR > 1 {print $1}')
  codesign --force --sign - "$file"
done
printf 'mtools\n' >> "$formulae"
while IFS= read -r formula; do
  brew list --versions "$formula"
  location=$(brew --prefix "$formula")
  mkdir -p "$kit/licenses/Homebrew-$formula"
  find -L "$location" -maxdepth 1 -type f \( -iname 'copying*' -o -iname 'licen[cs]e*' -o -name 'INSTALL_RECEIPT.json' \) \
    -exec cp -L {} "$kit/licenses/Homebrew-$formula/" \;
  brew info --json=v2 "$formula" > "$kit/licenses/Homebrew-$formula/formula.json"
done < <(sort -u "$formulae") > "$kit/licenses/Homebrew-versions.txt"
brew fetch --build-from-source mtools
cp "$(brew --cache --build-from-source mtools)" "$sources/"
