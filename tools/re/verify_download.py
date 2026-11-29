"""Runtime check of the reconstructed download strip.

Starts a temporary copy of the built launcher in the client directory, injects
the native patch notifications and asserts the spec-2 strip and its two gauge
controls (sub_43E8D0 / sub_440B80 / sub_43E740):

* 0x13F1 with wParam 2 creates the strip at (0, 376, 700, 43)
* the gauges exist at spec 7 (6, 6, 688, 13) and spec 8 (6, 24, 688, 13),
  hidden until 0x13F5 reveals them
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
STRIP_ORIGIN = (333, 531)
GAUGE_PERCENT = (339, 537, 688, 13)
GAUGE_FILE = (339, 555, 688, 13)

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

            user32.PostMessageW(hwnd, 0x13F5, 0, 0)
            time.sleep(0.6)
            strip = [k for k in children(hwnd) if k["class"] == "#32770"
                     and k["rect"][2:] == (700, 43)]
            if strip:
                gauges = {k["id"]: k for k in children(strip[0]["hwnd"])}
                if not all(g.get("visible") for i, g in gauges.items() if i in (145, 146)):
                    failures.append("0x13F5 did not reveal both gauges")
    finally:
        proc.kill()
        proc.wait(timeout=10)
        PROBE.unlink(missing_ok=True)

    findings = (ROOT / "findings.md").read_text(encoding="utf-8")
    for marker in ("sub_43E8D0", "sub_440B80", "sub_440EC0", "sub_445A00",
                   "sub_445E00", "sub_441060", "sub_43E740", "sub_440380"):
        if marker not in findings:
            failures.append(f"findings.md does not record {marker}")

    print(f"checked download strip, {len(failures)} failures")
    for failure in failures:
        print("FAIL:", failure)
    return 1 if failures else 0

if __name__ == "__main__":
    sys.exit(main())
