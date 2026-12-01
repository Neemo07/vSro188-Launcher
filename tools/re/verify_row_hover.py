"""Runtime check of the headline-row hover plate.

Native ``CImgStaticWnd`` answers ``WM_MOUSEMOVE`` (0x200 -> 0x444B70) by
painting ``Launcher\\update_focus.dat`` over the row and claiming the mouse;
a move outside the row restores the background slice. IDA never defined that
handler as a function, so the behaviour is proved from the running port:

* the first move onto a populated row turns most of its 332x17 client area
  into the solid ``update_focus.dat`` plate RGB(124, 54, 27)
* the row under the pointer keeps its caption while hovered
* a move away restores the per-process background slice and drops the plate
* the other rows never show the plate

The gateway may be offline; the probe then reports a skip (exit 2) because no
row carries a caption. A mid-patch client also skips.
"""
from __future__ import annotations

import ctypes
import ctypes.wintypes as w
import json
import re
import shutil
import struct
import subprocess
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

from verify_support import skip_if_mid_patch

ROOT = Path(__file__).resolve().parents[2]
BUILT = ROOT / "build" / "x64-release" / "Silkroad" / "Launcher" / "app" / "Release" / "Silkroad.exe"
CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
PROBE = CLIENT / "Silkroad_probe.exe"
EVIDENCE = ROOT / "evidence" / "row-hover"
ROW_SIZE = (332, 17)
FOCUS_RGB = (124, 54, 27)
SELECT_RGB = (92, 143, 26)
PLATE_MIN = 0.85
NEUTRAL_CLIENT = (650, 395)
HWND_TOPMOST = ctypes.c_void_p(-1)

user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)
WNDENUMPROC = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)

user32.GetWindowThreadProcessId.argtypes = [w.HWND, ctypes.POINTER(w.DWORD)]
user32.GetClientRect.argtypes = [w.HWND, ctypes.POINTER(w.RECT)]
user32.GetClientRect.restype = w.BOOL
user32.ClientToScreen.argtypes = [w.HWND, ctypes.POINTER(w.POINT)]
user32.ClientToScreen.restype = w.BOOL
user32.GetWindowRect.argtypes = [w.HWND, ctypes.POINTER(w.RECT)]
user32.GetWindowRect.restype = w.BOOL
user32.GetClassNameW.argtypes = [w.HWND, w.LPWSTR, ctypes.c_int]
user32.GetWindowTextW.argtypes = [w.HWND, w.LPWSTR, ctypes.c_int]
user32.GetDlgCtrlID.argtypes = [w.HWND]
user32.GetDlgCtrlID.restype = ctypes.c_int
user32.IsWindowVisible.argtypes = [w.HWND]
user32.IsWindowVisible.restype = w.BOOL
user32.SetWindowPos.argtypes = [w.HWND, w.HWND, ctypes.c_int, ctypes.c_int,
                                ctypes.c_int, ctypes.c_int, w.UINT]
user32.SetWindowPos.restype = w.BOOL
user32.SetForegroundWindow.argtypes = [w.HWND]
user32.SetForegroundWindow.restype = w.BOOL
user32.SetCursorPos.argtypes = [ctypes.c_int, ctypes.c_int]
user32.SetCursorPos.restype = w.BOOL
user32.GetCursorPos.argtypes = [ctypes.POINTER(w.POINT)]
user32.GetCursorPos.restype = w.BOOL
user32.GetDC.argtypes = [w.HWND]
user32.GetDC.restype = w.HDC
user32.ReleaseDC.argtypes = [w.HWND, w.HDC]
user32.ReleaseDC.restype = ctypes.c_int
gdi32.CreateCompatibleDC.argtypes = [w.HDC]
gdi32.CreateCompatibleDC.restype = w.HDC
gdi32.CreateCompatibleBitmap.argtypes = [w.HDC, ctypes.c_int, ctypes.c_int]
gdi32.CreateCompatibleBitmap.restype = w.HBITMAP
gdi32.SelectObject.argtypes = [w.HDC, w.HGDIOBJ]
gdi32.SelectObject.restype = w.HGDIOBJ
gdi32.BitBlt.argtypes = [w.HDC, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                         w.HDC, ctypes.c_int, ctypes.c_int, w.DWORD]
gdi32.BitBlt.restype = w.BOOL
gdi32.GetDIBits.restype = ctypes.c_int
gdi32.DeleteObject.argtypes = [w.HGDIOBJ]
gdi32.DeleteObject.restype = w.BOOL
gdi32.DeleteDC.argtypes = [w.HDC]
gdi32.DeleteDC.restype = w.BOOL


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [
        ("biSize", w.DWORD), ("biWidth", w.LONG), ("biHeight", w.LONG),
        ("biPlanes", w.WORD), ("biBitCount", w.WORD), ("biCompression", w.DWORD),
        ("biSizeImage", w.DWORD), ("biXPelsPerMeter", w.LONG),
        ("biYPelsPerMeter", w.LONG), ("biClrUsed", w.DWORD),
        ("biClrImportant", w.DWORD),
    ]


