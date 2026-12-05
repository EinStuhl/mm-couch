#!/usr/bin/env bash
# Linux and macOS entry. Windows runs: py -3 fetch-2ship.py
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec python3 "$ROOT/fetch-2ship.py" "$@"
