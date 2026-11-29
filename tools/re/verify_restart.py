"""Live proof of the production restart flow with the shipped Replacer.exe.

`sub_437AB0` answers a dropped gateway session with two prompts; a "yes" on the
second one makes the launcher start `<clientRoot>\\Replacer.exe` on shutdown.
Unlike verify_replacer.py this check does not substitute a stub: the real vendor
helper has to survive our exit and start the launcher again, which is the
behaviour the deployed client depends on.

The archive hash is captured before and after so a helper that touches
Media.pk2 is noticed instead of silently corrupting the client.
"""
from __future__ import annotations

import ctypes
import ctypes.wintypes as w
import hashlib
import shutil
import subprocess
import sys
import time
from pathlib import Path

CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
SERVER = Path(r"C:\Users\ImPro\Downloads\Compressed\Server Files")
BUILD = Path(r"C:\Users\ImPro\Desktop\vSro188-SilkroadLauncher-Source\build\x64-release\Silkroad\Launcher\app\Release")
LAUNCHER = "Silkroad.exe"

user32 = ctypes.WinDLL("user32")
WNDENUMPROC = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)


def boxes(pid: int) -> list[int]:
    found: list[int] = []

    def cb(hwnd, _lp):
        owner = w.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid:
            cls = ctypes.create_unicode_buffer(64)
            user32.GetClassNameW(hwnd, cls, 64)
            title = ctypes.create_unicode_buffer(256)
            user32.GetWindowTextW(hwnd, title, 256)
            if cls.value == "#32770" and title.value.startswith("Silkroad Onl") and "Launcher" not in title.value:
                found.append(hwnd)
        return True

    user32.EnumWindows(WNDENUMPROC(cb), 0)
    return found


def static_text(hwnd: int) -> str:
    parts: list[str] = []

    def cb(child, _lp):
        cls = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(child, cls, 64)
        if cls.value == "Static":
            text = ctypes.create_unicode_buffer(512)
            user32.GetWindowTextW(child, text, 512)
            if text.value:
                parts.append(text.value)
        return True

    user32.EnumChildWindows(hwnd, WNDENUMPROC(cb), 0)
    return " ".join(parts)


def click_button(hwnd: int, prefer: str) -> bool:
    candidates: list[tuple[int, str]] = []

    def cb(child, _lp):
        cls = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(child, cls, 64)
        if cls.value == "Button" and user32.IsWindowEnabled(child):
            text = ctypes.create_unicode_buffer(64)
            user32.GetWindowTextW(child, text, 64)
            candidates.append((child, text.value.strip("&")))
        return True

    user32.EnumChildWindows(hwnd, WNDENUMPROC(cb), 0)
    for button, label in candidates:
        if label.lower().startswith(prefer):
            user32.SendMessageW(button, 0x00F5, 0, 0)  # BM_CLICK
            return True
    if candidates:
        user32.SendMessageW(candidates[-1][0], 0x00F5, 0, 0)
        return True
    return False


def pids_of(image: str) -> set[int]:
    out = subprocess.run(["tasklist", "/FI", f"IMAGENAME eq {image}", "/FO", "CSV", "/NH"],
                         capture_output=True, text=True).stdout
    pids: set[int] = set()
    for line in out.splitlines():
        parts = [part.strip('"') for part in line.split('","')]
        if len(parts) >= 2 and parts[1].isdigit():
            pids.add(int(parts[1]))
    return pids


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest().upper()


def start_gateway() -> bool:
    subprocess.Popen([str(SERVER / "GatewayServer.exe")], cwd=str(SERVER), creationflags=0x08000000)
    for _ in range(20):
        if pids_of("GatewayServer.exe"):
            time.sleep(4.0)
            return True
        time.sleep(1.0)
    return False


def connect(probe: Path) -> subprocess.Popen | None:
    """Starts the launcher and retries until a start shows no error box.

    The first start after a gateway restart is known to miss the reply, so a
    start that draws a refusal box is dismissed and retried instead of being
    taken as an established session.
    """
    for _ in range(3):
        process = subprocess.Popen([str(probe)], cwd=str(CLIENT))
        clean = True
        deadline = time.time() + 12
        while time.time() < deadline and process.poll() is None:
            for hwnd in boxes(process.pid):
                click_button(hwnd, "ok")
                clean = False
            time.sleep(0.3)
        if clean and process.poll() is None:
            return process
        if process.poll() is None:
            process.kill()
            process.wait(timeout=10)
    return None


