#!/usr/bin/env bash
# Runs a bundled engine's executable on every deck in a folder, the way Workbench does: in the
# deck's folder, with short relative file names (nec2c takes at most 75 characters), with the
# engine's own arguments (run_engine in packaging/engines/<engine>/engine).
# Usage: run-decks.sh <engine> <executable> <deck-directory> <output-directory>
set -euo pipefail
# shellcheck source=nec2c/engine
. "$(cd "$(dirname "$0")/$1" && pwd)/engine"
program=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
out=$(mkdir -p "$4" && cd "$4" && pwd)
cd "$3"
count=0
for deck in *.nec; do
    name=${deck%.nec}
    run_engine "$program" "$deck" "$name.out" > /dev/null
    mv "$name.out" "$out/"
    count=$((count + 1))
done
if [ "$count" -eq 0 ]; then
    echo "run-decks.sh: no decks in $3" >&2
    exit 1
fi
echo "$count decks run with $("$program" -v)"
