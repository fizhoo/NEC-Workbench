#!/usr/bin/env bash
# Builds a bundled engine (packaging/engines/<engine>: nec2c, opennec) from its pinned commit
# with its recipe.
# Usage: build.sh <engine> <output-directory> <source-directory>
# The source directory receives the pinned checkout and is kept for the reference build and
# the source archive. A git checkout there is moved to the pinned commit; an exported source
# tree (the engine's folder in its release source archive) is built as it is, offline; only
# an empty or missing directory is cloned. CC picks the compiler (gcc by default); a Windows
# build must use the MinGW-w64 gcc (x86_64-w64-mingw32), never MSYS gcc, and links statically.
# Writes the executable (.exe on Windows) and <executable>-build.txt, the build information
# Workbench shows: name, version, the upstream release of that version when the pin names
# one (an upstream beta, such as b1), commit, source, compiler, target, how it was built, and
# the executable's SHA-256, so the information is never shown for another executable.
set -euo pipefail
engine=$1
recipe=$(cd "$(dirname "$0")/$engine" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
source=$3
release=
# shellcheck source=nec2c/engine
. "$recipe/engine"
cc=${CC:-gcc}
if [ -d "$source/.git" ]; then
    git -C "$source" -c advice.detachedHead=false checkout --quiet "$commit"
elif [ -z "$(ls -A "$source" 2> /dev/null)" ]; then
    git clone --quiet "$repository" "$source"
    git -C "$source" -c advice.detachedHead=false checkout --quiet "$commit"
fi
source=$(cd "$source" && pwd)

machine=$("$cc" -dumpmachine)
case "$(uname -s)" in
    MINGW* | MSYS* | CYGWIN*)
        if [ "$machine" != x86_64-w64-mingw32 ]; then
            echo "build.sh: use the MINGW64 gcc (x86_64-w64-mingw32), not $machine" >&2
            exit 1
        fi ;;
esac
mingw=0
suffix=
if [ "$machine" = x86_64-w64-mingw32 ]; then
    mingw=1
    suffix=.exe
fi
build=
# shellcheck source=nec2c/recipe.sh
. "$recipe/recipe.sh"
test -x "$out/$executable$suffix"
cat > "$out/$executable-build.txt" <<METADATA
name=$executable
version=$version
${release:+release=$release
}commit=$commit
source=$repository/tree/$commit
compiler=$("$cc" --version | head -n 1)
target=$machine
build=$build
sha256=$(sha256sum "$out/$executable$suffix" | cut -d ' ' -f 1)
METADATA
cat "$out/$executable-build.txt"
