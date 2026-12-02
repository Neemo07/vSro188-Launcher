"""Prove the Launcher Studio asset pipeline (PRD phase 34 / M1).

Runs the zero-warning build gate, the StudioSelftest binary (BMP golden
vectors, frame slicing, conversion, throwaway-archive round-trip through the
shipped GFXFileManager.dll), the `--check` inventory of the shipped Media.pk2
against pinned asset facts, and a window smoke test of the asset browser.

    python tools/re/verify_launcher_studio.py
"""
from __future__ import annotations

import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
STUDIO = ROOT / "Silkroad" / "LauncherStudio"
APP = STUDIO / "LauncherStudio" / "bin" / "Release" / "net8.0-windows" / "LauncherStudio.exe"
SELFTEST = STUDIO / "StudioSelftest" / "bin" / "Release" / "net8.0-windows" / "StudioSelftest.exe"
ARCHIVE = Path(r"C:\Users\ImPro\Downloads\Client\Media.pk2")
sys.path.insert(0, str(ROOT / "tools" / "pk2"))

# Pinned facts for representative assets, read from the shipped archive:
# name -> (bytes, width, height, bpp, frames, direction)
PINNED = {
    "bg_1.dat": (879956, 700, 419, 24, 1, "single"),
    "start.dat": (16196, 501, 30, 8, 3, "horizontal"),
    "homepage_1.dat": (15728, 444, 33, 8, 3, "horizontal"),
    "gauge.dat": (7232, 684, 9, 8, 1, "single"),
    "bitmap_g.dat": (90356, 700, 43, 24, 1, "single"),
    "new_scroll_down.dat": (2276, 20, 60, 8, 3, "vertical"),
    "soundbox.dat": (1876, 40, 20, 8, 2, "horizontal"),
    "division_select.dat": (1056, 15, 15, 8, 1, "single"),
    "update_focus.dat": (5716, 332, 17, 8, 1, "single"),
}

# The 24 names the C++ launcher preloads (kLauncherAssets in BSClientDlg.cpp).
K_LAUNCHER_ASSETS = [
    "start.dat", "option.dat", "exit.dat", "guide.dat", "movie.dat",
    "bg_1.dat", "bg_2.dat", "bg_3.dat", "patch.dat", "window_update.dat",
    "window_option.dat", "window_close.dat", "soundbox.dat", "config_box.dat",
    "config_graphic.dat", "config_resolution.dat", "config_bright.dat",
    "gauge.dat", "update_focus.dat", "update_select.dat",
    "homepage_1.dat", "homepage_2.dat", "homepage_3.dat", "bitmap_g.dat",
]


def run(command: list[str], timeout: float = 600) -> subprocess.CompletedProcess:
    return subprocess.run(command, capture_output=True, text=True,
                          encoding="utf-8", errors="replace", timeout=timeout)


def main() -> int:
    failures: list[str] = []

    build = run(["dotnet", "build", str(STUDIO), "-c", "Release", "-warnaserror"])
    if build.returncode != 0:
        failures.append(f"dotnet build failed:\n{build.stdout[-2000:]}")

    if not SELFTEST.is_file():
        failures.append(f"StudioSelftest is not built: {SELFTEST}")
    else:
        test = run([str(SELFTEST)])
        if test.returncode != 0 or "all ok" not in test.stdout:
            failures.append(f"StudioSelftest failed (exit {test.returncode}):\n"
                            f"{test.stdout.strip()}")
        else:
            print(test.stdout.strip())

    if not APP.is_file():
        failures.append(f"LauncherStudio is not built: {APP}")
    elif not ARCHIVE.is_file():
        failures.append(f"client archive missing: {ARCHIVE}")
    else:
        check = run([str(APP), "--check", str(ARCHIVE)])
        if check.returncode != 0:
            failures.append(f"--check exited {check.returncode}: {check.stderr.strip()}")
        else:
            try:
                report = json.loads(check.stdout)
            except json.JSONDecodeError as exc:
                failures.append(f"--check did not print JSON: {exc}")
            else:
                failures += check_inventory(report)

    if APP.is_file():
        failures += check_selfcheck()
        failures += check_packselfcheck()
        failures += check_render()
        failures += check_window()

    for failure in failures:
        print(f"FAIL: {failure}")
    if failures:
        print(f"failures={len(failures)}")
        return 1
    print("Launcher Studio asset pipeline verified")
    return 0


