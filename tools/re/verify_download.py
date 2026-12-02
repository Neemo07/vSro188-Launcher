"""Runtime check of the reconstructed patch UI.

Starts a temporary copy of the built launcher in the client directory, injects
the native patch notifications and asserts:

* 0x13F1 with wParam 2 creates the strip at (0, 376, 700, 43)
* the gauges exist at spec 7 (6, 6, 688, 13) and spec 8 (6, 24, 688, 13),
  hidden until 0x13F5 reveals them
* the main-window paint from sub_4359B0 draws the white "ver %.3f" line inside
  spec 2006 (590, 49, 80, 12)
* patch.dat only covers spec 3003 (526, 345, 168, 31) once 0x13F5 sets the
  patch state to 2
* the homepage button (1001) stays visible at (540, 13, 148, 33) and paints the
  homepage variant selected by the same rand()%3 as the scene background

The pixel checks compare the captured client against every bg_*.dat variant
from Media.pk2, so they do not depend on the random background choice.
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
PROBE = CLIENT / "Silkroad_probe.exe"
STRIP_ORIGIN = (333, 531)
GAUGE_PERCENT = (339, 537, 688, 13)
GAUGE_FILE = (339, 555, 688, 13)
VERSION_RECT = (590, 49, 80, 12)
PATCH_RECT = (526, 345, 168, 31)
BACKGROUNDS = ("bg_1.dat", "bg_2.dat", "bg_3.dat")
HOMEPAGES = ("homepage_1.dat", "homepage_2.dat", "homepage_3.dat")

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
user32.SetWindowPos.argtypes = [w.HWND, w.HWND, ctypes.c_int, ctypes.c_int,
                                ctypes.c_int, ctypes.c_int, w.UINT]
user32.SetWindowPos.restype = w.BOOL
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
gdi32.CreateDIBSection.argtypes = [w.HDC, ctypes.c_void_p, w.UINT,
                                   ctypes.POINTER(ctypes.c_void_p), w.HANDLE, w.DWORD]
gdi32.CreateDIBSection.restype = w.HBITMAP
gdi32.StretchBlt.argtypes = [w.HDC, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                              w.HDC, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                              w.DWORD]
gdi32.StretchBlt.restype = w.BOOL
gdi32.DeleteObject.argtypes = [w.HGDIOBJ]
gdi32.DeleteDC.argtypes = [w.HDC]
user32.GetWindowRect.argtypes = [w.HWND, ctypes.POINTER(w.RECT)]
user32.GetWindowRect.restype = w.BOOL
user32.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
user32.PostMessageW.restype = w.BOOL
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


def children(hwnd: int) -> list[dict]:
    out: list[dict] = []

    def cb(h, _lp):
        cls = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(h, cls, 64)
        rect = w.RECT()
        user32.GetWindowRect(h, ctypes.byref(rect))
        out.append({
            "hwnd": h,
            "id": user32.GetDlgCtrlID(h),
            "class": cls.value,
            "visible": bool(user32.IsWindowVisible(h)),
            "rect": (rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top),
        })
        return True

    user32.EnumChildWindows(hwnd, WNDENUMPROC(cb), 0)
    return out


def capture_client(hwnd: int, width: int = 700, height: int = 419) -> bytes | None:
    """Read the current client-area pixels through a top-down 32bpp DIB."""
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
    return bytes(buffer) if lines else None


def decode_bmp(data: bytes) -> tuple[int, int, bytes]:
    """Decode a bottom-up 8/24bpp BMP into top-down RGB24."""
    if data[:2] != b"BM":
        raise ValueError("not a BMP")
    offset = struct.unpack_from("<I", data, 10)[0]
    header = struct.unpack_from("<I", data, 14)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    if width <= 0 or height <= 0 or bpp not in (8, 24):
        raise ValueError(f"unsupported BMP {width}x{height} {bpp}bpp")
    palette = b""
    if bpp == 8:
        entries = struct.unpack_from("<I", data, 46)[0] or 256
        base = 14 + header
        palette = b"".join(
            bytes((data[base + i * 4 + 2], data[base + i * 4 + 1], data[base + i * 4]))
            for i in range(entries))
    stride = ((width * bpp + 31) // 32) * 4
    rows = []
    for row in range(height):
        src = offset + (height - 1 - row) * stride
        if bpp == 24:
            line = bytearray(data[src:src + width * 3])
            for x in range(width):
                line[x * 3], line[x * 3 + 2] = line[x * 3 + 2], line[x * 3]
            rows.append(bytes(line))
        else:
            line = bytearray(width * 3)
            for x in range(width):
                index = data[src + x] * 3
                line[x * 3:x * 3 + 3] = palette[index:index + 3]
            rows.append(bytes(line))
    return width, height, b"".join(rows)


def load_assets() -> dict[str, tuple[tuple[int, int, bytes], bytes]]:
    sys.path.insert(0, str(ROOT / "tools" / "pk2"))
    from pk2io import Pk2  # noqa: E402

    assets: dict[str, tuple[tuple[int, int, bytes], bytes]] = {}
    with Pk2(CLIENT / "Media.pk2", CLIENT / "GFXFileManager.dll") as pk2:
        for name in BACKGROUNDS + HOMEPAGES + ("patch.dat",):
            data = pk2.read("launcher\\" + name)
            if data is None:
                raise RuntimeError(f"Media.pk2 has no launcher\\{name}")
            assets[name] = (decode_bmp(data), data)
    return assets


def match_score(pixels: bytes, background: bytes, width: int = 700, height: int = 419) -> int:
    """Sample grid mismatches so the three random backgrounds can be told apart."""
    bad = 0
    for y in range(0, height, 6):
        for x in range(0, width, 6):
            offset = (y * width + x) * 4
            source = (y * width + x) * 3
            difference = (abs(pixels[offset + 2] - background[source]) +
                          abs(pixels[offset + 1] - background[source + 1]) +
                          abs(pixels[offset] - background[source + 2]))
            if difference > 9:
                bad += 1
    return bad


def frame_mismatch(pixels: bytes, rgb: bytes, source_width: int, frame: int,
                   width: int, height: int) -> int:
    """Count pixels where a 32bpp capture differs from one RGB frame."""
    bad = 0
    left = frame * width
    for y in range(height):
        row = rgb[y * source_width * 3:(y + 1) * source_width * 3]
        for x in range(width):
            offset = (y * width + x) * 4
            source = (left + x) * 3
            difference = (abs(pixels[offset + 2] - row[source]) +
                          abs(pixels[offset + 1] - row[source + 1]) +
                          abs(pixels[offset] - row[source + 2]))
            if difference > 24:
                bad += 1
    return bad


def rect_difference(pixels: bytes, background: bytes, rect: tuple[int, int, int, int],
                    threshold: int, width: int = 700) -> int:
    left, top, rect_width, rect_height = rect
    changed = 0
    for y in range(top, top + rect_height):
        for x in range(left, left + rect_width):
            offset = (y * width + x) * 4
            source = (y * width + x) * 3
            difference = (abs(pixels[offset + 2] - background[source]) +
                          abs(pixels[offset + 1] - background[source + 1]) +
                          abs(pixels[offset] - background[source + 2]))
            if difference >= threshold:
                changed += 1
    return changed


def gdi_stretch_reference(bmp: bytes, width: int, height: int) -> bytes:
    """Reproduce CDIB::Draw: CreateDIBSection then StretchBlt into a 32bpp DIB."""
    offset = struct.unpack_from("<I", bmp, 10)[0]
    header = struct.unpack_from("<I", bmp, 14)[0]
    source_width, source_height = struct.unpack_from("<ii", bmp, 18)
    bpp = struct.unpack_from("<H", bmp, 28)[0]
    entries = struct.unpack_from("<I", bmp, 46)[0]
    if bpp == 8 and entries == 0:
        entries = 256
    stride = ((source_width * bpp + 31) // 32) * 4
    size = stride * source_height

    source_info = ctypes.create_string_buffer(ctypes.sizeof(BITMAPINFOHEADER) + entries * 4)
    source_header = BITMAPINFOHEADER.from_buffer(source_info)
    source_header.biSize = ctypes.sizeof(BITMAPINFOHEADER)
    source_header.biWidth = source_width
    source_header.biHeight = source_height
    source_header.biPlanes = 1
    source_header.biBitCount = bpp
    source_header.biCompression = 0
    source_header.biClrUsed = entries
    if entries:
        ctypes.memmove(ctypes.addressof(source_info) + ctypes.sizeof(BITMAPINFOHEADER),
                       bmp[14 + header:14 + header + entries * 4], entries * 4)
    source_bits = ctypes.c_void_p()
    source_bitmap = gdi32.CreateDIBSection(None, ctypes.cast(source_info, ctypes.c_void_p), 0,
                                           ctypes.byref(source_bits), None, 0)
    if not source_bitmap:
        raise RuntimeError("CreateDIBSection failed for the source bitmap")
    ctypes.memmove(source_bits, bmp[offset:offset + size], size)

    target_info = ctypes.create_string_buffer(ctypes.sizeof(BITMAPINFOHEADER))
    target_header = BITMAPINFOHEADER.from_buffer(target_info)
    target_header.biSize = ctypes.sizeof(BITMAPINFOHEADER)
    target_header.biWidth = width
    target_header.biHeight = -height
    target_header.biPlanes = 1
    target_header.biBitCount = 32
    target_header.biCompression = 0
    target_bits = ctypes.c_void_p()
    target_bitmap = gdi32.CreateDIBSection(None, ctypes.cast(target_info, ctypes.c_void_p), 0,
                                           ctypes.byref(target_bits), None, 0)
    if not target_bitmap:
        gdi32.DeleteObject(source_bitmap)
        raise RuntimeError("CreateDIBSection failed for the target bitmap")

    screen = user32.GetDC(None)
    source_dc = gdi32.CreateCompatibleDC(screen)
    target_dc = gdi32.CreateCompatibleDC(screen)
    old_source = gdi32.SelectObject(source_dc, source_bitmap)
    old_target = gdi32.SelectObject(target_dc, target_bitmap)
    gdi32.StretchBlt(target_dc, 0, 0, width, height, source_dc, 0, 0,
                     source_width, source_height, 0x00CC0020)
    result = ctypes.string_at(target_bits, width * height * 4)
    gdi32.SelectObject(target_dc, old_target)
    gdi32.SelectObject(source_dc, old_source)
    gdi32.DeleteDC(target_dc)
    gdi32.DeleteDC(source_dc)
    user32.ReleaseDC(None, screen)
    gdi32.DeleteObject(target_bitmap)
    gdi32.DeleteObject(source_bitmap)
    return result


def overlay_mismatch(pixels: bytes, reference: bytes,
                     rect: tuple[int, int, int, int], tolerance: int = 12) -> int:
    """Count spec-3003 pixels that differ from a GDI-rendered patch.dat plate."""
    left, top, rect_width, rect_height = rect
    mismatch = 0
    for y in range(rect_height):
        for x in range(rect_width):
            offset = ((top + y) * 700 + left + x) * 4
            other = (y * rect_width + x) * 4
            difference = (abs(pixels[offset + 2] - reference[other + 2]) +
                          abs(pixels[offset + 1] - reference[other + 1]) +
                          abs(pixels[offset] - reference[other]))
            if difference > tolerance:
                mismatch += 1
    return mismatch


def purple_columns(pixels: bytes, width: int, height: int) -> int:
    """Count gauge columns carrying the purple gauge.dat fill."""
    filled = 0
    for x in range(width):
        for y in range(height):
            offset = (y * width + x) * 4
            blue, green, red = pixels[offset], pixels[offset + 1], pixels[offset + 2]
            if blue > 60 and red > 40 and green < 150 and not (red > 200 and green > 200 and blue > 200):
                filled += 1
                break
    return filled


def caption_pixels(pixels: bytes, width: int, height: int) -> int:
    """Count white caption pixels in one gauge row."""
    count = 0
    for i in range(0, width * height * 4, 4):
        if pixels[i] > 200 and pixels[i + 1] > 200 and pixels[i + 2] > 200:
            count += 1
    return count


def inject_progress(process, base: int, total_files: int, overall: int, completed: int,
                    current: int, dir_path: str, file_name: str) -> None:
    """Mirror the MSVC x64 ClientNetPatchProgress + DownloadPatchFile layout."""
    file_off = 72
    file_entry = bytearray(804)
    struct.pack_into("<I", file_entry, 0, 7)
    name = file_name.encode("ascii")
    path = dir_path.encode("ascii")
    file_entry[4:4 + len(name)] = name
    file_entry[264:264 + len(path)] = path
    struct.pack_into("<I", file_entry, 524, 11489280)  # sizeBytes
    struct.pack_into("<I", file_entry, 540, 0)         # receivedSize
    blob = bytearray(72)
    struct.pack_into("<I", blob, 0, 1)                 # active
    struct.pack_into("<I", blob, 40, total_files)
    struct.pack_into("<B", blob, 44, overall)
    struct.pack_into("<I", blob, 48, completed)
    struct.pack_into("<Q", blob, 56, base + file_off)   # currentFile
    struct.pack_into("<B", blob, 64, current)
    data = bytes(blob) + bytes(file_entry)
    written = ctypes.c_size_t()
    if not kernel32.WriteProcessMemory(process, ctypes.c_void_p(base),
                                       ctypes.create_string_buffer(data), len(data),
                                       ctypes.byref(written)):
        raise OSError(ctypes.get_last_error(), "WriteProcessMemory")


def check_source_guards(failures: list[str]) -> None:
    """Static guards for behaviour the window tears down too fast to sample."""
    dialogs = (ROOT / "Silkroad" / "Launcher" / "app" / "Dialogs.cpp").read_text(encoding="utf-8")
    marker = "void CDownloadWindow::Complete()"
    if marker not in dialogs:
        failures.append("CDownloadWindow::Complete is missing")
    else:
        body = dialogs.split(marker, 1)[1].split("\n}", 1)[0]
        for needle in ("m_overall.SetPos(100)", "m_file.SetPos(100)"):
            if needle not in body:
                failures.append(f"complete path lost {needle}")
    if "totalFiles == 1 ? currentPercent : overallPercent" not in dialogs:
        failures.append("single-file gauge-A rule is missing")
    if 'LoadCachedAsset(files, "bitmap_g.dat"' not in dialogs:
        failures.append("patch strip bypasses the startup asset cache")
    if 'LoadCachedAsset(files, "gauge.dat"' not in dialogs:
        failures.append("gauge loads bypass the startup asset cache")
    dlg = (ROOT / "Silkroad" / "Launcher" / "app" / "BSClientDlg.cpp").read_text(encoding="utf-8")
    for asset in ('"bitmap_g.dat"', '"homepage_1.dat"', '"homepage_2.dat"', '"homepage_3.dat"'):
        if asset not in dlg:
            failures.append(f"launcher cache lost {asset}")
    if "m_files->CloseContainer()" not in dlg:
        failures.append("patch start no longer releases Media.pk2 (cache guard stale)")
    if "IEXPLORE" in dlg:
        failures.append("BSClientDlg still hardcodes IEXPLORE")


def main() -> int:
    failures: list[str] = []
    if not BUILT.is_file():
        print("FAIL: build output missing")
        return 1
    assets = load_assets()
    shutil.copyfile(BUILT, PROBE)
    proc = subprocess.Popen([str(PROBE)], cwd=str(CLIENT))
    process = None
    remote = None
    try:
        deadline = time.time() + 20.0
        hwnd = None
        while time.time() < deadline:
            hwnd = main_window(proc.pid)
            if hwnd is not None:
                break
            time.sleep(0.2)
        if hwnd is None:
            failures.append("main window not found")
        else:
            # BitBlt reads the composited screen, so lift the probe above the
            # console that started it before sampling its pixels.
            user32.SetWindowPos(hwnd, w.HWND(-1), 0, 0, 0, 0, 0x13)
            user32.SetForegroundWindow(hwnd)
            time.sleep(0.4)
            user32.PostMessageW(hwnd, 0x13F1, 2, 0)
            time.sleep(1.0)
            strip = [k for k in children(hwnd) if k["class"] == "#32770"
                     and k["rect"][2:] == (700, 43)]
            if len(strip) != 1:
                failures.append(f"expected one 700x43 strip, found {len(strip)}")
            else:
                entry = strip[0]
                if entry["rect"] != STRIP_ORIGIN + (700, 43):
                    failures.append(f"strip rect {entry['rect']} != {STRIP_ORIGIN + (700, 43)}")
                if not entry["visible"]:
                    failures.append("strip not visible after the patch notification")
                gauges = {k["id"]: k for k in children(entry["hwnd"])}
                percent = gauges.get(145)
                filegauge = gauges.get(146)
                if percent is None or filegauge is None:
                    failures.append("gauge controls 145/146 missing")
                else:
                    if percent["rect"] != GAUGE_PERCENT:
                        failures.append(f"percent gauge rect {percent['rect']} != {GAUGE_PERCENT}")
                    if filegauge["rect"] != GAUGE_FILE:
                        failures.append(f"file gauge rect {filegauge['rect']} != {GAUGE_FILE}")
                    if percent["visible"] or filegauge["visible"]:
                        failures.append("gauges visible before the first progress update")

            before = capture_client(hwnd)
            if before is None:
                failures.append("could not capture the main window pixels")
                background = None
            else:
                scored = sorted((match_score(before, assets[name][0][2]), name)
                                for name in BACKGROUNDS)
                background = assets[scored[0][1]][0][2]
                if scored[0][0] > 3000 or scored[1][0] - scored[0][0] < 600:
                    failures.append("could not identify the background variant "
                                    f"(scores {[(score, name) for score, name in scored]})")
                version = rect_difference(before, background, VERSION_RECT, 48)
                reference = gdi_stretch_reference(assets["patch.dat"][1],
                                                  PATCH_RECT[2], PATCH_RECT[3])
                pre_overlay = overlay_mismatch(before, reference, PATCH_RECT)
                if version < 24:
                    failures.append(f"version text missing in spec 2006 (differing pixels {version})")
                if pre_overlay < 1500:
                    failures.append(f"patch.dat drawn before state 2 (mismatched pixels {pre_overlay})")
                print(f"background {scored[0][1]}, version pixels {version}, "
                      f"pre-patch patch.dat mismatches {pre_overlay}")

            home = next((k for k in children(hwnd) if k["id"] == 1001), None)
            if home is None:
                failures.append("homepage button 1001 missing")
            else:
                main_rect = w.RECT()
                user32.GetWindowRect(hwnd, ctypes.byref(main_rect))
                expected_home = (main_rect.left + 540, main_rect.top + 13, 148, 33)
                if not home["visible"]:
                    failures.append("homepage button is hidden")
                if home["rect"] != expected_home:
                    failures.append(f"homepage button rect {home['rect']} != {expected_home}")
                pixels = capture_client(home["hwnd"], 148, 33)
                if pixels is None:
                    failures.append("could not capture the homepage button")
                elif background is not None:
                    variant = BACKGROUNDS.index(scored[0][1])
                    name = HOMEPAGES[variant]
                    source_width, _source_height, rgb = assets[name][0]
                    mismatch = frame_mismatch(pixels, rgb, source_width, 0, 148, 33)
                    print(f"homepage {name} frame 0 mismatches {mismatch}")
                    if mismatch > 12:
                        failures.append(f"homepage button does not match {name} "
                                        f"(mismatched pixels {mismatch})")

            user32.PostMessageW(hwnd, 0x13F5, 0, 0)
            time.sleep(0.6)
            strip = [k for k in children(hwnd) if k["class"] == "#32770"
                     and k["rect"][2:] == (700, 43)]
            if strip:
                gauges = {k["id"]: k for k in children(strip[0]["hwnd"])}
                if not all(g.get("visible") for i, g in gauges.items() if i in (145, 146)):
                    failures.append("0x13F5 did not reveal both gauges")
            after = capture_client(hwnd)
            if after is not None and background is not None:
                reference = gdi_stretch_reference(assets["patch.dat"][1],
                                                  PATCH_RECT[2], PATCH_RECT[3])
                mismatch = overlay_mismatch(after, reference, PATCH_RECT)
                print(f"post-patch patch.dat mismatches {mismatch}")
                if mismatch > 120:
                    failures.append(f"spec 3003 does not match patch.dat (mismatched pixels {mismatch})")

            if strip:
                # 0x13F6 carries a ClientNetPatchProgress*; build the same blob in
                # the probe process and read both gauge rows back from the strip.
                strip_hwnd = strip[0]["hwnd"]
                reset = capture_client(strip_hwnd, 700, 43)
                if reset is None:
                    failures.append("could not capture the progress strip")
                else:
                    rows = {}
                    for name, top in (("percent", 6), ("file", 24)):
                        row = reset[top * 700 * 4:]
                        rows[name] = purple_columns(row, 700, 13)
                    print(f"reset gauge fills {rows}")
                    if rows["percent"] > 20 or rows["file"] > 20:
                        failures.append(f"gauges not empty after 0x13F5 ({rows})")

                    process = kernel32.OpenProcess(0x8 | 0x10 | 0x20, False, proc.pid)
                    if not process:
                        failures.append("OpenProcess failed for the gauge injection")
                    else:
                        remote = kernel32.VirtualAllocEx(process, None, 72 + 804, 0x3000, 0x04)
                        if not remote:
                            failures.append("VirtualAllocEx failed for the gauge injection")
                        else:
                            inject_progress(process, remote, 5, 40, 2, 50, "Data", "TESTAT.txt")
                            user32.PostMessageW(hwnd, 0x13F6, 0, remote)
                            time.sleep(0.35)
                            multi = capture_client(strip_hwnd, 700, 43)
                            if multi is None:
                                failures.append("could not capture the multi-file gauge state")
                            else:
                                percent_fill = purple_columns(multi[6 * 700 * 4:], 700, 13)
                                file_fill = purple_columns(multi[24 * 700 * 4:], 700, 13)
                                caption = caption_pixels(multi[24 * 700 * 4:], 700, 13)
                                print(f"multi 40/50 fills {percent_fill}/{file_fill}, caption pixels {caption}")
                                if not 270 <= percent_fill <= 296:
                                    failures.append(f"overall gauge fill {percent_fill} != ~40%")
                                if not 335 <= file_fill <= 366:
                                    failures.append(f"file gauge fill {file_fill} != ~50%")

                                inject_progress(process, remote, 5, 40, 2, 50, "", "TESTAT.txt")
                                user32.PostMessageW(hwnd, 0x13F6, 0, remote)
                                time.sleep(0.35)
                                no_dir = capture_client(strip_hwnd, 700, 43)
                                if no_dir is None:
                                    failures.append("could not capture the caption variant")
                                else:
                                    no_dir_caption = caption_pixels(no_dir[24 * 700 * 4:], 700, 13)
                                    print(f"no-dir caption pixels {no_dir_caption}")
                                    if abs(no_dir_caption - caption) < 40:
                                        failures.append("file caption ignores dirPath")

                                inject_progress(process, remote, 1, 10, 0, 90, "Data", "TESTAT.txt")
                                user32.PostMessageW(hwnd, 0x13F6, 0, remote)
                                time.sleep(0.35)
                                single = capture_client(strip_hwnd, 700, 43)
                                if single is None:
                                    failures.append("could not capture the single-file gauge state")
                                else:
                                    single_fill = purple_columns(single[6 * 700 * 4:], 700, 13)
                                    print(f"single 10/90 overall fill {single_fill}")
                                    if not 610 <= single_fill <= 645:
                                        failures.append(f"single-file overall gauge {single_fill} != ~90%")
    finally:
        if remote and process:
            kernel32.VirtualFreeEx(process, remote, 0, 0x8000)
        if process:
            kernel32.CloseHandle(process)
        proc.kill()
        proc.wait(timeout=10)
        PROBE.unlink(missing_ok=True)

    check_source_guards(failures)

    findings = (ROOT / "findings.md").read_text(encoding="utf-8")
    for marker in ("sub_43E8D0", "sub_440B80", "sub_440EC0", "sub_445A00",
                   "sub_445E00", "sub_441060", "sub_43E740", "sub_440380",
                   "sub_4359B0", "sub_437C70"):
        if marker not in findings:
            failures.append(f"findings.md does not record {marker}")

    print(f"checked patch UI, {len(failures)} failures")
    for failure in failures:
        print("FAIL:", failure)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
