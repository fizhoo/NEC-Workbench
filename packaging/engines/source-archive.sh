#!/usr/bin/env bash
# Packs a bundled engine's corresponding source: the pinned upstream commit, and the
# packaging/engines scripts and the engine's folder (pin, recipe and, for nec2c, the Windows
# compat headers) it was built with.
# Usage: source-archive.sh <engine> <output-directory> <source-directory>
set -euo pipefail
engine=$1
engines=$(cd "$(dirname "$0")" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
release=
# shellcheck source=nec2c/engine
. "$engines/$engine/engine"
name=$executable-$version${release:+-$release}-${commit:0:7}-source
work=$(mktemp -d)
git -C "$3" archive --format=tar --prefix="$name/$engine/" "$commit" | tar -x -C "$work"
mkdir -p "$work/$name/packaging/engines"
cp "$engines"/*.sh "$work/$name/packaging/engines/"
cp -R "$engines/$engine" "$work/$name/packaging/engines/$engine"
cp "$engines/../../THIRD_PARTY_LICENSES.txt" "$work/$name/"
title_line="Building $title $version${release:+ $release} (commit $commit) from this archive"
cat > "$work/$name/BUILDING.txt" <<BUILDING
$title_line
$(printf '%*s' "${#title_line}" '' | tr ' ' '=')

$engine/$(printf '%*s' $((25 - ${#engine})) '')the upstream source at the pinned commit
packaging/engines/        the build scripts and settings the NEC Workbench packages were
                          built with ($engine/ holds the pin and the build recipe)

No network access is needed. From this folder:

  Linux (gcc, with make for OpenNEC):
    packaging/engines/build.sh $engine out $engine

  Windows, in the MSYS2 MINGW64 shell (the x86_64-w64-mingw32 gcc, linked statically):
    packaging/engines/build.sh $engine out $engine

out/ then holds $executable (or $executable.exe) and $executable-build.txt: the version, commit,
compiler, how it was built and the executable's SHA-256. The packaged build:
  $built_with
CC picks another compiler. To run it in NEC Workbench, choose Configure… in the engine
list, pick $title and browse to out/$executable.
BUILDING
tar -czf "$out/$name.tar.gz" -C "$work" "$name"
rm -rf "$work"
echo "$out/$name.tar.gz"