def check_inventory(report: dict) -> list[str]:
    failures: list[str] = []
    assets = {entry["name"]: entry for entry in report["assets"]}
    missing = [name for name in K_LAUNCHER_ASSETS if name not in assets]
    if missing:
        failures.append(f"--check does not report {missing}")
    absent = [name for name in K_LAUNCHER_ASSETS
              if name in assets and not assets[name]["present"]]
    if absent:
        failures.append(f"shipped archive is missing {absent}")
    for name, expected in PINNED.items():
        entry = assets.get(name)
        if entry is None:
            continue
        got = (entry["bytes"], entry["width"], entry["height"], entry["bpp"],
               entry["frames"], entry["direction"])
        if got != expected:
            failures.append(f"{name} is {got}, expected {expected}")
    extra = [name for name, entry in assets.items() if not entry["known"]]
    print(f"inventory: {len(assets)} assets, {len(extra)} extra: {extra}")
    return failures


def check_selfcheck() -> list[str]:
    """The in-app edit pipeline: apply a synthetic image to start.dat."""
    result = run([str(APP), "--selfcheck", str(ARCHIVE)])
    if result.returncode != 0:
        return [f"--selfcheck exited {result.returncode}: {result.stderr.strip()}"]
    try:
        report = json.loads(result.stdout)
    except json.JSONDecodeError as exc:
        return [f"--selfcheck did not print JSON: {exc}"]
    if not report.get("size_bpp_palette_kept"):
        return [f"--selfcheck lost the native layout: {report}"]
    if not report.get("frames_slice"):
        return [f"--selfcheck cannot slice the edited strip: {report}"]
    print(f"selfcheck: {report['asset']} {report['native']} -> "
          f"{report['edited_bytes']} bytes, layout kept")
    return []


def check_packselfcheck() -> list[str]:
    """Pack with backup, fresh-handle verify, restore and export, end to end."""
    result = run([str(APP), "--packselfcheck"])
    if result.returncode != 0:
        return [f"--packselfcheck exited {result.returncode}: {result.stderr.strip()}"]
    try:
        report = json.loads(result.stdout)
    except json.JSONDecodeError as exc:
        return [f"--packselfcheck did not print JSON: {exc}"]
    if not report.get("verified") or not report.get("restored_byte_exact"):
        return [f"--packselfcheck failed: {report}"]
    if report.get("backup") != "Media.pk2.launcher_assets.json":
        return [f"--packselfcheck wrote an unexpected backup name: {report}"]
    print(f"packselfcheck: wrote {report['written']}, verified and restored byte-exact")
    return []


