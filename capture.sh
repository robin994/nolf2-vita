#!/bin/sh
set -eu
# Pass the psp2-tooling checkout, active DECI4P session directory and new output directory.
[ "$#" -eq 3 ] || exit 2
[ -S "$2/deci4p.sock" ] && [ -f "$2/deci4p.log" ] || exit 3
profile="$(dirname "$0")/build/profile"
(cd "$profile" && shasum -a 256 -c SHA256SUMS)
mkdir "$3"
cp "$profile/probe" "$profile/SHA256SUMS" "$3/"
exec python3 "$1/profile/vita_prof.py" --socket "$2/deci4p.sock" \
    --deci-log "$2/deci4p.log" --elf "$3/probe" --seconds 30 --out "$3/cpu"
