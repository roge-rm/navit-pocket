#!/usr/bin/env bash
set -euo pipefail

tag=${1:?Choose a release tag}
output=${2:?Choose a new download folder}
if [[ ! $tag =~ ^v([0-9]+)\.([0-9]+)\.([0-9]+)(-[A-Za-z0-9.-]+)?$ ]]; then
  echo 'Enter a release tag such as v0.6.0' >&2
  exit 1
fi
grep -Fqx "set(NAVIT_VERSION_MAJOR \"${BASH_REMATCH[1]}\")" upstream/CMakeLists.txt
grep -Fqx "set(NAVIT_VERSION_MINOR \"${BASH_REMATCH[2]}\")" upstream/CMakeLists.txt
grep -Fqx "set(NAVIT_VERSION_PATCH \"${BASH_REMATCH[3]}\")" upstream/CMakeLists.txt
grep -Fqx "set(NAVIT_VERSION_PRERELEASE \"${BASH_REMATCH[4]:-}\")" upstream/CMakeLists.txt
version=${tag#v}
archive="navit-pocket-$version-runtime.zip"
mkdir -p "$(dirname "$output")"
mkdir "$output"
cd "$output"
gh release download "$tag" --repo "${GITHUB_REPOSITORY:-roge-rm/navit-pocket}" \
  --pattern "$archive" --pattern SHA256SUMS
expected=$(awk -v name="$archive" '$2 == name {print $1}' SHA256SUMS)
actual=$(openssl dgst -sha256 -r "$archive" | awk '{print $1}')
if [[ ! $expected =~ ^[0-9a-f]{64}$ || $actual != "$expected" ]]; then
  echo 'Runtime archive checksum mismatch' >&2
  exit 1
fi
mkdir kit
cd kit
jar --extract --file "../$archive"
