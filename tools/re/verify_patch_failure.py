"""Live proof of the patch-failure path (`0x13F9` -> `UILM_MSG_FAILED_PATCH`).

The launcher has to be told to patch first: the caller raises the shared module
version and the full-version gate, then this script starts the launcher, waits
for the transfer to stage a file in `TempPath`, kills the download server and
checks that the launcher reports the failure with the code the transfer manager
posted and then closes.

Server state is not touched here on purpose - see the phase notes for the
version bump and the restore steps.
"""
from __future__ import annotations

import ctypes
import ctypes.wintypes as w
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILT = ROOT / "build" / "x64-release" / "Silkroad" / "Launcher" / "app" / "Release" / "Silkroad.exe"
CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
PROBE = CLIENT / "Silkroad_probe.exe"
STAGING = CLIENT / "TempPath"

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


def press_ok(hwnd: int) -> None:
    def cb(child, _lp):
        cls = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(child, cls, 64)
        if cls.value == "Button" and user32.IsWindowEnabled(child):
            label = ctypes.create_unicode_buffer(64)
            user32.GetWindowTextW(child, label, 64)
            if label.value.strip("&").lower().startswith("ok"):
                user32.SendMessageW(child, 0x00F5, 0, 0)  # BM_CLICK
        return True

    user32.EnumChildWindows(hwnd, WNDENUMPROC(cb), 0)


def pids_of(image: str) -> list[int]:
    out = subprocess.run(["tasklist", "/FI", f"IMAGENAME eq {image}", "/FO", "CSV", "/NH"],
                         capture_output=True, text=True).stdout
    pids: list[int] = []
    for line in out.splitlines():
        parts = [part.strip('"') for part in line.split('","')]
        if len(parts) >= 2 and parts[1].isdigit():
            pids.append(int(parts[1]))
    return pids


def interrupt_transfer() -> bool:
    """Freezes the running download server so the transfer stalls mid-file.

    Localhost finishes the whole payload in well under a second, so a plain
    kill can land between files; suspending first keeps the launcher inside one
    file, which is the state the failure path is about.
    """
    pids = pids_of("DownloadServer.exe")
    if not pids:
        return False
    ntdll = ctypes.WinDLL("ntdll")
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.OpenProcess.restype = ctypes.c_void_p
    kernel32.OpenProcess.argtypes = [ctypes.c_uint32, ctypes.c_int, ctypes.c_uint32]
    kernel32.CloseHandle.argtypes = [ctypes.c_void_p]
    handle = kernel32.OpenProcess(0x1F0FFF, 0, pids[0])
    if not handle:
        return False
    ntdll.NtSuspendProcess(ctypes.c_void_p(handle))
    kernel32.CloseHandle(ctypes.c_void_p(handle))
    return True


def staged_files() -> list[Path]:
    if not STAGING.exists():
        return []
    return [path for path in STAGING.rglob("*") if path.is_file()]


def launch(probe: Path) -> subprocess.Popen | None:
    """Starts the launcher and returns as soon as the patcher opens its staging.

    The first start after a gateway restart is known to miss the patch reply,
    so the caller retries. Sampling is 10 ms: the payload set completes in well
    under a second on localhost, so anything slower misses the window.
    """
    process = subprocess.Popen([str(probe)], cwd=str(CLIENT))
    deadline = time.time() + 20
    while time.time() < deadline:
        if STAGING.exists() and staged_files():
            print(f"staging opened, files={len(staged_files())}")
            return process
        if process.poll() is not None:
            return None
        time.sleep(0.01)
    process.kill()
    process.wait(timeout=10)
    return None


def main() -> int:
    if not BUILT.is_file():
        print("FAIL: build output missing")
        return 1
    PROBE.unlink(missing_ok=True)
    shutil.copyfile(BUILT, PROBE)

    process = None
    for attempt in range(3):
        shutil.rmtree(STAGING, ignore_errors=True)
        process = launch(PROBE)
        if process is not None:
            break
        print(f"attempt {attempt + 1}: the patch did not start, retrying")
    if process is None:
        print("FAIL: the patch never staged a file (is the version bumped?)")
        PROBE.unlink(missing_ok=True)
        return 1
    try:
        if not interrupt_transfer():
            print("FAIL: the download server was not running")
            return 1
        time.sleep(0.4)
        subprocess.run(["taskkill", "/IM", "DownloadServer.exe", "/F"], capture_output=True)

        seen: list[str] = []
        failure_text = ""
        failure_code = None
        deadline = time.time() + 60
        while time.time() < deadline:
            for hwnd in boxes(process.pid):
                text = static_text(hwnd)
                if not text or text in seen:
                    continue
                seen.append(text)
                print(f"box: {text!r}")
                if "patch" in text.lower():
                    failure_text = text
                    match = re.search(r"Error Code\((\d+)\)", text)
                    failure_code = int(match.group(1)) if match else None
                press_ok(hwnd)
            if failure_code is not None and process.poll() is not None:
                break
            time.sleep(0.15)

        exited = process.poll() is not None
        print(f"error code={failure_code} launcher exited={exited}")
        if not failure_text:
            print(f"FAIL: no patch-failure box appeared (boxes seen: {seen})")
            return 1
        if failure_code in (None, 0):
            print("FAIL: the reported error code is missing or zero")
            return 1
        if not exited:
            print("FAIL: the launcher kept running after the failure")
            return 1
    finally:
        if process.poll() is None:
            process.kill()
            process.wait(timeout=10)
        PROBE.unlink(missing_ok=True)
        shutil.rmtree(STAGING, ignore_errors=True)

    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