gdi32.GetDIBits.argtypes = [w.HDC, w.HBITMAP, w.UINT, w.UINT, ctypes.c_void_p,
                            ctypes.POINTER(BITMAPINFOHEADER), w.UINT]
gdi32.GetDIBits.restype = ctypes.c_int


CAPTION = re.compile(r"^\d+\.\d+ .+")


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


def capture(hwnd: int, width: int, height: int) -> bytes | None:
    """Read a child window's client pixels through a top-down 32bpp DIB."""
    source = user32.GetDC(hwnd)
    if not source:
        return None
    mem = gdi32.CreateCompatibleDC(source)
    bitmap = gdi32.CreateCompatibleBitmap(source, width, height)
    if not mem or not bitmap:
        if bitmap:
            gdi32.DeleteObject(bitmap)
        if mem:
            gdi32.DeleteDC(mem)
        user32.ReleaseDC(hwnd, source)
        return None
    previous = gdi32.SelectObject(mem, bitmap)
    gdi32.BitBlt(mem, 0, 0, width, height, source, 0, 0, 0x00CC0020)
    header = BITMAPINFOHEADER()
    header.biSize = ctypes.sizeof(BITMAPINFOHEADER)
    header.biWidth = width
    header.biHeight = -height
    header.biPlanes = 1
    header.biBitCount = 32
    header.biCompression = 0
    buffer = (ctypes.c_ubyte * (width * height * 4))()
    lines = gdi32.GetDIBits(mem, bitmap, 0, height, buffer, ctypes.byref(header), 0)
    gdi32.SelectObject(mem, previous)
    gdi32.DeleteObject(bitmap)
    gdi32.DeleteDC(mem)
    user32.ReleaseDC(hwnd, source)
    return bytes(buffer) if lines else None


def colour_pixels(pixels: bytes, width: int, height: int,
                  target: tuple[int, int, int], tolerance: int = 2) -> int:
    count = 0
    target_r, target_g, target_b = target
    for y in range(height):
        line = pixels[y * width * 4:(y + 1) * width * 4]
        for x in range(width):
            b, g, r = line[x * 4:x * 4 + 3]
            if (abs(r - target_r) <= tolerance and abs(g - target_g) <= tolerance
                    and abs(b - target_b) <= tolerance):
                count += 1
    return count


def differing(left: bytes, right: bytes) -> int:
    """Count pixels whose RGB differs; GDI leaves the alpha byte undefined."""
    count = 0
    for pos in range(0, min(len(left), len(right)), 4):
        if left[pos:pos + 3] != right[pos:pos + 3]:
            count += 1
    return count


