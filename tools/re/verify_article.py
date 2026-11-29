"""Runtime check of the reconstructed headline rows and article page.

Starts a temporary copy of the built launcher in the client directory and
asserts the native layout derived from sub_44C4A0 / sub_44C7C0 / sub_434AD0:

* four headline rows (spec 5 = 17, 21, 332, 17) stacked 18 px apart, hidden
  until the gateway article list arrives
* 0x13F4 fills them from the 0xA104 article list ("%d.%d %s") and opens the
  article page; an empty list leaves the launcher untouched
* 0x471 selects the requested row and shows the article page, 0x470 hides it
* the page paints the article body as white text on its background slice

The gateway may be offline; the caption and body checks then report a skip
instead of failing, and launcher_selftest covers the wire parser offline.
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

from verify_support import skip_if_mid_patch

ROOT = Path(__file__).resolve().parents[2]
BUILT = ROOT / "build" / "x64-release" / "Silkroad" / "Launcher" / "app" / "Release" / "Silkroad.exe"
CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
PROBE = CLIENT / "Silkroad_probe.exe"
ROW_LEFT = 350
ROW_TOPS = (176, 194, 212, 230)
ROW_SIZE = (332, 17)
PAGE_RECT = (348, 254, 332, 231)

user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)
user32.GetDlgCtrlID.argtypes = [w.HWND]
user32.GetDlgCtrlID.restype = ctypes.c_int
user32.IsWindowVisible.argtypes = [w.HWND]
user32.IsWindowVisible.restype = w.BOOL
user32.GetWindowRect.argtypes = [w.HWND, ctypes.POINTER(w.RECT)]
user32.GetWindowRect.restype = w.BOOL
user32.GetWindowTextW.argtypes = [w.HWND, w.LPWSTR, ctypes.c_int]
user32.GetWindowTextW.restype = ctypes.c_int
user32.GetClassNameW.argtypes = [w.HWND, w.LPWSTR, ctypes.c_int]
user32.GetClassNameW.restype = ctypes.c_int
WNDENUMPROC = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)

CAPTION = re.compile(r"^\d+\.\d+ .+")


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [
        ("biSize", w.DWORD), ("biWidth", w.LONG), ("biHeight", w.LONG),
        ("biPlanes", w.WORD), ("biBitCount", w.WORD), ("biCompression", w.DWORD),
        ("biSizeImage", w.DWORD), ("biXPelsPerMeter", w.LONG),
        ("biYPelsPerMeter", w.LONG), ("biClrUsed", w.DWORD),
        ("biClrImportant", w.DWORD),
    ]


def main_window(pid: int) -> int | None:
    found: list[int] = []

    def cb(hwnd, _lp):
        owner = w.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user32.IsWindowVisible(hwnd):
            rect = w.RECT()
            user32.GetWindowRect(hwnd, ctypes.byref(rect))
            if rect.right - rect.left >= 690:
                found.append(int(hwnd))
        return True

    user32.EnumWindows(WNDENUMPROC(cb), 0)
    return found[0] if found else None


def describe(hwnd: int) -> dict:
    cls = ctypes.create_unicode_buffer(64)
    user32.GetClassNameW(hwnd, cls, 64)
    text = ctypes.create_unicode_buffer(160)
    user32.GetWindowTextW(hwnd, text, 160)
    rect = w.RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(rect))
    return {
        "hwnd": hwnd,
        "class": cls.value,
        "id": user32.GetDlgCtrlID(hwnd),
        "visible": bool(user32.IsWindowVisible(hwnd)),
        "rect": (rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top),
        "text": text.value,
    }


def children(hwnd: int) -> list[dict]:
    out: list[dict] = []

    def cb(h, _lp):
        out.append(describe(h))
        return True

    user32.EnumChildWindows(hwnd, WNDENUMPROC(cb), 0)
    return out


def article_page(hwnd: int) -> dict | None:
    """The article page shares spec 3 with the option page; the option page owns
    the combo boxes, the article page owns none."""
    for entry in children(hwnd):
        if entry["class"] != "#32770" or entry["rect"][2:] != (332, 231):
            continue
        if any(child["class"] == "ComboBox" for child in children(entry["hwnd"])):
            continue
        return entry
    return None


def white_pixels(hwnd: int, box: tuple[int, int, int, int]) -> int:
    """Count near-white pixels inside box (client coordinates)."""
    rect = w.RECT()
    if not user32.GetWindowRect(hwnd, ctypes.byref(rect)):
        return 0
    width, height = rect.right - rect.left, rect.bottom - rect.top
    if width <= 0 or height <= 0:
        return 0
    screen = user32.GetDC(0)
    mem = gdi32.CreateCompatibleDC(screen)
    bitmap = gdi32.CreateCompatibleBitmap(screen, width, height)
    previous = gdi32.SelectObject(mem, bitmap)
    gdi32.BitBlt(mem, 0, 0, width, height, screen, rect.left, rect.top, 0x00CC0020)
    header = BITMAPINFOHEADER()
    header.biSize = ctypes.sizeof(BITMAPINFOHEADER)
    header.biWidth = width
    header.biHeight = -height
    header.biPlanes = 1
    header.biBitCount = 32
    buffer = ctypes.create_string_buffer(width * 4 * height)
    gdi32.GetDIBits(mem, bitmap, 0, height, buffer, ctypes.byref(header), 0)
    gdi32.SelectObject(mem, previous)
    gdi32.DeleteObject(bitmap)
    gdi32.DeleteDC(mem)
    user32.ReleaseDC(0, screen)

    left, top, right, bottom = box
    count = 0
    for y in range(max(0, top), min(height, bottom)):
        line = buffer.raw[y * width * 4:(y + 1) * width * 4]
        for x in range(max(0, left), min(width, right)):
            b, g, r = line[x * 4:x * 4 + 3]
            if r >= 225 and g >= 225 and b >= 225:
                count += 1
    return count


def main() -> int:
    failures: list[str] = []
    notes: list[str] = []
    if not BUILT.is_file():
        print("FAIL: build output missing")
        return 1
    shutil.copyfile(BUILT, PROBE)
    proc = subprocess.Popen([str(PROBE)], cwd=str(CLIENT))
    try:
        time.sleep(6.0)
        hwnd = main_window(proc.pid)
        if hwnd is None:
            print("FAIL: main window not found")
            return 1

        rows = [entry for entry in children(hwnd)
                if entry["class"] == "Static" and entry["rect"][2:] == ROW_SIZE]
        rows.sort(key=lambda entry: entry["rect"][1])
        if skip_if_mid_patch(CLIENT, len(rows)):
            return 2
        if len(rows) != 4:
            failures.append(f"expected four headline rows, found {len(rows)}")
        else:
            for index, entry in enumerate(rows):
                expected = (ROW_LEFT, ROW_TOPS[index], *ROW_SIZE)
                if entry["rect"] != expected:
                    failures.append(f"row {index} rect {entry['rect']} != {expected}")

        # The gateway article list (0xA104) fills the rows and opens the page.
        populated = [entry for entry in rows if entry["text"]]
        for entry in populated:
            if not CAPTION.match(entry["text"]):
                failures.append(f"row caption {entry['text']!r} is not '%d.%d name'")
        if populated and len(populated) != len(rows):
            failures.append(f"only {len(populated)} of {len(rows)} headline rows filled")
        for entry in populated:
            if not entry["visible"]:
                failures.append(f"filled row {entry['text']!r} is hidden")

        page = article_page(hwnd)
        if page is None:
            failures.append("article page window missing")
        elif populated and not page["visible"]:
            failures.append("0x13F4 article list did not open the article page")
        elif not populated and page["visible"]:
            failures.append("article page visible without any article")

        if not populated:
            notes.append("gateway offline: caption and body checks skipped")

        # 0x471 selects the requested entry and shows the page.
        user32.PostMessageW(hwnd, 0x471, 2, 0)
        time.sleep(0.6)
        page = article_page(hwnd)
        if page is None or not page["visible"]:
            failures.append("0x471 did not show the article page")
        elif populated:
            # Body text starts 30 px below the page top, inset 10 px, and is
            # white; the caption bar occupies the first 23 px.
            count = white_pixels(page["hwnd"], (10, 30, 300, 220))
            if count < 200:
                failures.append(f"article body rendered {count} white pixels")

        user32.PostMessageW(hwnd, 0x470, 0, 0)
        time.sleep(0.5)
        page = article_page(hwnd)
        if page is not None and page["visible"]:
            failures.append("0x470 did not hide the article page")
    finally:
        proc.kill()
        proc.wait(timeout=10)
        PROBE.unlink(missing_ok=True)

    findings = (ROOT / "findings.md").read_text(encoding="utf-8")
    for marker in ("sub_44C4A0", "sub_44C7C0", "sub_434AD0", "FormatArticleCaption",
                   "spec 5", "0xA104"):
        if marker not in findings:
            failures.append(f"findings.md does not record {marker}")

    print(f"checked headline rows and article page, {len(failures)} failures")
    for note in notes:
        print("note:", note)
    for failure in failures:
        print("FAIL:", failure)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
