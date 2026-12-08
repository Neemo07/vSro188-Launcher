"""Live proof of the Taiwan agreement gate (`CAgreement`, dialog 197).

The gate only runs when `type.txt` names the Taiwan service, and this client
ships `Country = "Vietnam"`, so the branch is dead code here. The verifier
therefore switches the archive to Taiwan for the duration of the run, drives
the real dialog through its message handling, and restores the archive in a
`finally` block. It asserts the reference's three rules:

* `BSClientApp.cpp:57-65`: the gate appears before the launcher window and the
  run is aborted unless it is accepted.
* `Agreement.cpp:33-49`: the two check boxes start clear and exclude each other.
* `Agreement.cpp:61`: the launcher only continues on `IDOK` with the agree box
  checked, so OK while disabled or after declining must not accept.

Exit code 0 means every check passed.
"""
from __future__ import annotations

import ctypes
import ctypes.wintypes as w
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILT = ROOT / "build" / "x64-release" / "Silkroad" / "Launcher" / "app" / "Release" / "Silkroad.exe"
CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
PROBE = CLIENT / "Silkroad_probe.exe"
ARCHIVE = CLIENT / "Media.pk2"
BACKUP = Path(r"C:\Users\ImPro\AppData\Local\Temp\opencode\Media.pk2.agreement.bak")
TYPE_PATH = "type.txt"
TAIWAN_TYPE = b'Language = "English"\r\nCountry = "Taiwan" \r\nGameType = "Silkroad_TestIn"'

ID_AGREE = 1027
ID_DECLINE = 1028
ID_OK = 1

user32 = ctypes.WinDLL("user32")
BM_CLICK = 0x00F5
BM_GETCHECK = 0x00F0
BM_SETCHECK = 0x00F1
BST_CHECKED = 1
WM_CLOSE = 0x0010
WNDENUMPROC = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)

_failures = 0


def check(condition: bool, label: str) -> None:
    global _failures
    print(("ok   " if condition else "FAIL ") + label)
    if not condition:
        _failures += 1


def kill(name: str) -> None:
    subprocess.run(["taskkill", "/F", "/IM", name], capture_output=True)


def windows(pid: int) -> list[tuple[int, str, str]]:
    rows: list[tuple[int, str, str]] = []

    def cb(hwnd, _lp):
        owner = w.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid:
            cls = ctypes.create_unicode_buffer(256)
            user32.GetClassNameW(hwnd, cls, 256)
            title = ctypes.create_unicode_buffer(256)
            user32.GetWindowTextW(hwnd, title, 256)
            rows.append((int(hwnd), cls.value, title.value))
        return True

    user32.EnumWindows(WNDENUMPROC(cb), 0)
    return rows


def find_gate(pid: int, timeout: float = 40.0) -> int | None:
    """The gate is the only dialog whose title does not name the launcher."""
    deadline = time.time() + timeout
    while time.time() < deadline:
        for hwnd, cls, title in windows(pid):
            if cls == "#32770" and title and "Launcher" not in title:
                return hwnd
        time.sleep(0.05)
    return None


def control(hwnd: int, cid: int) -> int:
    return int(user32.GetDlgItem(hwnd, cid))


def checked(hwnd: int, cid: int) -> int:
    return int(user32.SendMessageW(control(hwnd, cid), BM_GETCHECK, 0, 0))


def is_enabled(hwnd: int, cid: int) -> bool:
    handle = control(hwnd, cid)
    return bool(handle) and bool(user32.IsWindowEnabled(handle))


def click(hwnd: int, cid: int) -> None:
    user32.SendMessageW(control(hwnd, cid), BM_CLICK, 0, 0)


def write_type(body: bytes) -> bool:
    """Rewrite type.txt inside the archive, backing the whole file up first."""
    sys.path.insert(0, str(ROOT / "tools" / "pk2"))
    from pk2io import Pk2  # noqa: PLC0415

    if not BACKUP.is_file():
        shutil.copyfile(ARCHIVE, BACKUP)
    with Pk2(str(ARCHIVE)) as archive:
        archive.reopen(True)
        archive.write(TYPE_PATH, body)
        return archive.read(TYPE_PATH) == body


def restore_archive() -> bool:
    if BACKUP.is_file():
        shutil.copyfile(BACKUP, ARCHIVE)
        return not BACKUP.is_file() or ARCHIVE.stat().st_size == BACKUP.stat().st_size
    return True


def main() -> int:
    if not BUILT.is_file():
        print(f"FAIL: the release launcher is missing at {BUILT}")
        return 1
    for name in ("Silkroad.exe", "Silkroad_probe.exe"):
        kill(name)

    check(write_type(TAIWAN_TYPE), "the archive was switched to the Taiwan service")
    PROBE.write_bytes(BUILT.read_bytes())
    process = subprocess.Popen([str(PROBE)], cwd=str(CLIENT))
    try:
        gate = find_gate(process.pid)
        check(gate is not None, "the gate appeared before the launcher window")
        if gate is None:
            return 1

        check(checked(gate, ID_AGREE) == 0 and checked(gate, ID_DECLINE) == 0,
              "both check boxes start clear")
        check(not is_enabled(gate, ID_OK), "the OK button starts disabled")

        click(gate, ID_OK)
        time.sleep(0.3)
        check(process.poll() is None and bool(user32.IsWindow(gate)),
              "OK on the disabled button leaves the gate open")

        click(gate, ID_DECLINE)
        time.sleep(0.2)
        check(checked(gate, ID_AGREE) == 0, "declining leaves the agree box clear")
        check(is_enabled(gate, ID_OK), "declining enables OK")
        click(gate, ID_OK)
        time.sleep(0.4)
        check(bool(user32.IsWindow(gate)), "OK after declining does not accept the gate")

        click(gate, ID_AGREE)
        time.sleep(0.2)
        check(checked(gate, ID_AGREE) == 1, "agreeing checks the agree box")
        check(checked(gate, ID_DECLINE) == 0, "agreeing leaves the decline box clear")
        click(gate, ID_OK)
        time.sleep(0.6)
        check(not user32.IsWindow(gate), "OK after agreeing closes the gate")

        launcher_seen = False
        deadline = time.time() + 25
        while time.time() < deadline and process.poll() is None and not launcher_seen:
            launcher_seen = any(cls == "#32770" and "Launcher" in title
                                for _hwnd, cls, title in windows(process.pid))
            if not launcher_seen:
                time.sleep(0.1)
        check(launcher_seen, "the launcher window opens once the gate is accepted")
    finally:
        try:
            for hwnd, _cls, _title in windows(process.pid):
                user32.PostMessageW(hwnd, WM_CLOSE, 0, 0)
            process.wait(timeout=10)
        except Exception:
            process.kill()
        kill("Silkroad_probe.exe")
        PROBE.unlink(missing_ok=True)
        check(restore_archive(), "the archive was restored to its original type.txt")

    print(f"failures={_failures}")
    return 1 if _failures else 0


if __name__ == "__main__":
    sys.exit(main())
