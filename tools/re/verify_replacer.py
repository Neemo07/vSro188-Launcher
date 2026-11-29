"""Live proof of the gateway-select relaunch (sub_437AB0 -> sub_435380).

The notify behind the retry prompt is only emitted when an *established* gateway
session drops, so the check starts the launcher, waits for a clean connect (the
first start after a gateway restart is known to miss the reply, hence the
retries), kills the gateway and then answers the two prompts.

A stub helper records the argument list, so the shipped updater never runs.
"""
from __future__ import annotations

import ctypes
import ctypes.wintypes as w
import shutil
import subprocess
import sys
import time
from pathlib import Path

CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
SERVER = Path(r"C:\Users\ImPro\Downloads\Compressed\Server Files")
BUILD = Path(r"C:\Users\ImPro\Desktop\vSro188-SilkroadLauncher-Source\build\x64-release\Silkroad\Launcher\tests\Release")

user32 = ctypes.WinDLL("user32")
WNDENUMPROC = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)


def boxes(pid: int) -> list[tuple[int, str]]:
    """Message boxes owned by the launcher (the main dialog is a #32770 too)."""
    found: list[tuple[int, str]] = []

    def cb(hwnd, _lp):
        owner = w.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid:
            cls = ctypes.create_unicode_buffer(64)
            user32.GetClassNameW(hwnd, cls, 64)
            title = ctypes.create_unicode_buffer(512)
            user32.GetWindowTextW(hwnd, title, 512)
            if cls.value == "#32770" and title.value.startswith("Silkroad Onl") and "Launcher" not in title.value:
                found.append((hwnd, title.value))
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
    """Presses the box button by label: these boxes use id 2 for OK, not IDOK."""
    candidates: list[tuple[int, str]] = []

    def cb(child, _lp):
        cls = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(child, cls, 64)
        if cls.value == "Button" and user32.IsWindowEnabled(child):
            text = ctypes.create_unicode_buffer(128)
            user32.GetWindowTextW(child, text, 128)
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


def gateway_running() -> bool:
    out = subprocess.run(["tasklist", "/FI", "IMAGENAME eq GatewayServer.exe"],
                         capture_output=True, text=True)
    return "GatewayServer.exe" in out.stdout


def start_gateway() -> bool:
    subprocess.Popen([str(SERVER / "GatewayServer.exe")], cwd=str(SERVER),
                     creationflags=0x08000000)
    for _ in range(20):
        if gateway_running():
            time.sleep(4.0)
            return True
        time.sleep(1.0)
    return False


def connect(probe: Path) -> subprocess.Popen | None:
    """Starts the launcher and retries until a start shows no error box."""
    for _ in range(3):
        process = subprocess.Popen([str(probe)], cwd=str(CLIENT))
        clean = True
        deadline = time.time() + 12
        while time.time() < deadline:
            for hwnd, _title in boxes(process.pid):
                click_button(hwnd, "ok")  # dismiss the inspection box
                clean = False
            time.sleep(0.3)
        if clean:
            return process
        process.kill()
        process.wait(timeout=10)
    return None


def main() -> int:
    real = CLIENT / "Replacer.exe.real"
    stub = CLIENT / "Replacer.exe.stub"
    record = CLIENT / "replacer_args.txt"
    probe = CLIENT / "Silkroad_probe.exe"
    for path in (record, stub, probe):
        path.unlink(missing_ok=True)
    if not real.exists():
        shutil.copyfile(CLIENT / "Replacer.exe", real)

    shutil.copyfile(BUILD / "launcher_selftest.exe", stub)
    shutil.copyfile(stub, CLIENT / "Replacer.exe")
    shutil.copyfile(CLIENT / "Silkroad.exe", probe)

    try:
        if not gateway_running() and not start_gateway():
            print("FAIL: gateway did not start")
            return 1
        process = connect(probe)
        if process is None:
            print("FAIL: launcher never connected (every start showed an error box)")
            return 1

        subprocess.run(["taskkill", "/IM", "GatewayServer.exe", "/F"], capture_output=True)
        answered: set[str] = set()
        seen: dict[int, str] = {}
        deadline = time.time() + 60
        while time.time() < deadline:
            live = dict(boxes(process.pid))
            for hwnd, key in list(seen.items()):
                if hwnd not in live:
                    answered.add(key)
                    del seen[hwnd]
            for hwnd in live:
                text = static_text(hwnd)
                if not text:
                    continue
                key = "restart" if "restart" in text.lower() else "connect"
                if key in answered:
                    continue
                if key not in answered or hwnd not in seen:
                    print(f"prompt [{key}]: {text}")
                seen[hwnd] = key
                click_button(hwnd, "yes" if key == "restart" else "ok")
            if process.poll() is not None and record.exists():
                break
            time.sleep(0.3)

        exited = process.poll() is not None
        print(f"prompts={sorted(answered)} launcher exited={exited}")
        if not exited:
            process.kill()
            process.wait(timeout=10)
    finally:
        subprocess.run(["taskkill", "/IM", "Replacer.exe", "/F"], capture_output=True)
        shutil.copyfile(real, CLIENT / "Replacer.exe")
        real.unlink(missing_ok=True)
        stub.unlink(missing_ok=True)
        probe.unlink(missing_ok=True)
        if not gateway_running():
            start_gateway()

    if "restart" not in answered:
        print("FAIL: the restart prompt never appeared")
        return 1
    if not record.exists():
        print("FAIL: Replacer.exe was not started")
        return 1
    argv = record.read_text(encoding="utf-8", errors="replace")
    record.unlink(missing_ok=True)
    print(f"replacer argv={argv}")

    parts = argv.split("|")
    # The slot is the client version (native field +1388, re-read from SV.T);
    # the gate port in this slot made the helper overwrite SV.T with 15779.
    ok = (
        len(parts) == 4
        and parts[0] == "Silkroad.exe"
        and parts[1].lstrip("-").isdigit()
        and parts[2].isdigit()
        and 0 < int(parts[2]) < 1000
        and parts[3] == str(CLIENT)
    )
    print("PASS" if ok else "FAIL: argument list does not match the native format")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
