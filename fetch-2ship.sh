#!/usr/bin/env bash
# Download the public-domain 2 Ship commit this couch build is pinned to,
# apply the couch changes, and compile it. The port is not stored in this repo.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PIN="8a24047fbce8915993804e7819f4df4fa591551f"
REPO="https://github.com/HarbourMasters/2ship2harkinian.git"
SRC="$ROOT/src"

if ! command -v git >/dev/null || ! command -v cmake >/dev/null || ! command -v ninja >/dev/null; then
    echo "Install git, cmake, and ninja, then the libraries in README.md." >&2
    exit 1
fi

if [[ ! -d "$SRC/.git" ]]; then
    git clone "$REPO" "$SRC"
fi

cd "$SRC"
git fetch origin
git reset --hard "$PIN"
git clean -fd -e build-cmake -e mm.o2r -e 2ship.o2r
git submodule update --init --force
git -C libultraship reset --hard
git -C libultraship clean -fd

git apply --whitespace=nowarn "$ROOT/patches/2ship.patch"
tar -C "$ROOT/overlay" -cf - . | tar -C "$SRC" -xf -
git -C libultraship apply --whitespace=nowarn "$ROOT/patches/libultraship.patch"

cmake -S "$SRC" -B "$SRC/build-cmake" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$SRC/build-cmake" --target 2s2h Generate2ShipOtr

shopt -s nullglob
roms=("$ROOT"/rom/*.z64 "$ROOT"/rom/*.n64)
if (( ${#roms[@]} == 0 )); then
    echo
    echo "Built src/build-cmake/mm/2s2h.elf and src/mm/2ship.o2r."
    echo "Place your own Majora's Mask dump in rom/ and run ./fetch-2ship.sh again to make mm.o2r."
    exit 0
fi

mkdir -p "$SRC/OTRExporter"
for rom in "${roms[@]}"; do
    ln -sfn "$rom" "$SRC/OTRExporter/$(basename "$rom")"
done
cmake --build "$SRC/build-cmake" --target ExtractAssets
echo
echo "Ready. Start a couch session with ./launch-mm.sh"
