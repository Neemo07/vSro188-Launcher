"""Prove the PK2ipinput editor window shows the archive it opened.

Starts the built editor against the shipped Media.pk2, reads the status line,
the division and address lists and the three numeric fields through Win32
messages, then closes the window and requires a clean exit.  The archive is only
read, so nothing is written.

    python tools/re/verify_pk2_gui.py
"""
from __future__ import annotations

import ctypes
import ctypes.wintypes as wintypes
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "pk2"))

import pk2_editor  # noqa: E402

CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
ARCHIVE = CLIENT / "Media.pk2"
EDITOR = (ROOT / "build" / "x64-release" / "Silkroad" / "Pk2Tool" / "app" /
          "Release" / "PK2ipinput.exe")

WINDOW_CLASS = b"SilkroadPK2ipinputWindow"
WM_GETTEXT = 0x000D
WM_CLOSE = 0x0010
LB_GETCOUNT = 0x018B
LB_GETTEXT = 0x0189

ID_PATH = 100
ID_DIVISIONS = 110
ID_ADDRESSES = 120
ID_CONTENT = 130
ID_VERSION = 131
ID_PORT = 132
ID_STATUS = 150

user32 = ctypes.WinDLL("user32", use_last_error=True)
user32.FindWindowA.argtypes = [ctypes.c_char_p, ctypes.c_char_p]
user32.FindWindowA.restype = wintypes.HWND
user32.GetDlgItem.argtypes = [wintypes.HWND, ctypes.c_int]
user32.GetDlgItem.restype = wintypes.HWND
user32.SendMessageA.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM,
                                wintypes.LPARAM]
user32.SendMessageA.restype = wintypes.LPARAM
user32.PostMessageA.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM,
                                wintypes.LPARAM]
user32.PostMessageA.restype = wintypes.BOOL


def control_text(window: int, control_id: int) -> str:
    control = user32.GetDlgItem(window, control_id)
    if not control:
        return ""
    buffer = ctypes.create_string_buffer(512)
    user32.SendMessageA(control, WM_GETTEXT, len(buffer), ctypes.addressof(buffer))
    return buffer.value.decode("utf-8", "replace")


def list_items(window: int, control_id: int) -> list[str]:
    control = user32.GetDlgItem(window, control_id)
    if not control:
        return []
    count = user32.SendMessageA(control, LB_GETCOUNT, 0, 0)
    items: list[str] = []
    for index in range(max(0, int(count))):
        buffer = ctypes.create_string_buffer(512)
        user32.SendMessageA(control, LB_GETTEXT, index, ctypes.addressof(buffer))
        items.append(buffer.value.decode("utf-8", "replace"))
    return items


def pe_subsystem(path: Path) -> int:
    """IMAGE_OPTIONAL_HEADER.Subsystem: 2 is Windows GUI (no console window)."""
    data = path.read_bytes()
    if data[:2] != b"MZ" or len(data) < 0x40:
        return -1
    pe = int.from_bytes(data[0x3C:0x40], "little")
    if data[pe:pe + 4] != b"PE\0\0":
        return -1
    optional = pe + 24
    return int.from_bytes(data[optional + 0x44:optional + 0x46], "little")


def wait_for_window(process: subprocess.Popen, timeout: float) -> int:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if process.poll() is not None:
            return 0
        window = user32.FindWindowA(WINDOW_CLASS, None)
        if window:
            return window
        time.sleep(0.1)
    return 0


def main() -> int:
    failures: list[str] = []
    if not EDITOR.is_file():
        return fail([f"PK2ipinput is not built: {EDITOR}"])
    if not ARCHIVE.is_file():
        return fail([f"client archive missing: {ARCHIVE}"])
    subsystem = pe_subsystem(EDITOR)
    if subsystem != 2:
        failures.append(f"PE subsystem is {subsystem}, expected 2 (Windows GUI: "
                        f"double-clicking must not open a console)")

    state = pk2_editor.load_all(ARCHIVE)
    version = state["version"]
    port = state["port"]
    content_id = state["content_id"]
    divisions = state["divisions"]

    process = subprocess.Popen([str(EDITOR), "--pk2", str(ARCHIVE)],
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    window = wait_for_window(process, 15.0)
    if not window:
        process.kill()
        return fail([f"the editor window did not appear (exit {process.returncode})"])

    status = control_text(window, ID_STATUS)
    expected_status = (f"{ARCHIVE.name}: {len(divisions)} division(s), "
                       f"version {version}, port {port}")
    if status != expected_status:
        failures.append(f"status is {status!r}, expected {expected_status!r}")
    if control_text(window, ID_PATH) != str(ARCHIVE):
        failures.append(f"path field is {control_text(window, ID_PATH)!r}")
    for control_id, expected, label in ((ID_CONTENT, content_id, "content id"),
                                        (ID_VERSION, version, "version"),
                                        (ID_PORT, port, "port")):
        got = control_text(window, control_id)
        if got != str(expected):
            failures.append(f"{label} field is {got!r}, expected {expected}")

    names = [name for name, _ in divisions]
    if list_items(window, ID_DIVISIONS) != names:
        failures.append(f"division list is {list_items(window, ID_DIVISIONS)!r}, "
                        f"expected {names!r}")
    addresses = divisions[0][1] if divisions else []
    if list_items(window, ID_ADDRESSES) != addresses:
        failures.append(f"address list is {list_items(window, ID_ADDRESSES)!r}, "
                        f"expected {addresses!r}")

    user32.PostMessageA(window, WM_CLOSE, 0, 0)
    try:
        code = process.wait(timeout=10)
    except subprocess.TimeoutExpired:
        process.kill()
        code = None
    if code != 0:
        failures.append(f"the editor did not exit cleanly: {code}")

    if failures:
        return fail(failures)
    print(f"window: {status}")
    print(f"divisions={names} addresses={addresses}")
    print("PE subsystem=2: launching PK2ipinput opens no console window")
    print("PK2ipinput window matches the archive")
    return 0


def fail(failures: list[str]) -> int:
    for message in failures:
        print(f"FAIL: {message}")
    return 1


if __name__ == "__main__":
    sys.exit(main())