def save_bmp(path: Path, width: int, height: int, pixels: bytes) -> None:
    """Write a bottom-up 24bpp BMP so the evidence opens in any viewer."""
    stride = width * 3
    padding = (-stride) % 4
    body = bytearray()
    for y in range(height - 1, -1, -1):
        line = pixels[y * width * 4:(y + 1) * width * 4]
        for x in range(width):
            b, g, r = line[x * 4:x * 4 + 3]
            body += bytes((b, g, r))
        body += b"\x00" * padding
    header = struct.pack("<2sIHHI", b"BM", 14 + 40 + len(body), 0, 0, 54)
    info = struct.pack("<IiiHHIIiiII", 40, width, height, 1, 24, 0, len(body),
                       2835, 2835, 0, 0)
    path.write_bytes(header + info + bytes(body))


def move_cursor(x: int, y: int) -> tuple[int, int]:
    user32.SetCursorPos(int(x), int(y))
    point = w.POINT()
    user32.GetCursorPos(ctypes.byref(point))
    return point.x, point.y


def main() -> int:
    failures: list[str] = []
    if not BUILT.is_file():
        print("FAIL: build output missing")
        return 1

    origin = w.POINT()
    user32.GetCursorPos(ctypes.byref(origin))
    EVIDENCE.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(BUILT, PROBE)
    proc = subprocess.Popen([str(PROBE)], cwd=str(CLIENT))
    try:
        time.sleep(6.0)
        hwnd = main_window(proc.pid)
        if hwnd is None:
            print("FAIL: main window not found")
            return 1
        user32.SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, 0x0001 | 0x0002)
        user32.SetForegroundWindow(hwnd)
        time.sleep(0.5)

        rows = [entry for entry in children(hwnd)
                if entry["class"] == "Static" and entry["rect"][2:] == ROW_SIZE]
        rows.sort(key=lambda entry: entry["rect"][1])
        if skip_if_mid_patch(CLIENT, len(rows)):
            return 2
        visible = [entry for entry in rows if entry["visible"]]
        populated = [entry for entry in visible if CAPTION.match(entry["text"])]
        if not populated:
            print("skip: gateway offline, no headline row carries a caption")
            return 2

        def capture_entry(entry: dict) -> bytes | None:
            return capture(entry["hwnd"], entry["rect"][2], entry["rect"][3])

        def select_pixels(entry: dict, blob: bytes | None) -> int:
            if blob is None:
                return -1
            return colour_pixels(blob, entry["rect"][2], entry["rect"][3], SELECT_RGB)

        # 0x13F4 opens the article page with entry 0 selected, and sub_444E80
        # only paints update_focus.dat on an unselected row. Deselect it through
        # the real 0x471 selection path before hovering.
        prescan = {entry["hwnd"]: capture_entry(entry) for entry in populated}
        row = next((entry for entry in populated
                    if select_pixels(entry, prescan[entry["hwnd"]]) < 50), None)
        deselected = False
        if row is None:
            row = populated[0]
            next_index = (rows.index(row) + 1) % len(rows)
            user32.PostMessageW(hwnd, 0x471, next_index, 0)
            time.sleep(0.7)
            prescan[row["hwnd"]] = capture_entry(row)
            deselected = True
            if select_pixels(row, prescan[row["hwnd"]]) >= 50:
                failures.append("0x471 did not deselect the selected headline row")

        neighbours = [entry for entry in populated
                      if entry["hwnd"] != row["hwnd"]
                      and select_pixels(entry, prescan.get(entry["hwnd"])) < 50]
        row_left, row_top, row_width, row_height = row["rect"]
        centre = (row_left + row_width // 2, row_top + row_height // 2)

        neutral = w.POINT(NEUTRAL_CLIENT[0], NEUTRAL_CLIENT[1])
        user32.ClientToScreen(hwnd, ctypes.byref(neutral))
        neutral = (neutral.x, neutral.y)

        def snap() -> bytes | None:
            return capture_entry(row)

        def neighbour_snap() -> bytes | None:
            return capture_entry(neighbours[0]) if neighbours else None

        neutral_at = move_cursor(*neutral)
        time.sleep(0.5)
        hover_at = neutral_at
        leave_at = neutral_at
        before = snap()
        hovered = None
        after = None
        neighbour = None
        if before is None:
            failures.append("could not capture the row before hover")
        else:
            hover_at = move_cursor(*centre)
            time.sleep(0.5)
            hovered = snap()
            neighbour = neighbour_snap()

            leave_at = move_cursor(*neutral)
            time.sleep(0.5)
            after = snap()

        total = row_width * row_height
        before_plate = (colour_pixels(before, row_width, row_height, FOCUS_RGB)
                        if before else -1)
        hover_plate = (colour_pixels(hovered, row_width, row_height, FOCUS_RGB)
                       if hovered else -1)
        after_plate = (colour_pixels(after, row_width, row_height, FOCUS_RGB)
                       if after else -1)
        neighbour_plate = (colour_pixels(neighbour, neighbours[0]["rect"][2],
                                         neighbours[0]["rect"][3], FOCUS_RGB)
                           if neighbour else -1)
        before_select = select_pixels(row, before)
        text_pixels = total - hover_plate if hover_plate >= 0 else -1
        restored_diff = differing(before, after) if before and after else -1

        if hovered is None or after is None:
            failures.append("could not capture the row while hovered / after leave")
        else:
            if before_select > 50:
                failures.append(f"row still showed {before_select} selected-plate "
                                "pixels before hover")
            if hover_plate < total * PLATE_MIN:
                failures.append(f"hover plate covers {hover_plate}/{total} pixels, "
                                f"expected at least {int(total * PLATE_MIN)}")
            if text_pixels < 20:
                failures.append(f"hover plate kept {text_pixels} non-plate pixels, "
                                "the caption disappeared")
            if before_plate > 50:
                failures.append(f"row already showed {before_plate} plate pixels before hover")
            if after_plate > 50:
                failures.append(f"row kept {after_plate} plate pixels after the pointer left")
            if restored_diff > 20:
                failures.append(f"background restore differs from the pre-hover capture "
                                f"in {restored_diff} pixels")
            if neighbour_plate > 50:
                failures.append(f"neighbour row showed {neighbour_plate} plate pixels")

        categories = ("before", "hover", "after", "neighbour")
        blobs = (before, hovered, after, neighbour)
        for name, blob in zip(categories, blobs):
            if blob is None:
                continue
            width, height = (row_width, row_height) if name != "neighbour" else (
                neighbours[0]["rect"][2], neighbours[0]["rect"][3])
            save_bmp(EVIDENCE / f"row-{name}.bmp", width, height, blob)

        report = {
            "timestamp": datetime.now(timezone.utc).isoformat(),
            "rows": [{"id": entry["id"], "text": entry["text"],
                      "visible": entry["visible"], "rect": entry["rect"]}
                     for entry in rows],
            "row": {"id": row["id"], "text": row["text"], "rect": row["rect"]},
            "neighbour": ({"id": neighbours[0]["id"], "text": neighbours[0]["text"],
                           "rect": neighbours[0]["rect"]} if neighbours else None),
            "row_client": [row_width, row_height],
            "deselected_before_hover": deselected,
            "focus_rgb": list(FOCUS_RGB),
            "select_rgb": list(SELECT_RGB),
            "plate_pixels": {"before": before_plate, "hover": hover_plate,
                             "after": after_plate, "neighbour": neighbour_plate},
            "selected_pixels_before": before_select,
            "total_pixels": total,
            "hover_fraction": round(hover_plate / total, 4) if hover_plate >= 0 else None,
            "caption_pixels": text_pixels,
            "restored_difference": restored_diff,
            "cursor": {"start": [origin.x, origin.y], "neutral": list(neutral_at),
                       "hover": list(hover_at), "leave": list(leave_at)},
            "failures": failures,
        }
        (EVIDENCE / "report.json").write_text(json.dumps(report, indent=2) + "\n",
                                              encoding="utf-8")
    finally:
        user32.SetCursorPos(int(origin.x), int(origin.y))
        proc.kill()
        proc.wait(timeout=10)
        PROBE.unlink(missing_ok=True)

    print(f"checked headline-row hover, {len(failures)} failures")
    for failure in failures:
        print("FAIL:", failure)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
