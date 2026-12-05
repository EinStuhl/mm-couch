#!/usr/bin/env python3
"""One nested KWin window that holds every Majora's Mask game.

Copied from Wind Waker HD's shared window: kwin_wayland plus Xwayland so
every Pro Controller keeps working, pictures tiled inside, F11 fullscreens
the outer window. Two players stack top and bottom on a wide screen.
"""

from __future__ import annotations

import json
import os
import select
import subprocess
import sys
import threading
import time
from pathlib import Path

# Plus on a Switch Pro Controller (hid-nintendo).
BTN_START = 315
JOIN_HOLD_S = 5.0
DROP_HOLD_S = 5.0


def show_player_blackout(rect: dict, title: str) -> int:
    """Paint a black placeholder for one player in a separate Qt process."""
    from PyQt6.QtCore import QSocketNotifier, QTimer, Qt
    from PyQt6.QtGui import QPainter
    from PyQt6.QtWidgets import QApplication, QWidget

    app = QApplication([sys.argv[0]])

    class Blackout(QWidget):
        painted = False

        def paintEvent(self, event):
            with QPainter(self) as painter:
                painter.fillRect(event.rect(), Qt.GlobalColor.black)
            if not self.painted:
                self.painted = True
                QTimer.singleShot(0, lambda: print("painted", flush=True))

    cover = Blackout()
    cover.setAttribute(Qt.WidgetAttribute.WA_OpaquePaintEvent)
    cover.setWindowTitle(title)
    cover.setWindowFlags(
        Qt.WindowType.Window
        | Qt.WindowType.FramelessWindowHint
        | Qt.WindowType.WindowStaysOnTopHint
        | Qt.WindowType.WindowDoesNotAcceptFocus
        | Qt.WindowType.WindowTransparentForInput
    )
    cover.setAttribute(Qt.WidgetAttribute.WA_ShowWithoutActivating)
    target = next((output for output in app.screens() if output.name() == rect["name"]), None)
    if target is not None:
        cover.setScreen(target)
    cover.setGeometry(rect["x"], rect["y"], rect["w"], rect["h"])
    # The parent holds the write end open for the transition. EOF also
    # removes the cover if the launcher itself exits unexpectedly.
    parent = QSocketNotifier(0, QSocketNotifier.Type.Read)
    parent.activated.connect(app.quit)
    cover.show()
    return app.exec()

