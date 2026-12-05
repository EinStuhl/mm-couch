#!/usr/bin/env bash
# Desktop icon. Logs failures and shows a dialog so a silent Python exit
# is not mistaken for the icon doing nothing.
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
LOG="$ROOT/logs/launcher.log"
mkdir -p "$ROOT/logs"

{
    echo "==== $(date) ===="
    echo "DISPLAY=${DISPLAY-} WAYLAND_DISPLAY=${WAYLAND_DISPLAY-}"
} >>"$LOG"

alert() {
    echo "$*" >>"$LOG"
    if command -v kdialog >/dev/null 2>&1; then
        kdialog --title "Majora's Mask" --error "$*" || true
    elif command -v zenity >/dev/null 2>&1; then
        zenity --error --title "Majora's Mask" --text "$*" || true
    fi
}

cd "$ROOT"
if ! python3 "$ROOT/mm-coop" --one --shared-window 2>&1 | tee -a "$LOG"; then
    tail=$(tail -n 20 "$LOG" 2>/dev/null || true)
    alert "Majora's Mask did not start.

$tail"
    exit 1
fi