def check_render() -> list[str]:
    """The mock paints the archive's own assets at the native rectangles."""
    import pk2io

    failures: list[str] = []
    with tempfile.TemporaryDirectory() as directory:
        renders = {
            "main": ("main", 1, 100),
            "download": ("download", 1, 100),
        }
        pages = {}
        for name, (page, variant, percent) in renders.items():
            output = Path(directory) / f"{name}.bmp"
            result = run([str(APP), "--render", str(ARCHIVE), str(output),
                          page, str(variant), str(percent)])
            if result.returncode != 0:
                failures.append(f"--render {page} failed: {result.stderr.strip()}")
                continue
            pages[name] = read_bmp(output)

        if len(pages) != len(renders):
            return failures

        with pk2io.Pk2(ARCHIVE) as pk2:
            bg = read_bmp_bytes(pk2.read("Launcher\\bg_1.dat"))
            homepage = read_bmp_bytes(pk2.read("Launcher\\homepage_1.dat"))
            option = read_bmp_bytes(pk2.read("Launcher\\option.dat"))
            patch = read_bmp_bytes(pk2.read("Launcher\\patch.dat"))
            gauge = read_bmp_bytes(pk2.read("Launcher\\gauge.dat"))

        main_image = pages["main"]
        expect_pixel(main_image, 5, 5, bg.pixel(5, 5), "main background", failures)
        expect_pixel(main_image, 545, 18, homepage.pixel(5, 5),
                     "HOME button frame", failures)
        expect_pixel(main_image, 40, 350, option.pixel(5, 2),
                     "OPTION button frame", failures)

        download_image = pages["download"]
        expect_pixel(download_image, 531, 350, patch.pixel(5, 5),
                     "patch plate", failures)
        # Gauge cell spec 7 sits at (6, 376+6); at 100% the fill stretches
        # gauge.dat (684x9) over 688x13, so canvas (16,388) samples (9,4).
        expect_pixel(download_image, 16, 388, gauge.pixel(10 * 684 // 688, 6 * 9 // 13),
                     "gauge fill", failures)
    if not failures:
        print("render: main and download pages match the archive pixels")
    return failures


def expect_pixel(image, x, y, expected, what, failures: list[str]) -> None:
    got = image.pixel(x, y)
    if got != expected:
        failures.append(f"{what} at ({x},{y}) is {got}, expected {expected}")


class BmpImage:
    """Minimal BMP reader for the pixel assertions (8/24/32bpp, BI_RGB)."""

    def __init__(self, width: int, height: int, bpp: int, data: bytes,
                 offset: int, palette: list[tuple[int, int, int]]):
        self.width = width
        self.height = height
        self.bpp = bpp
        self.data = data
        self.offset = offset
        self.palette = palette
        self.stride = (width * bpp + 31) // 32 * 4

    def pixel(self, x: int, y: int) -> tuple[int, int, int]:
        row = self.height - 1 - y  # bottom-up
        base = self.offset + row * self.stride
        if self.bpp == 8:
            index = self.data[base + x]
            entry = self.palette[index]
            return (entry[0], entry[1], entry[2])
        if self.bpp == 24:
            return (self.data[base + x * 3], self.data[base + x * 3 + 1],
                    self.data[base + x * 3 + 2])
        return (self.data[base + x * 4], self.data[base + x * 4 + 1],
                self.data[base + x * 4 + 2])


def read_bmp(path: Path) -> BmpImage:
    return read_bmp_bytes(path.read_bytes())


def read_bmp_bytes(data: bytes) -> BmpImage:
    import struct

    if data[:2] != b"BM":
        raise ValueError("not a BMP")
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    palette: list[tuple[int, int, int]] = []
    if bpp <= 8:
        entries = struct.unpack_from("<I", data, 46)[0] or (1 << bpp)
        palette = [tuple(data[54 + i * 4:54 + i * 4 + 3]) for i in range(entries)]
    return BmpImage(width, abs(height), bpp, data, offset, palette)


def check_window() -> list[str]:
    """The browser window opens on the shipped archive and closes cleanly."""
    import ctypes
    import ctypes.wintypes as wintypes

    user32 = ctypes.WinDLL("user32", use_last_error=True)
    user32.FindWindowW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR]
    user32.FindWindowW.restype = wintypes.HWND
    user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM,
                                    wintypes.LPARAM]

    process = subprocess.Popen([str(APP), "--pk2", str(ARCHIVE)],
                               stdout=subprocess.DEVNULL,
                               stderr=subprocess.DEVNULL)
    deadline = time.monotonic() + 20
    window = 0
    while time.monotonic() < deadline:
        if process.poll() is not None:
            return [f"the browser exited early with {process.returncode}"]
        window = user32.FindWindowW(None, "Silkroad Launcher Studio")
        if window:
            break
        time.sleep(0.2)
    if not window:
        process.kill()
        return ["the browser window did not appear"]
    user32.PostMessageW(window, 0x0010, 0, 0)  # WM_CLOSE
    try:
        code = process.wait(timeout=15)
    except subprocess.TimeoutExpired:
        process.kill()
        return ["the browser did not close on WM_CLOSE"]
    if code != 0:
        return [f"the browser exited with {code}"]
    print("window: the asset browser opens and closes cleanly")
    return []


if __name__ == "__main__":
    sys.exit(main())