NESTED_TILE_JS = r"""
const ready = new Set();
const coverTitle = /^MMCOOP-COVER-P([1-4])-[0-9]+$/;
const playerTitle = /^(?:MM|OOT)COOP-P([1-4])(?:$|\b)/;
function panes() {
    const found = new Map();
    for (const w of workspace.windowList()) {
        if (!w.normalWindow) continue;
        const caption = String(w.caption || "");
        const cover = caption.match(coverTitle);
        const game = cover ? null : caption.match(playerTitle);
        if (!cover && !game) continue;
        const player = Number((cover || game)[1]);
        if (!found.has(player)) found.set(player, {});
        found.get(player)[cover ? "cover" : "game"] = w;
    }
    return Array.from(found.entries()).sort((a, b) => a[0] - b[0]).map(entry => entry[1]);
}
function slotFor(i, count, screen) {
    if (count <= 1) return { x: screen.x, y: screen.y, w: screen.width, h: screen.height };
    const halfW = Math.round(screen.width / 2);
    const halfH = Math.round(screen.height / 2);
    if (count === 2) {
        if (i === 0) return { x: screen.x, y: screen.y, w: screen.width, h: halfH };
        return { x: screen.x, y: screen.y + halfH, w: screen.width, h: screen.height - halfH };
    }
    if (count === 3) {
        const botY = screen.y + halfH;
        const botH = screen.y + screen.height - botY;
        if (i === 0) return { x: screen.x, y: screen.y, w: screen.width, h: halfH };
        if (i === 1) return { x: screen.x, y: botY, w: halfW, h: botH };
        return { x: screen.x + halfW, y: botY, w: screen.width - halfW, h: botH };
    }
    const col = i % 2;
    const row = Math.floor(i / 2);
    const x = screen.x + col * halfW;
    const y = screen.y + row * halfH;
    return {
        x: x, y: y,
        w: col === 0 ? halfW : screen.x + screen.width - x,
        h: row === 0 ? halfH : screen.y + screen.height - y
    };
}
function placeWindow(w, slot, cover) {
    if (w.fullScreen) w.fullScreen = false;
    if (w.tile) w.tile = null;
    if (w.minimized) w.minimized = false;
    w.noBorder = true;
    w.keepAbove = cover;
    const g = w.frameGeometry;
    const matches = Math.abs(g.x - slot.x) <= 1 && Math.abs(g.y - slot.y) <= 1 &&
        Math.abs(g.width - slot.w) <= 1 && Math.abs(g.height - slot.h) <= 1;
    if (!matches) {
        w.frameGeometry = { x: slot.x, y: slot.y, width: slot.w, height: slot.h };
        return false;
    }
    return true;
}
function report(key) {
    if (ready.has(key)) return;
    ready.add(key);
    print("MMNEST " + key);
}
function place() {
    const list = panes();
    const output = workspace.screens[0];
    if (!list.length || !output) return;
    const screen = output.geometry;
    let placed = true;
    const confirmed = [];
    for (let i = 0; i < list.length; i++) {
        const {game, cover} = list[i];
        const slot = slotFor(i, list.length, screen);
        if (game) {
            const mapped = placeWindow(game, slot, false);
            if (mapped) confirmed.push("game " + game.pid);
            placed = placed && mapped;
        }
        if (cover) {
            const mapped = placeWindow(cover, slot, true);
            if (mapped) confirmed.push("cover " + cover.caption);
            placed = placed && mapped;
        }
    }
    if (placed) confirmed.forEach(report);
}
workspace.windowAdded.connect(place);
workspace.windowRemoved.connect(place);
workspace.screensChanged.connect(place);
const timer = new QTimer();
timer.interval = 50;
timer.timeout.connect(place);
timer.start();
"""


def qdbus(*args) -> subprocess.CompletedProcess:
    return subprocess.run(
        ["qdbus6", *args],
        timeout=3,
        check=False,
        capture_output=True,
        text=True,
    )


def x11_sockets() -> set[str]:
    root = Path("/tmp/.X11-unix")
    if not root.is_dir():
        return set()
    return {path.name for path in root.iterdir()}


def pointer_screen() -> dict:
    """Display under the pointer, same method as Wind Waker HD."""
    fallback = {"name": "", "x": 0, "y": 0, "w": 1920, "h": 1080}
    token = str(os.getpid()) + str(time.time_ns() % 100000)
    js_path = Path(f"/tmp/mm-start-screen-{token}.js")
    name = f"mmstart{token}"
    js_path.write_text(
        f"""
const c = workspace.cursorPos;
let chosen = workspace.activeScreen;
for (const s of workspace.screens) {{
    const g = s.geometry;
    if (c.x >= g.x && c.x < g.x + g.width && c.y >= g.y && c.y < g.y + g.height)
        chosen = s;
}}
const g = chosen.geometry;
print("MMSTART {token} " + chosen.name + " " + g.x + "," + g.y + " " + g.width + "x" + g.height);
"""
    )
    try:
        loaded = qdbus("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting.loadScript", str(js_path), name)
        script_id = loaded.stdout.strip()
        if script_id.isdigit():
            qdbus("org.kde.KWin", f"/Scripting/Script{script_id}", "org.kde.kwin.Script.run")
        time.sleep(0.4)
        qdbus("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting.unloadScript", name)
        log = subprocess.run(
            ["journalctl", "--user", "--since", "8 sec ago", "-o", "cat"],
            check=False,
            capture_output=True,
            text=True,
        )
        line = ""
        for candidate in reversed(log.stdout.splitlines()):
            if f"MMSTART {token} " in candidate:
                line = candidate
                break
        if not line:
            return fallback
        parts = line.split()
        # MMSTART token name x,y WxH  — name may contain spaces rarely.
        try:
            size = parts[-1]
            pos = parts[-2]
            screen_name = parts[-3]
            x, y = pos.split(",")
            w, h = size.split("x")
            return {"name": screen_name, "x": int(x), "y": int(y), "w": int(w), "h": int(h)}
        except (IndexError, ValueError):
            return fallback
    finally:
        js_path.unlink(missing_ok=True)


