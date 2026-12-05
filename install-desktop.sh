#!/usr/bin/env bash
# Install a desktop entry that points at this checkout.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEST="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
mkdir -p "$DEST"
cat >"$DEST/mm-couch.desktop" <<EOF
[Desktop Entry]
Version=1.0
Type=Application
Name=Majora's Mask Couch
Comment=Local couch co-op. Hold Start 5 seconds to join or drop out.
Exec=$ROOT/launch-mm.sh
Path=$ROOT
Terminal=false
Categories=Game;
EOF
echo "Installed $DEST/mm-couch.desktop"
