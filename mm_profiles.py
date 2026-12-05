"""Install the two local test profiles without modifying their original saves."""

import json
import shutil
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent
SESSIONS = ROOT / "sessions" / "mm"
PROFILE_ROOT = ROOT / "profiles" / "mm"


def seed_test_profiles() -> None:
    PROFILE_ROOT.mkdir(parents=True, exist_ok=True)
    for name, seat in (("J", 1), ("Z", 2)):
        destination = PROFILE_ROOT / f"test-{name.lower()}"
        source = SESSIONS / f"player{seat}" / "saves"
        erased = PROFILE_ROOT / f".erased-{destination.name}"
        if destination.exists() or erased.exists() or not (source / "file2.json").is_file():
            continue
        staging = Path(tempfile.mkdtemp(prefix=".profile-", dir=PROFILE_ROOT))
        try:
            saves = staging / "saves"
            saves.mkdir()
            for filename in ("file2.json", "file2backup.json", "picto2.png"):
                if (source / filename).is_file():
                    shutil.copy2(source / filename, saves / filename)
            (staging / "profile.json").write_text(json.dumps({"name": name, "model": "link", "slot": 1}) + "\n")
            try:
                staging.rename(destination)
            except OSError:
                if not destination.exists():
                    raise
        finally:
            if staging.exists():
                shutil.rmtree(staging)