class ShareWindow:
    def __init__(self, root: Path, desktop: bool = False) -> None:
        self.root = root
        self.desktop = desktop
        self.process = None
        self.bus = None
        self.dir = root / "share-kwin"
        self.pid: int | None = None
        self.display = ""
        self.screen = {"name": "", "x": 0, "y": 0, "w": 1920, "h": 1080}
        self.socket = ""
        self.f11_name = "mmShareF11"
        self.f11_js = root / "f11.js"
        self.log = root / "share-window.log"

    def alive(self) -> bool:
        return self.process is not None and self.process.poll() is None

    def start(self, log=print) -> None:
        self.screen = pointer_screen()
        if self.screen["w"] < 64 or self.screen["h"] < 64:
            self.screen = {"name": "", "x": 0, "y": 0, "w": 1920, "h": 1080}
        self.socket = f"mmshare-{os.getpid()}"
        self.dir.mkdir(parents=True, exist_ok=True)
        script_dir = self.dir / "data" / "kwin" / "scripts" / "mmtile" / "contents" / "code"
        script_dir.mkdir(parents=True, exist_ok=True)
        (self.dir / "config").mkdir(exist_ok=True)
        (self.dir / "cache").mkdir(exist_ok=True)
        (self.dir / "config" / "kwinrc").write_text(
            "[Compositing]\n"
            "LatencyPolicy=ExtremelyLow\n"
            "[Plugins]\n"
            "blurEnabled=false\n"
            "contrastEnabled=false\n"
            "magnifierEnabled=false\n"
            "mmtileEnabled=true\n"
            "overviewEnabled=false\n"
            "screenedgeEnabled=false\n"
            "zoomEnabled=false\n"
            "[Windows]\n"
            "FocusStealingPreventionLevel=0\n"
        )
        (self.dir / "data" / "kwin" / "scripts" / "mmtile" / "metadata.json").write_text(
            json.dumps({
                "KPackageStructure": "KWin/Script",
                "KPlugin": {"Id": "mmtile", "Name": "Majora's Mask", "Description": "Tiles the players"},
                "X-Plasma-API": "javascript",
                "X-Plasma-MainScript": "code/main.js",
            }, indent=2)
            + "\n"
        )
        (script_dir / "main.js").write_text(NESTED_TILE_JS)
        before = x11_sockets()
        env = os.environ.copy()
        env["QT_QPA_PLATFORM"] = "wayland"
        env["WAYLAND_DISPLAY"] = os.environ.get("WAYLAND_DISPLAY", "wayland-0")
        env["XDG_CONFIG_HOME"] = str(self.dir / "config")
        env["XDG_DATA_HOME"] = str(self.dir / "data")
        env["XDG_CACHE_HOME"] = str(self.dir / "cache")
        # Keep the nested KWin's scripting service and shortcuts off the host bus.
        bus_config = self.dir / "bus.conf"
        # Only the compositor's private services belong here. The desktop
        # session already owns the portals and accessibility services.
        bus_config.write_text(f"""<busconfig>
  <type>session</type>
  <listen>unix:tmpdir=/tmp</listen>
  <auth>EXTERNAL</auth>
  <policy context="default">
    <allow user="{os.getuid()}"/>
    <allow own="*"/>
    <allow send_destination="*"/>
    <allow receive_sender="*"/>
  </policy>
</busconfig>
""")
        self.bus = subprocess.Popen(
            ["dbus-daemon", f"--config-file={bus_config}", "--nofork", "--print-address=1"],
            stdout=subprocess.PIPE, text=True,
        )
        if not select.select([self.bus.stdout], [], [], 3)[0]:
            raise SystemExit("The shared window could not start its session bus.")
        self.bus_address = self.bus.stdout.readline().strip()
        self.bus.stdout.close()
        if not self.bus_address:
            raise SystemExit("The shared window did not get a session bus address.")
        env["DBUS_SESSION_BUS_ADDRESS"] = self.bus_address
        log(f"Opening one shared window on {self.screen['name'] or 'this screen'}.")
        with self.log.open("w") as handle:
            proc = subprocess.Popen(
                [
                    "kwin_wayland",
                    "--socket", self.socket,
                    "--xwayland",
                    "--width", str(self.screen["w"]),
                    "--height", str(self.screen["h"]),
                    "--no-lockscreen",
                    "--no-global-shortcuts",
                    "--no-kactivities",
                ],
                env=env,
                stdout=handle,
                stderr=subprocess.STDOUT,
                start_new_session=True,
            )
        self.process = proc
        self.pid = proc.pid
        runtime = Path(os.environ.get("XDG_RUNTIME_DIR", f"/run/user/{os.getuid()}"))
        sock = runtime / self.socket
        deadline = time.time() + 8
        while time.time() < deadline:
            if sock.is_socket():
                break
            if not self.alive():
                raise SystemExit(f"The shared window failed to open. See {self.log}")
            time.sleep(0.1)
        if not sock.is_socket():
            raise SystemExit(f"The shared window did not open a display. See {self.log}")
        display = ""
        deadline = time.time() + 8
        while time.time() < deadline:
            added = x11_sockets() - before
            if added:
                name = sorted(added)[0]
                display = ":" + name[1:] if name.startswith("X") else ":" + name
                break
            if not self.alive():
                break
            time.sleep(0.1)
        if not display:
            raise SystemExit("The shared window did not open an X display, so only controller 1 would work.")
        self.display = display
        log(f"Controllers go through X11 display {display}.")
        if self.desktop:
            self._manage_on_host()
        else:
            self._fullscreen_on_host()
            self._grab_f11()

    def ready(self, marker: str) -> bool:
        try:
            with self.log.open(errors="replace") as handle:
                return any(line.rstrip().endswith("MMNEST " + marker) for line in handle)
        except FileNotFoundError:
            return False

    def _manage_on_host(self) -> None:
        token = f"MMOUTER_{self.pid}_{time.monotonic_ns()}"
        js = f"""
const pid = {self.pid};
const outputName = {json.dumps(self.screen["name"])};
const timer = new QTimer();
let placed = false;
function place() {{
    const w = workspace.windowList().find(w => Number(w.pid) === pid && w.normalWindow);
    if (!w) return;
    const target = workspace.screens.find(o => o.name === outputName) || w.output;
    if (!placed) {{
        const g = workspace.clientArea(KWin.MaximizeArea, target, workspace.currentDesktop);
        w.fullScreen = false;
        w.noBorder = false;
        w.setMaximize(false, false);
        w.frameGeometry = {{ x: g.x + g.width / 10, y: g.y + g.height / 10,
            width: g.width * 0.8, height: g.height * 0.8 }};
        placed = true;
        return;
    }}
    w.setMaximize(true, true);
    timer.stop();
    print({json.dumps(token)});
}}
timer.interval = 60;
timer.timeout.connect(place);
timer.start();
registerShortcut("Majora Toggle Game Fullscreen", "Toggle Majora's Mask game fullscreen", "F11", function() {{
    const w = workspace.activeWindow;
    if (w && Number(w.pid) === pid && w.normalWindow) w.fullScreen = !w.fullScreen;
}});
"""
        self.f11_js.write_text(js)
        loaded = qdbus("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting.loadScript", str(self.f11_js), self.f11_name)
        script_id = loaded.stdout.strip()
        if loaded.returncode or not script_id.isdigit():
            raise SystemExit(f"KWin could not manage the shared desktop window: {loaded.stderr.strip()}")
        started = qdbus("org.kde.KWin", f"/Scripting/Script{script_id}", "org.kde.kwin.Script.run")
        if started.returncode:
            raise SystemExit(f"KWin could not start shared window controls: {started.stderr.strip()}")
        deadline = time.monotonic() + 5
        while self.alive() and time.monotonic() < deadline:
            result = subprocess.run(
                ["journalctl", "--user", "--since", "-8s", "-o", "cat", "--grep", token],
                capture_output=True, text=True, timeout=2,
            )
            if token in result.stdout:
                return
            time.sleep(0.1)
        raise SystemExit("KWin did not confirm the shared desktop window opened.")

    def _fullscreen_on_host(self) -> None:
        if self.pid is None:
            return
        place_js = self.root / "place-window.js"
        output_name = self.screen["name"]
        for _ in range(12):
            token = str(time.time_ns() % 100000000)
            place_js.write_text(
                f"""
const nestPid = {self.pid};
const outputName = {json.dumps(output_name)};
let target = null;
for (const s of workspace.screens) if (s.name === outputName) target = s;
function report() {{
    let line = "missing";
    for (const w of workspace.windowList()) {{
        if (Number(w.pid) !== nestPid) continue;
        const g = w.frameGeometry;
        line = "out=" + w.output.name + " fs=" + w.fullScreen + " " + g.x + "," + g.y + " " + g.width + "x" + g.height;
    }}
    print("MMPLACE {token} " + line);
}}
for (const w of workspace.windowList()) {{
    if (Number(w.pid) !== nestPid || !target) continue;
    const g = target.geometry;
    w.frameGeometry = {{ x: g.x, y: g.y, width: g.width, height: g.height }};
    w.fullScreen = true;
    w.noBorder = true;
}}
const timer = new QTimer();
timer.interval = 500;
timer.singleShot = true;
timer.timeout.connect(report);
timer.start();
"""
            )
            name = f"mmplace{token}"
            loaded = qdbus("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting.loadScript", str(place_js), name)
            script_id = loaded.stdout.strip()
            if script_id.isdigit():
                qdbus("org.kde.KWin", f"/Scripting/Script{script_id}", "org.kde.kwin.Script.run")
            time.sleep(0.8)
            qdbus("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting.unloadScript", name)
            log = subprocess.run(
                ["journalctl", "--user", "--since", "6 sec ago", "-o", "cat"],
                check=False,
                capture_output=True,
                text=True,
            )
            for line in reversed(log.stdout.splitlines()):
                if f"MMPLACE {token} " in line and "fs=true" in line:
                    place_js.unlink(missing_ok=True)
                    return
        place_js.unlink(missing_ok=True)

    def _grab_f11(self) -> None:
        qdbus("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting.unloadScript", self.f11_name)
        nest_pid = self.pid or 0
        self.f11_js.write_text(
            f"""
function shareWindow() {{
    let found = null;
    for (const w of workspace.windowList()) {{
        if (Number(w.pid) === {nest_pid}) found = w;
        else if ((w.caption || "").indexOf("Wayland Compositor") !== -1) found = w;
    }}
    return found;
}}
registerShortcut("Majora window", "Fullscreen the Majora's Mask window", "F11", function() {{
    const target = shareWindow();
    if (target) {{
        target.fullScreen = !target.fullScreen;
    }}
}});
print("MMF11 registered");
"""
        )
        loaded = qdbus(
            "org.kde.KWin",
            "/Scripting",
            "org.kde.kwin.Scripting.loadScript",
            str(self.f11_js),
            self.f11_name,
        )
        script_id = loaded.stdout.strip()
        if script_id.isdigit():
            qdbus("org.kde.KWin", f"/Scripting/Script{script_id}", "org.kde.kwin.Script.run")

    def stop(self) -> None:
        try:
            qdbus("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting.unloadScript", self.f11_name)
        finally:
            if self.alive():
                try:
                    os.killpg(self.process.pid, 15)
                    self.process.wait(timeout=3)
                except ProcessLookupError:
                    pass
                except subprocess.TimeoutExpired:
                    try:
                        os.killpg(self.process.pid, 9)
                    except ProcessLookupError:
                        pass
                    self.process.wait()
            if self.bus is not None and self.bus.poll() is None:
                self.bus.terminate()
                self.bus.wait(timeout=3)
            self.process = self.bus = None
            self.pid = None
            self.display = ""
            self.f11_js.unlink(missing_ok=True)


