"""Diagnostic: inject a synthetic 0x13F6 and measure both gauge rows.

The launcher reads a `ClientNetPatchProgress*` from the message LPARAM, so the
probe mirrors the MSVC x64 layout in the target process, posts 0x13F6 and reads
the two gauge rows back. Used while fixing the reported progress-row bug.
"""
from __future__ import annotations

import ctypes
import ctypes.wintypes as w
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILT = ROOT / "build" / "x64-release" / "Silkroad" / "Launcher" / "app" / "Release" / "Silkroad.exe"
CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
PROBE = CLIENT / "Silkroad_progress_probe.exe"
STRIP_ORIGIN = (333, 531)
GAUGE_PERCENT = (339, 537, 688, 13)
GAUGE_FILE = (339, 555, 688, 13)

user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
WNDENUMPROC = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [
        ("biSize", w.DWORD), ("biWidth", w.LONG), ("biHeight", w.LONG),
        ("biPlanes", w.WORD), ("biBitCount", w.WORD), ("biCompression", w.DWORD),
        ("biSizeImage", w.DWORD), ("biXPelsPerMeter", w.LONG),
        ("biYPelsPerMeter", w.LONG), ("biClrUsed", w.DWORD),
        ("biClrImportant", w.DWORD),
    ]


class BITMAPINFO(ctypes.Structure):
    _fields_ = [("bmiHeader", BITMAPINFOHEADER), ("bmiColors", w.DWORD * 3)]


user32.GetDC.argtypes = [w.HWND]
user32.GetDC.restype = w.HDC
user32.ReleaseDC.argtypes = [w.HWND, w.HDC]
user32.ReleaseDC.restype = ctypes.c_int
user32.GetWindowRect.argtypes = [w.HWND, ctypes.POINTER(w.RECT)]
user32.GetWindowRect.restype = w.BOOL
gdi32.CreateCompatibleDC.argtypes = [w.HDC]
gdi32.CreateCompatibleDC.restype = w.HDC
gdi32.CreateCompatibleBitmap.argtypes = [w.HDC, ctypes.c_int, ctypes.c_int]
gdi32.CreateCompatibleBitmap.restype = w.HBITMAP
gdi32.SelectObject.argtypes = [w.HDC, w.HGDIOBJ]
gdi32.SelectObject.restype = w.HGDIOBJ
gdi32.BitBlt.argtypes = [w.HDC, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                         w.HDC, ctypes.c_int, ctypes.c_int, w.DWORD]
gdi32.BitBlt.restype = w.BOOL
gdi32.GetDIBits.argtypes = [w.HDC, w.HBITMAP, w.UINT, w.UINT, ctypes.c_void_p,
                            ctypes.POINTER(BITMAPINFO), w.UINT]
gdi32.GetDIBits.restype = ctypes.c_int
gdi32.DeleteObject.argtypes = [w.HGDIOBJ]
gdi32.DeleteDC.argtypes = [w.HDC]
kernel32.OpenProcess.argtypes = [w.DWORD, w.BOOL, w.DWORD]
kernel32.OpenProcess.restype = w.HANDLE
kernel32.VirtualAllocEx.argtypes = [w.HANDLE, ctypes.c_void_p, ctypes.c_size_t,
                                    w.DWORD, w.DWORD]
kernel32.VirtualAllocEx.restype = ctypes.c_void_p
kernel32.VirtualFreeEx.argtypes = [w.HANDLE, ctypes.c_void_p, ctypes.c_size_t, w.DWORD]
kernel32.VirtualFreeEx.restype = w.BOOL
kernel32.WriteProcessMemory.argtypes = [w.HANDLE, ctypes.c_void_p, ctypes.c_void_p,
                                        ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
kernel32.WriteProcessMemory.restype = w.BOOL
kernel32.CloseHandle.argtypes = [w.HANDLE]
kernel32.CloseHandle.restype = w.BOOL
user32.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
user32.PostMessageW.restype = w.BOOL


def main_window(pid: int):
    found = []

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


def children(hwnd: int):
    out = []

    def cb(h, _lp):
        cls = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(h, cls, 64)
        rect = w.RECT()
        user32.GetWindowRect(h, ctypes.byref(rect))
        out.append((h, user32.GetDlgCtrlID(h), cls.value,
                    (rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top)))
        return True

    user32.EnumChildWindows(hwnd, WNDENUMPROC(cb), 0)
    return out


def capture_window(hwnd: int) -> tuple[int, int, bytes] | None:
    rect = w.RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(rect))
    width, height = rect.right - rect.left, rect.bottom - rect.top
    source = user32.GetDC(hwnd)
    if not source:
        return None
    mem = gdi32.CreateCompatibleDC(source)
    bitmap = gdi32.CreateCompatibleBitmap(source, width, height)
    old = gdi32.SelectObject(mem, bitmap)
    gdi32.BitBlt(mem, 0, 0, width, height, source, 0, 0, 0x00CC0020)
    info = BITMAPINFO()
    info.bmiHeader.biSize = ctypes.sizeof(BITMAPINFOHEADER)
    info.bmiHeader.biWidth = width
    info.bmiHeader.biHeight = -height
    info.bmiHeader.biPlanes = 1
    info.bmiHeader.biBitCount = 32
    info.bmiHeader.biCompression = 0
    buffer = (ctypes.c_ubyte * (width * height * 4))()
    lines = gdi32.GetDIBits(mem, bitmap, 0, height, buffer, ctypes.byref(info), 0)
    gdi32.SelectObject(mem, old)
    gdi32.DeleteObject(bitmap)
    gdi32.DeleteDC(mem)
    user32.ReleaseDC(hwnd, source)
    return (width, height, bytes(buffer)) if lines else None


