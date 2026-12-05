#!/usr/bin/env python3
"""Download the pinned 2 Ship commit, apply the couch changes, and build it.

Works on Windows, macOS, and Linux. The port is not stored in this repo.
"""

from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path

PIN = "8a24047fbce8915993804e7819f4df4fa591551f"
REPO = "https://github.com/HarbourMasters/2ship2harkinian.git"
ROOT = Path(__file__).resolve().parent
SRC = ROOT / "src"


def run(args: list[str], cwd: Path | None = None) -> None:
    subprocess.run(args, cwd=cwd, check=True)


def require_tools() -> None:
    missing = [name for name in ("git", "cmake") if shutil.which(name) is None]
    if missing:
        raise SystemExit("Install " + " and ".join(missing) + ", then run this again. See README.md.")


def copy_overlay() -> None:
    overlay = ROOT / "overlay"
    for path in overlay.rglob("*"):
        if not path.is_file():
            continue
        dest = SRC / path.relative_to(overlay)
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, dest)


def place_roms() -> list[Path]:
    roms = sorted((ROOT / "rom").glob("*.z64")) + sorted((ROOT / "rom").glob("*.n64"))
    if not roms:
        return []
    dest_dir = SRC / "OTRExporter"
    dest_dir.mkdir(parents=True, exist_ok=True)
    placed = []
    for rom in roms:
        dest = dest_dir / rom.name
        if dest.is_symlink() or dest.exists():
            dest.unlink()
        try:
            dest.symlink_to(rom.resolve())
        except OSError:
            shutil.copy2(rom, dest)
        placed.append(dest)
    return placed


def configure() -> list[str]:
    build = SRC / "build-cmake"
    if shutil.which("ninja"):
        run(["cmake", "-S", str(SRC), "-B", str(build), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release"])
        return []
    if sys.platform == "win32":
        run(["cmake", "-S", str(SRC), "-B", str(build), "-G", "Visual Studio 17 2022", "-A", "x64"])
        return ["--config", "Release"]
    raise SystemExit("Install ninja, then run this again.")


def built_game() -> Path | None:
    mm = SRC / "build-cmake" / "mm"
    for path in (
        mm / "2s2h.elf",
        mm / "2s2h-macos",
        mm / "2s2h.exe",
        mm / "Release" / "2s2h.exe",
        mm / "RelWithDebInfo" / "2s2h.exe",
    ):
        if path.is_file():
            return path
    return None


def main() -> None:
    require_tools()
    if not (SRC / ".git").is_dir():
        run(["git", "clone", REPO, str(SRC)])
    run(["git", "fetch", "origin"], SRC)
    run(["git", "reset", "--hard", PIN], SRC)
    run(["git", "clean", "-fd", "-e", "build-cmake", "-e", "mm.o2r", "-e", "2ship.o2r"], SRC)
    run(["git", "submodule", "update", "--init", "--force"], SRC)
    run(["git", "reset", "--hard"], SRC / "libultraship")
    run(["git", "clean", "-fd"], SRC / "libultraship")
    run(["git", "apply", "--whitespace=nowarn", str(ROOT / "patches" / "2ship.patch")], SRC)
    copy_overlay()
    run(["git", "apply", "--whitespace=nowarn", str(ROOT / "patches" / "libultraship.patch")], SRC / "libultraship")

    config = configure()
    run(["cmake", "--build", str(SRC / "build-cmake"), *config, "--target", "2s2h", "Generate2ShipOtr"])
    game = built_game()
    roms = place_roms()
    if not roms:
        print()
        print(f"Built {game or 'the game'}.")
        print("Place your own Majora's Mask dump in rom/ and run this again to make mm.o2r.")
        return
    run(["cmake", "--build", str(SRC / "build-cmake"), *config, "--target", "ExtractAssets"])
    print()
    print(f"Ready. Start with: {sys.executable} mm-coop")


if __name__ == "__main__":
    main()
