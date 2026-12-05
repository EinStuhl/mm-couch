"""Pick a ROM, then download and build the couch game if this machine does not have it yet."""

from __future__ import annotations

import hashlib
import shutil
import subprocess
import sys
from pathlib import Path

PIN = "8a24047fbce8915993804e7819f4df4fa591551f"
REPO = "https://github.com/HarbourMasters/2ship2harkinian.git"
ROOT = Path(__file__).resolve().parent
SRC = ROOT / "src"
REMEMBERED = ROOT / "rom-choice.txt"


def say(message: str) -> None:
    print(message, flush=True)
    if shutil.which("kdialog"):
        subprocess.Popen(
            ["kdialog", "--title", "Majora's Mask", "--passivepopup", message, "10"],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
    elif shutil.which("zenity"):
        subprocess.Popen(
            ["zenity", "--notification", "--text", message],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )


def run(args: list[str], cwd: Path | None = None) -> None:
    subprocess.run(args, cwd=cwd, check=True)


def remember(path: Path) -> None:
    REMEMBERED.write_text(str(path.resolve()) + "\n")


def ask_for_rom() -> Path | None:
    try:
        import tkinter as tk
        from tkinter import filedialog

        window = tk.Tk()
        window.withdraw()
        window.attributes("-topmost", True)
        chosen = filedialog.askopenfilename(
            title="Choose your Majora's Mask ROM",
            filetypes=[("Majora's Mask ROM", "*.z64 *.n64"), ("All files", "*.*")],
        )
        window.destroy()
        if chosen:
            return Path(chosen)
        return None
    except Exception:
        pass

    if sys.platform == "darwin" and shutil.which("osascript"):
        result = subprocess.run(
            ["osascript", "-e", 'POSIX path of (choose file with prompt "Choose your Majora\'s Mask ROM")'],
            capture_output=True,
            text=True,
        )
        if result.returncode == 0 and result.stdout.strip():
            return Path(result.stdout.strip())
        return None

    if sys.platform == "win32":
        script = (
            "Add-Type -AssemblyName System.Windows.Forms; "
            "$d = New-Object System.Windows.Forms.OpenFileDialog; "
            "$d.Title = 'Choose your Majora''s Mask ROM'; "
            "$d.Filter = 'Majora''s Mask ROM|*.z64;*.n64'; "
            "if ($d.ShowDialog() -eq 'OK') { Write-Output $d.FileName }"
        )
        result = subprocess.run(
            ["powershell", "-NoProfile", "-Command", script],
            capture_output=True,
            text=True,
        )
        if result.returncode == 0 and result.stdout.strip():
            return Path(result.stdout.strip().splitlines()[-1])
        return None

    for program, args in (
        ("zenity", ["--file-selection", "--title=Choose your Majora's Mask ROM", "--file-filter=*.z64 *.n64"]),
        ("kdialog", ["--title", "Majora's Mask", "--getopenfilename", ".", "*.z64 *.n64|Majora's Mask ROM"]),
    ):
        if not shutil.which(program):
            continue
        result = subprocess.run([program, *args], capture_output=True, text=True)
        if result.returncode == 0 and result.stdout.strip():
            return Path(result.stdout.strip())
    return None


def choose_rom() -> Path:
    for arg in sys.argv[1:]:
        path = Path(arg)
        if path.is_file() and path.suffix.lower() in {".z64", ".n64"}:
            remember(path)
            return path.resolve()
    if REMEMBERED.is_file():
        saved = Path(REMEMBERED.read_text().strip())
        if saved.is_file():
            return saved
    chosen = ask_for_rom()
    if chosen is None or not chosen.is_file():
        raise SystemExit("Choose your Majora's Mask ROM to play.")
    if chosen.suffix.lower() not in {".z64", ".n64"}:
        raise SystemExit("That file is not a .z64 or .n64 ROM.")
    remember(chosen)
    return chosen.resolve()


def source_stamp() -> str:
    digest = hashlib.sha256(PIN.encode())
    for folder in (ROOT / "patches", ROOT / "overlay"):
        for path in sorted(folder.rglob("*")):
            if path.is_file():
                digest.update(str(path.relative_to(ROOT)).encode())
                digest.update(path.read_bytes())
    return digest.hexdigest()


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


def copy_overlay() -> None:
    overlay = ROOT / "overlay"
    for path in overlay.rglob("*"):
        if not path.is_file():
            continue
        dest = SRC / path.relative_to(overlay)
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, dest)


def configure() -> list[str]:
    build = SRC / "build-cmake"
    if shutil.which("ninja"):
        run(["cmake", "-S", str(SRC), "-B", str(build), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release"])
        return []
    if sys.platform == "win32":
        run(["cmake", "-S", str(SRC), "-B", str(build), "-G", "Visual Studio 17 2022", "-A", "x64"])
        return ["--config", "Release"]
    raise SystemExit("The game needs Ninja to build. Install it, then run this again.")


def place_rom(rom: Path) -> None:
    dest_dir = SRC / "OTRExporter"
    dest_dir.mkdir(parents=True, exist_ok=True)
    for old in list(dest_dir.glob("*.z64")) + list(dest_dir.glob("*.n64")):
        old.unlink()
    dest = dest_dir / rom.name
    try:
        dest.symlink_to(rom)
    except OSError:
        shutil.copy2(rom, dest)


def rom_token(rom: Path) -> str:
    stat = rom.stat()
    return f"{rom} {stat.st_size} {stat.st_mtime_ns}"


def ensure_source() -> list[str]:
    ready = SRC / ".couch-ready"
    stamp = source_stamp()
    if ready.is_file() and ready.read_text().strip() == stamp and built_game():
        return []
    missing = [name for name in ("git", "cmake") if shutil.which(name) is None]
    if missing:
        raise SystemExit("Install " + " and ".join(missing) + ", then run this again.")
    say("Building the game. The first time takes a while.")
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
    if not built_game():
        raise SystemExit("The game did not build.")
    ready.write_text(stamp + "\n")
    return config


def ensure_rom(rom: Path, config: list[str]) -> None:
    token = rom_token(rom)
    stamp = SRC / ".rom-stamp"
    archive = SRC / "mm" / "mm.o2r"
    if stamp.is_file() and stamp.read_text().strip() == token and archive.is_file():
        return
    say("Reading your ROM.")
    place_rom(rom)
    if not config and not (SRC / "build-cmake" / "CMakeCache.txt").is_file():
        config = configure()
    run(["cmake", "--build", str(SRC / "build-cmake"), *config, "--target", "ExtractAssets"])
    if not archive.is_file():
        raise SystemExit("That ROM could not be read. Use a Majora's Mask dump.")
    stamp.write_text(token + "\n")


def prepare() -> Path:
    rom = choose_rom()
    config = ensure_source()
    ensure_rom(rom, config)
    return rom


def main() -> None:
    prepare()
    print("Ready.", flush=True)


if __name__ == "__main__":
    main()
