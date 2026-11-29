"""Runtime check of the reconstructed launcher pages.

Creates a temporary copy of the built launcher in the client directory, drives
it with the native page messages and asserts the native window layout:

* caption "Silkroad Online Launcher" (sub_455C04)
* hidden option page (id 0x9C) and article page (id 0xAC), 332x231 at (15,99)
* 0x471 shows the article page, 0x470 hides it
* command 1006 shows the option page (the one owning the runtime combos)
"""
from __future__ import annotations

import ctypes
import ctypes.wintypes as w
import shutil
import subprocess
import sys
import time
from pathlib import Path

from verify_support import skip_if_mid_patch

ROOT = Path(__file__).resolve().parents[2]
BUILT = ROOT / "build" / "x64-release" / "Silkroad" / "Launcher" / "app" / "Release" / "Silkroad.exe"
CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
PROBE = CLIENT / "Silkroad_probe.exe"
EXPECTED_TITLE = "Silkroad Online Launcher"
PAGE_ORIGIN = (348, 254)

user32 = ctypes.WinDLL("user32", use_last_error=True)
WNDENUMPROC = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)


def main_window(pid: int) -> int | None:
    found: list[int] = []

    def cb(hwnd, _lp):
        owner = w.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user32.IsWindowVisible(hwnd):
            rect = w.RECT()
            user32.GetWindowRect(hwnd, ctypes.byref(rect))
            if rect.right - rect.left >= 690:
                found.append(hwnd)
        return True

    user32.EnumWindows(WNDENUMPROC(cb), 0)
    return found[0] if found else None


def subtree(hwnd: int) -> list[tuple[int, int, str, bool]]:
    out: list[tuple[int, int, str, bool]] = []

    def cb(h, _lp):
        cls = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(h, cls, 64)
        out.append((h, user32.GetDlgCtrlID(h), cls.value, bool(user32.IsWindowVisible(h))))
        return True

    user32.EnumChildWindows(hwnd, WNDENUMPROC(cb), 0)
    return out


def pages(hwnd: int) -> list[dict]:
    found: list[dict] = []
    for h, ctrl, cls, visible in subtree(hwnd):
        if cls != "#32770":
            continue
        rect = w.RECT()
        user32.GetWindowRect(h, ctypes.byref(rect))
        if (rect.right - rect.left, rect.bottom - rect.top) != (332, 231):
            continue
        inner = subtree(h)
        found.append({
            "hwnd": h,
            "visible": visible,
            "origin": (rect.left, rect.top),
            "combos": sum(1 for entry in inner if entry[2] == "ComboBox"),
        })
    return found


def visible_pages(hwnd: int) -> list[dict]:
    return [entry for entry in pages(hwnd) if entry["visible"]]


def main() -> int:
    failures: list[str] = []
    if not BUILT.is_file():
        print("FAIL: build output missing")
        return 1
    shutil.copyfile(BUILT, PROBE)
    proc = subprocess.Popen([str(PROBE)], cwd=str(CLIENT))
    try:
        time.sleep(4.5)
        hwnd = main_window(proc.pid)
        if hwnd is None:
            failures.append("main window not found")
        else:
            title = ctypes.create_unicode_buffer(256)
            user32.GetWindowTextW(hwnd, title, 256)
            if title.value != EXPECTED_TITLE:
                failures.append(f"caption {title.value!r} != {EXPECTED_TITLE!r}")

            entries = pages(hwnd)
            if skip_if_mid_patch(CLIENT, len(entries)):
                return 2
            if len(entries) != 2:
                failures.append(f"expected two child pages, found {len(entries)}")
            for entry in entries:
                if entry["origin"] != PAGE_ORIGIN:
                    failures.append(f"child page origin {entry['origin']} != {PAGE_ORIGIN}")

            config = [entry for entry in entries if entry["combos"] >= 4]
            article = [entry for entry in entries if entry["combos"] < 4]
            if len(config) != 1 or len(article) != 1:
                failures.append("option/article pages not distinguishable by their controls")

            # A running gateway may already have pushed 0xA104, which opens the
            # article page at startup; that is native behaviour, so hide it and
            # drive the pages from a known state.
            shown = visible_pages(hwnd)
            if shown:
                if article and shown[0]["hwnd"] == article[0]["hwnd"]:
                    user32.PostMessageW(hwnd, 0x470, 0, 0)
                    time.sleep(0.6)
                if visible_pages(hwnd):
                    failures.append("child page visible before any page message")

            user32.PostMessageW(hwnd, 0x471, 1, 0)
            time.sleep(0.6)
            shown = visible_pages(hwnd)
            if len(shown) != 1 or not article or shown[0]["hwnd"] != article[0]["hwnd"]:
                failures.append("0x471 did not show the article page")

            user32.PostMessageW(hwnd, 0x470, 2, 0)
            time.sleep(0.6)
            if visible_pages(hwnd):
                failures.append("0x470 did not hide the active page")

            button = user32.GetDlgItem(hwnd, 1006)
            user32.PostMessageW(hwnd, 0x111, 1006, button)
            time.sleep(0.8)
            shown = visible_pages(hwnd)
            if len(shown) != 1 or not config or shown[0]["hwnd"] != config[0]["hwnd"]:
                failures.append("option command did not show the option page")
    finally:
        proc.kill()
        proc.wait(timeout=10)
        PROBE.unlink(missing_ok=True)

    print(f"checked launcher pages, {len(failures)} failures")
    for failure in failures:
        print("FAIL:", failure)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
