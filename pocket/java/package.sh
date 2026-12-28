#!/usr/bin/env bash
set -euo pipefail

kit=${1:?Choose the staged kit folder}
output=${2:?Choose an output folder}
tag=${3:?Choose the matching Windows Mobile runtime tag}
name='Navit Pocket Map Builder'
version=${tag#v}
version=${version%%-*}
platform_options=(--app-version "$version")
if [[ $(uname -s) == Darwin ]]; then
  major=${version%%.*}
  platform_options=(--app-version "$((major + 1)).${version#*.}"
    --mac-package-identifier ws.hunke.navitpocket.mapbuilder)
fi
classes="$output/classes"

bash pocket/check_runtime.sh "$kit/runtime"
test -f "$kit/navit-update.exe"
test -d "$kit/tools"
mkdir -p "$classes" "$kit/licenses"
cp pocket/map-rules-car.txt "$kit/"
cp COPYING COPYRIGHT GPL-2 LGPL-2 "$kit/licenses/"

if [[ -n ${GITHUB_SHA:-} ]]; then
  source="https://github.com/roge-rm/navit-pocket/archive/$GITHUB_SHA.tar.gz"
else
  source='https://github.com/roge-rm/navit-pocket'
fi
printf '%s\n' "$source" "https://github.com/roge-rm/navit-pocket/tree/$tag" \
    > "$kit/licenses/Navit-Pocket-source.txt"

sources=()
while IFS= read -r -d '' file; do
  sources+=("$file")
done < <(find pocket/java/src -name '*.java' -print0)
javac -encoding UTF-8 --release 21 -d "$classes" "${sources[@]}"
jar --create --file "$kit/map-builder.jar" -C "$classes" .

jpackage --type app-image --name "$name" --dest "$output" \
  --input "$kit" --main-jar map-builder.jar \
  --main-class ws.hunke.navitpocket.mapbuilder.MapBuilder \
  --vendor rmrf "${platform_options[@]}" \
  --add-modules java.desktop,java.net.http,java.xml,java.logging,jdk.crypto.ec,jdk.localedata \
  --java-options '-Dnavit.pocket.home=$APPDIR'
