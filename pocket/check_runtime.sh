#!/usr/bin/env bash
set -eu

runtime=${1:?Choose the Windows Mobile runtime folder}
for file in navit.exe navit-sd.exe navit.xml locale/fr/LC_MESSAGES/navit.mo \
    espeak-data/{voices/en,voices/fr,en_dict,fr_dict,phondata,phonindex,phontab}; do
    if [[ ! -s "$runtime/$file" ]]; then
        echo "Missing runtime file $file" >&2
        exit 1
    fi
done