def purple_columns(pixels: bytes, width: int, height: int) -> int:
    filled = 0
    for x in range(width):
        for y in range(height):
            offset = (y * width + x) * 4
            b, g, r = pixels[offset], pixels[offset + 1], pixels[offset + 2]
            if b > 60 and r > 40 and g < 150 and not (r > 200 and g > 200 and b > 200):
                filled += 1
                break
    return filled


def white_pixels(pixels: bytes, width: int, height: int) -> int:
    count = 0
    for i in range(0, width * height * 4, 4):
        b, g, r = pixels[i], pixels[i + 1], pixels[i + 2]
        if r > 200 and g > 200 and b > 200:
            count += 1
    return count


def write_struct(process, base: int, total_files: int, overall: int, completed: int,
                 current: int, dir_path: str, file_name: str) -> int:
    file_off = 72
    file_entry = bytearray(804)
    struct.pack_into("<I", file_entry, 0, 7)
    name = file_name.encode("ascii")
    path = dir_path.encode("ascii")
    file_entry[4:4 + len(name)] = name
    file_entry[264:264 + len(path)] = path
    struct.pack_into("<I", file_entry, 524, 11489280)
    file_entry[528] = 0
    struct.pack_into("<I", file_entry, 540, 0)

    blob = bytearray(72)
    struct.pack_into("<I", blob, 0, 1)
    struct.pack_into("<I", blob, 40, total_files)
    struct.pack_into("<B", blob, 44, overall)
    struct.pack_into("<I", blob, 48, completed)
    struct.pack_into("<Q", blob, 56, base + file_off)
    struct.pack_into("<B", blob, 64, current)
    data = bytes(blob) + bytes(file_entry)
    written = ctypes.c_size_t()
    if not kernel32.WriteProcessMemory(process, ctypes.c_void_p(base),
                                       ctypes.create_string_buffer(data), len(data),
                                       ctypes.byref(written)):
        raise OSError(ctypes.get_last_error(), "WriteProcessMemory")
    return base


def measure(strip_hwnd: int, label: str):
    time.sleep(0.35)
    shot = capture_window(strip_hwnd)
    if shot is None:
        print(f"{label}: capture failed")
        return
    width, height, pixels = shot
    # The strip is 700x43; the two gauge rows start at (6, 6) and (6, 24).
    for name, top in (("percent", 6), ("file", 24)):
        row = pixels  # reuse the 32bpp buffer with an offset base
        filled = purple_columns(row[top * width * 4:], width, 13)
        white = white_pixels(row[top * width * 4:], width, 13)
        print(f"{label} {name}: purple columns {filled}, white pixels {white}")


def main() -> int:
    if not BUILT.is_file():
        print("FAIL: build output missing")
        return 1
    shutil.copyfile(BUILT, PROBE)
    proc = subprocess.Popen([str(PROBE)], cwd=str(CLIENT))
    process = None
    remote = None
    try:
        time.sleep(4.5)
        hwnd = main_window(proc.pid)
        if hwnd is None:
            print("FAIL: main window not found")
            return 1
        user32.SetWindowPos(hwnd, w.HWND(-1), 0, 0, 0, 0, 0x13)
        user32.SetForegroundWindow(hwnd)
        time.sleep(0.4)
        user32.PostMessageW(hwnd, 0x13F1, 2, 0)
        time.sleep(0.8)
        user32.PostMessageW(hwnd, 0x13F5, 0, 0)
        time.sleep(0.6)
        strip = [entry for entry in children(hwnd) if entry[2] == "#32770" and entry[3][2:] == (700, 43)]
        if not strip:
            print("FAIL: strip not found")
            return 1
        strip_hwnd = strip[0][0]
        print("strip", strip[0][3])
        measure(strip_hwnd, "reset")

        ACCESS = 0x0008 | 0x0010 | 0x0020 | 0x0020
        process = kernel32.OpenProcess(0x0008 | 0x0010 | 0x0020, False, proc.pid)
        if not process:
            raise OSError(ctypes.get_last_error(), "OpenProcess")
        size = 72 + 804
        remote = kernel32.VirtualAllocEx(process, None, size, 0x3000, 0x04)
        if not remote:
            raise OSError(ctypes.get_last_error(), "VirtualAllocEx")

        write_struct(process, remote, 5, 40, 2, 50, "Data", "TESTAT.txt")
        user32.PostMessageW(hwnd, 0x13F6, 0, remote)
        measure(strip_hwnd, "multi 40/50")

        write_struct(process, remote, 5, 40, 2, 50, "", "TESTAT.txt")
        user32.PostMessageW(hwnd, 0x13F6, 0, remote)
        measure(strip_hwnd, "no-dir 40/50")

        write_struct(process, remote, 1, 10, 0, 90, "Data", "TESTAT.txt")
        user32.PostMessageW(hwnd, 0x13F6, 0, remote)
        measure(strip_hwnd, "single 10/90")
    finally:
        if remote and process:
            kernel32.VirtualFreeEx(process, remote, 0, 0x8000)
        if process:
            kernel32.CloseHandle(process)
        proc.kill()
        proc.wait(timeout=10)
        PROBE.unlink(missing_ok=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