def pro_event_devices(hid_uniq) -> list[tuple[Path, str]]:
    root = Path("/sys/class/input")
    found = []
    if not root.is_dir():
        return found
    for node in root.iterdir():
        if not node.name.startswith("event"):
            continue
        try:
            name = (node / "device" / "name").read_text(errors="replace").strip()
        except OSError:
            continue
        if name.lower() != "pro controller":
            continue
        uniq = hid_uniq(node.name)
        dev = Path("/dev/input") / node.name
        if uniq and dev.exists():
            found.append((dev, uniq.lower()))
    return found


class StartHoldWatch:
    """Join on Start held 5s (unused pad). Drop on Start held 10s (that player's pad)."""

    def __init__(self, hid_uniq, assigned, on_join, on_drop, log=print) -> None:
        self.hid_uniq = hid_uniq
        self.assigned = assigned
        self.on_join = on_join
        self.on_drop = on_drop
        self.log = log
        self.stop = threading.Event()
        self.thread = None

    def start(self) -> None:
        self.thread = threading.Thread(target=self._run, daemon=True)
        self.thread.start()

    def close(self) -> None:
        self.stop.set()

    def _run(self) -> None:
        import struct

        event = struct.Struct("@llHHi")
        opened: dict[int, str] = {}
        held_since: dict[str, float] = {}
        joined: set[str] = set()
        dropped: set[str] = set()
        while not self.stop.is_set():
            known = set(opened.values())
            for dev, uniq in pro_event_devices(self.hid_uniq):
                if uniq in known:
                    continue
                try:
                    fd = os.open(dev, os.O_RDONLY | os.O_NONBLOCK)
                except OSError:
                    continue
                while True:
                    try:
                        if not os.read(fd, 4096):
                            break
                    except BlockingIOError:
                        break
                    except OSError:
                        break
                opened[fd] = uniq
                known.add(uniq)
            if not opened:
                self.stop.wait(0.3)
                continue
            readable, _, _ = select.select(list(opened), [], [], 0.25)
            now = time.monotonic()
            for fd in readable:
                try:
                    data = os.read(fd, event.size * 32)
                except OSError:
                    os.close(fd)
                    uniq = opened.pop(fd, "")
                    held_since.pop(uniq, None)
                    continue
                if not data:
                    os.close(fd)
                    uniq = opened.pop(fd, "")
                    held_since.pop(uniq, None)
                    continue
                uniq = opened[fd]
                for offset in range(0, len(data) - event.size + 1, event.size):
                    _sec, _usec, kind, code, value = event.unpack_from(data, offset)
                    if kind != 1 or code != BTN_START:
                        continue
                    if value == 1:
                        held_since[uniq] = now
                        joined.discard(uniq)
                        dropped.discard(uniq)
                    elif value == 0:
                        held_since.pop(uniq, None)
            mapping = self.assigned()
            for uniq, started in list(held_since.items()):
                held = now - started
                owner = mapping.get(uniq, 0)
                if owner == 1:
                    continue
                if owner == 0 and uniq not in joined and held >= JOIN_HOLD_S:
                    joined.add(uniq)
                    try:
                        self.on_join(uniq)
                    except Exception as error:
                        self.log(f"Could not add a player: {error}")
                        joined.discard(uniq)
                    held_since.pop(uniq, None)
                    continue
                if owner >= 2 and uniq not in dropped and held >= DROP_HOLD_S:
                    dropped.add(uniq)
                    try:
                        self.on_drop(owner)
                    except Exception as error:
                        self.log(f"Could not drop P{owner}: {error}")
                    held_since.pop(uniq, None)


if __name__ == "__main__":
    raise SystemExit(show_player_blackout(json.loads(sys.argv[1]), sys.argv[2]))