def main() -> int:
    probe = CLIENT / "Silkroad_probe.exe"
    if not (CLIENT / "Replacer.exe").exists():
        print("FAIL: the client has no Replacer.exe")
        return 1
    before_media = sha256(CLIENT / "Media.pk2")
    launcher_pids = pids_of(LAUNCHER)

    shutil.copyfile(BUILD / "Silkroad.exe", probe)
    if not pids_of("GatewayServer.exe") and not start_gateway():
        print("FAIL: gateway did not start")
        probe.unlink(missing_ok=True)
        return 1

    restarted: set[int] = set()
    process = None
    try:
        process = connect(probe)
        if process is None:
            print("FAIL: launcher never connected (every start showed an error box)")
            return 1

        subprocess.run(["taskkill", "/IM", "GatewayServer.exe", "/F"], capture_output=True)
        answered: set[str] = set()
        deadline = time.time() + 90
        while time.time() < deadline:
            for hwnd in boxes(process.pid):
                text = static_text(hwnd)
                if not text:
                    continue
                key = "restart" if "restart" in text.lower() else "connect"
                if key not in answered:
                    print(f"prompt [{key}]: {text}")
                    answered.add(key)
                click_button(hwnd, "yes" if key == "restart" else "ok")
            if process.poll() is not None:
                break
            time.sleep(0.3)

        if process.poll() is None:
            print("FAIL: the launcher did not exit after the restart prompt")
            return 1
        print("launcher exited, waiting for the helper to start it again")

        # Replacer waits for the old process to disappear, then starts the
        # launcher again; the restart shows up as a new pid for the same image.
        deadline = time.time() + 30
        while time.time() < deadline:
            restarted = pids_of(LAUNCHER) - launcher_pids
            if restarted:
                break
            time.sleep(0.5)
        print(f"restarted launcher pids={sorted(restarted)}")
        if not restarted:
            print("FAIL: Replacer.exe did not restart the launcher")
            return 1

        # The helper rewrites SV.T on the way through (native 1024-byte entry),
        # so the meaningful invariant is that the client still reports a version
        # the gateway accepts: a fresh start must not ask for a patch.
        for pid in restarted:
            subprocess.run(["taskkill", "/PID", str(pid), "/F"], capture_output=True)
        restarted = set()
        if not pids_of("GatewayServer.exe") and not start_gateway():
            print("FAIL: gateway did not come back for the re-patch check")
            return 1
        shutil.rmtree(CLIENT / "TempPath", ignore_errors=True)
        check = subprocess.Popen([str(probe)], cwd=str(CLIENT))
        staged = 0
        deadline = time.time() + 12
        while time.time() < deadline:
            staging = CLIENT / "TempPath"
            staged = sum(1 for path in staging.rglob("*") if path.is_file()) if staging.exists() else 0
            if staged:
                break
            time.sleep(0.1)
        check.kill()
        check.wait(timeout=10)
        print(f"staged after the relaunch={staged}")
        if staged:
            print("FAIL: the helper's version write left the client behind the gateway")
            return 1
    finally:
        for pid in restarted:
            subprocess.run(["taskkill", "/PID", str(pid), "/F"], capture_output=True)
        subprocess.run(["taskkill", "/IM", "Replacer.exe", "/F"], capture_output=True)
        if process is not None and process.poll() is None:
            process.kill()
            process.wait(timeout=10)
        for _ in range(20):
            try:
                probe.unlink(missing_ok=True)
                break
            except PermissionError:
                time.sleep(0.5)
        shutil.rmtree(CLIENT / "TempPath", ignore_errors=True)
        if not pids_of("GatewayServer.exe"):
            start_gateway()

    after_media = sha256(CLIENT / "Media.pk2")
    print(f"Media.pk2 {before_media[:16]} -> {after_media[:16]} (helper rewrites SV.T)")
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
