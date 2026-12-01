"""Drive one live version-2 patch run and capture the 0x13F8 handoff.

Approved mutation: the client SV.T is lowered to 1 so the gateway re-sends the
served patch set. The launcher stages root-level files in TempPath, writes
TempPath\\Replace.pk, exits, the deployed helper moves the files, rewrites SV.T
to 2 and relaunches Silkroad.exe. The probe restores SV.T to 2 if the helper
did not, and reports the whole timeline.

Usage:
    python tools/re/probe_live_patch.py [--client DIR] [--source DIR]
                                        [--capture DIR] [--timeout SECONDS]
"""
from __future__ import annotations

import argparse
import ctypes
import ctypes.wintypes as w
import hashlib
import json
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "pk2"))
from pk2io import Pk2, decode_svt, encode_svt  # noqa: E402

CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
SOURCE = Path(r"C:\Users\ImPro\Downloads\Compressed\Server Files\Patch_Internal")
CAPTURE = ROOT / "evidence" / "live-patch-20261201"

user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)
WNDENUMPROC = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
user32.SendMessageW.restype = ctypes.c_ssize_t
user32.SendMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
WM_CLOSE = 0x0010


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
gdi32.DeleteObject.argtypes = [w.HGDIOBJ]
gdi32.DeleteDC.argtypes = [w.HDC]


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest().upper()


def set_svt(version: int) -> None:
    with Pk2(CLIENT / "Media.pk2", CLIENT / "GFXFileManager.dll") as pk2:
        pk2.reopen(writable=True)
        pk2.write("SV.T", encode_svt(version))


def svt_version_now():
    try:
        with Pk2(CLIENT / "Media.pk2", CLIENT / "GFXFileManager.dll") as pk2:
            blob = pk2.read("SV.T")
        return decode_svt(blob)
    except Exception:
        return None


def svt_version(retries: int = 120, delay: float = 0.25) -> int:
    last: Exception | None = None
    for _ in range(retries):
        try:
            with Pk2(CLIENT / "Media.pk2", CLIENT / "GFXFileManager.dll") as pk2:
                blob = pk2.read("SV.T")
            return decode_svt(blob)
        except Exception as exc:  # the launcher/helper briefly owns the archive
            last = exc
            time.sleep(delay)
    assert last is not None
    raise last


def processes(name: str) -> list[int]:
    out = subprocess.run(["tasklist", "/FI", f"IMAGENAME eq {name}", "/FO", "CSV", "/NH"],
                         capture_output=True, text=True)
    found = []
    for line in out.stdout.splitlines():
        fields = [field.strip('"') for field in line.split('","')]
        if len(fields) >= 2 and fields[0].lower() == name.lower():
            try:
                found.append(int(fields[1]))
            except ValueError:
                pass
    return found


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


def start_button_visible(pid: int):
    """ID_LAUNCHER_START (1000) visibility: hidden while patching, shown once
    the gateway accepts the client version."""
    hwnd = main_window(pid)
    if hwnd is None:
        return None
    found = []

    def cb(child, _lp):
        cls = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(child, cls, 64)
        if cls.value == "Button" and user32.GetDlgCtrlID(child) == 1000:
            found.append(bool(user32.IsWindowVisible(child)))
        return True

    user32.EnumChildWindows(hwnd, WNDENUMPROC(cb), 0)
    return found[0] if found else None


def child_snapshot(pid: int) -> list[dict]:
    """Enumerate every visible child of the launcher with its class, id and rect."""
    hwnd = main_window(pid)
    if hwnd is None:
        return []
    out = []

    def cb(child, _lp):
        if not user32.IsWindowVisible(child):
            return True
        cls = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(child, cls, 64)
        rect = w.RECT()
        user32.GetWindowRect(child, ctypes.byref(rect))
        out.append({
            "id": user32.GetDlgCtrlID(child),
            "class": cls.value,
            "rect": [rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top],
        })
        return True

    user32.EnumChildWindows(hwnd, WNDENUMPROC(cb), 0)
    return out


def capture_client(hwnd: int, width: int = 700, height: int = 419) -> bytes | None:
    """Read the launcher client area into a top-down 32bpp buffer."""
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
    buffer = (ctypes.c_ubyte * (width * height * 4))()
    lines = gdi32.GetDIBits(mem, bitmap, 0, height, buffer, ctypes.byref(info), 0)
    gdi32.SelectObject(mem, old)
    gdi32.DeleteObject(bitmap)
    gdi32.DeleteDC(mem)
    user32.ReleaseDC(hwnd, source)
    return bytes(buffer) if lines else None


def save_bmp(path: Path, pixels: bytes, width: int = 700, height: int = 419) -> None:
    """Write a top-down BGRA capture as a bottom-up 24bpp BMP."""
    stride = (width * 3 + 3) & ~3
    rows = bytearray()
    padding = b"\x00" * (stride - width * 3)
    for y in range(height - 1, -1, -1):
        for x in range(width):
            offset = (y * width + x) * 4
            rows += pixels[offset + 2:offset + 4] + pixels[offset + 1:offset + 2]
        rows += padding
    header = struct.pack("<2sIHHI", b"BM", 54 + len(rows), 0, 0, 54)
    info = struct.pack("<IiiHHIIiiII", 40, width, height, 1, 24, 0, len(rows), 0, 0, 0, 0)
    path.write_bytes(header + info + bytes(rows))


def parse_manifest(data: bytes):
    # Each stored string is u32 length followed by length+1 bytes including the
    # NUL; a zero length consumes nothing (sub_403910).
    if len(data) < 2 or data[0] != 1:
        return None
    pos = 1
    records = []
    while pos < len(data):
        flag = data[pos]
        pos += 1
        if flag == 3:
            return records if pos == len(data) else None
        if flag != 2 or pos + 4 > len(data):
            return None
        path_len = int.from_bytes(data[pos:pos + 4], "little")
        pos += 4
        if path_len + 1 > len(data) - pos:
            return None
        path = data[pos:pos + path_len]
        pos += path_len + (1 if path_len else 0)
        if pos + 4 > len(data):
            return None
        name_len = int.from_bytes(data[pos:pos + 4], "little")
        pos += 4
        if name_len + 1 > len(data) - pos:
            return None
        name = data[pos:pos + name_len]
        pos += name_len + (1 if name_len else 0)
        records.append({"path": path.decode("ascii", "replace"),
                        "name": name.decode("ascii", "replace")})
    return None


def expected_targets():
    staging = []
    final = []
    for source in sorted(SOURCE.rglob("*")):
        if not source.is_file():
            continue
        relative = source.relative_to(SOURCE)
        if relative.as_posix() == "Media/SV.T":
            continue
        if len(relative.parts) == 1:
            staging.append((source, CLIENT / "TempPath" / relative.name))
            final.append((source, CLIENT / relative.name))
        else:
            staging.append((source, CLIENT / relative))
            final.append((source, CLIENT / relative))
    return staging, final


def close_launchers(pids, timeout: float = 5.0) -> None:
    for pid in pids:
        hwnd = main_window(pid)
        if hwnd:
            user32.SendMessageW(hwnd, WM_CLOSE, 0, 0)
    deadline = time.time() + timeout
    while time.time() < deadline:
        if not [pid for pid in pids if pid in processes("Silkroad.exe")]:
            return
        time.sleep(0.2)
    for pid in pids:
        if pid in processes("Silkroad.exe"):
            subprocess.run(["taskkill", "/PID", str(pid), "/F"], capture_output=True)


def main() -> int:
    global CLIENT, SOURCE, CAPTURE

    parser = argparse.ArgumentParser()
    parser.add_argument("--client", type=Path, default=CLIENT)
    parser.add_argument("--source", type=Path, default=SOURCE)
    parser.add_argument("--capture", type=Path, default=CAPTURE)
    parser.add_argument("--timeout", type=float, default=240.0)
    args = parser.parse_args()
    CLIENT, SOURCE, CAPTURE = args.client, args.source, args.capture

    CAPTURE.mkdir(parents=True, exist_ok=True)
    for name in ("report.json", "Replace.pk"):
        stale = CAPTURE / name
        if stale.is_file():
            stale.unlink()
    for stale in CAPTURE.glob("ui-*.bmp"):
        stale.unlink()
    report = {"events": [], "manifest": None, "manifest_sha": None,
              "temp_seen": [], "svt": [], "relaunched": [],
              "ui": [], "captures": [], "gauges_seen": False, "timeout": False}
    started = time.time()

    def event(text):
        report["events"].append(f"{time.time() - started:7.2f} {text}")
        print(report["events"][-1], flush=True)

    # Closing the launcher hands off to Replacer.exe, which relaunches it; wait
    # until neither process is alive before touching Media.pk2.
    settle_start = time.time()
    while time.time() - settle_start < 3.0:
        running = processes("Silkroad.exe") + processes("Replacer.exe")
        if running:
            close_launchers(processes("Silkroad.exe"))
            for pid in processes("Replacer.exe"):
                subprocess.run(["taskkill", "/PID", str(pid), "/F"], capture_output=True)
            settle_start = time.time()
        time.sleep(0.2)
    before = svt_version()
    event(f"SV.T before = {before}")
    if before != 2:
        print("FAIL: client is not at version 2 before the run")
        return 1
    set_svt(1)
    if svt_version() != 1:
        print("FAIL: could not set SV.T to 1")
        return 1
    event("SV.T = 1, starting the launcher")

    _, final_targets = expected_targets()
    if not final_targets:
        print("FAIL: no patch targets")
        return 1
    seen_tmp = set()
    launch = subprocess.Popen([str(CLIENT / "Silkroad.exe")], cwd=str(CLIENT))
    first_pid = launch.pid
    report["first_pid"] = first_pid
    relaunched: list[int] = []
    helper_seen = False
    helper_pid = None
    helper_done_at = None
    last_svt = 1
    last_check = 0.0
    last_helper_check = 0.0
    last_ui_check = 0.0
    ui_key = None
    captures_left = 8
    state = {"manifest": None}
    deadline = started + args.timeout

    def scan_temp():
        temp = CLIENT / "TempPath"
        if not temp.is_dir():
            return
        for entry in temp.iterdir():
            if entry.name in seen_tmp:
                continue
            if entry.name == "Replace.pk":
                continue  # the watcher thread owns this record
            seen_tmp.add(entry.name)
            report["temp_seen"] = sorted(seen_tmp)
            event(f"TempPath: {entry.name} ({entry.stat().st_size} bytes)")
            if report.get("start_during_patch") is None:
                report["start_during_patch"] = start_button_visible(first_pid)

    watcher_stop = threading.Event()

    def watch_replace_pk():
        # The helper deletes Replace.pk within a few hundred milliseconds of
        # writing it, faster than the main loop's process/pk2 checks.
        while not watcher_stop.is_set():
            path = CLIENT / "TempPath" / "Replace.pk"
            try:
                if state["manifest"] is None and path.is_file():
                    data = path.read_bytes()
                    parsed = parse_manifest(data)
                    if parsed is not None:
                        state["manifest"] = parsed
                        report["manifest"] = parsed
                        report["manifest_sha"] = hashlib.sha256(data).hexdigest().upper()
                        seen_tmp.add("Replace.pk")
                        report["temp_seen"] = sorted(seen_tmp)
                        (CAPTURE / "Replace.pk").write_bytes(data)
                        event(f"captured Replace.pk {len(data)} bytes {parsed}")
            except OSError:
                pass
            time.sleep(0.002)

    watcher = threading.Thread(target=watch_replace_pk, daemon=True)
    watcher.start()

    while time.time() < deadline:
        scan_temp()

        now = time.time()
        if now - last_helper_check >= 0.05:
            last_helper_check = now
            running = processes("Replacer.exe")
            if not helper_seen and running:
                helper_seen = True
                helper_pid = running[0]
                report["helper_pid"] = helper_pid
                event(f"helper Replacer.exe started pid {helper_pid}")
            if helper_seen and helper_done_at is None and not running:
                helper_done_at = now
                event("helper Replacer.exe exited")
        if now - last_check >= 0.25:
            last_check = now
            version = svt_version_now()
            if version is not None and version != last_svt:
                last_svt = version
                report["svt"].append(version)
                event(f"SV.T now {version}")
            for pid in processes("Silkroad.exe"):
                if pid != first_pid and pid not in relaunched:
                    relaunched.append(pid)
                    report["relaunched"].append(pid)
                    event(f"relaunched launcher pid {pid}")
                    time.sleep(1.0)
                    report["start_after_relaunch"] = start_button_visible(pid)

        # Record every visible-child layout change (the 700x43 strip at
        # (0, 376) and gauge controls 145/146 only exist while patching) and
        # keep a few pixel captures of the patch window.
        if now - last_ui_check >= 0.02:
            last_ui_check = now
            snapshot = child_snapshot(first_pid)
            key = tuple((entry["id"], entry["class"], tuple(entry["rect"]))
                        for entry in snapshot)
            if key != ui_key:
                ui_key = key
                report["ui"].append({"t": round(now - started, 2), "children": snapshot})
                if any(entry["id"] in (145, 146) for entry in snapshot):
                    report["gauges_seen"] = True
                if any(entry["class"] == "#32770" and entry["rect"][2:] == [700, 43]
                       for entry in snapshot):
                    report["strip_seen"] = True
                if captures_left > 0:
                    hwnd = main_window(first_pid)
                    if hwnd:
                        user32.SetWindowPos(hwnd, w.HWND(-1), 0, 0, 0, 0, 0x13)
                        user32.SetForegroundWindow(hwnd)
                        time.sleep(0.05)
                        pixels = capture_client(hwnd)
                        if pixels:
                            name = f"ui-{len(report['captures'])}.bmp"
                            save_bmp(CAPTURE / name, pixels)
                            report["captures"].append({"t": round(now - started, 2),
                                                       "file": name})
                            captures_left -= 1
                            event(f"captured {name} ({len(snapshot)} visible children)")

        temp_dir = CLIENT / "TempPath"
        temp_empty = (not any(temp_dir.iterdir())) if temp_dir.is_dir() else True
        handoff = last_svt == 2 and relaunched and temp_empty
        if handoff and (state["manifest"] is not None or now - started > 20.0):
            break
        time.sleep(0.005)

    report["elapsed"] = round(time.time() - started, 2)
    watcher_stop.set()
    watcher.join(timeout=2.0)
    if report["elapsed"] >= args.timeout:
        report["timeout"] = True
    report["helper_seen"] = helper_seen
    report["helper_done"] = helper_done_at is not None
    if helper_done_at is not None:
        report["helper_seconds"] = round(helper_done_at - started, 2)

    current = svt_version()
    report["svt_final"] = current
    event(f"SV.T after = {current}")
    if current != 2:
        set_svt(2)
        report["svt_restored"] = True
        event("SV.T restored to 2")

    temp_dir = CLIENT / "TempPath"
    temp_files = sorted(p.name for p in temp_dir.iterdir()) if temp_dir.is_dir() else []
    report["temp_left"] = temp_files
    event(f"TempPath left: {temp_files}")

    evidence = []
    for source, dest in final_targets:
        relative = source.relative_to(SOURCE)
        parts = relative.parts
        archive = CLIENT / (parts[0] + ".pk2") if len(parts) > 1 else None
        if archive is not None and archive.is_file():
            entry = "\\".join(parts[1:])
            with Pk2(archive, CLIENT / "GFXFileManager.dll") as pk2:
                data = pk2.read(entry)
            if data is None:
                evidence.append({"source": relative.as_posix(), "dest": f"{archive}:{entry}",
                                 "state": "missing"})
            elif data != source.read_bytes():
                evidence.append({"source": relative.as_posix(), "dest": f"{archive}:{entry}",
                                 "state": "bytes", "size": len(data),
                                 "expected": source.stat().st_size})
            else:
                evidence.append({"source": relative.as_posix(),
                                 "dest": f"{archive}:{entry}", "state": "ok",
                                 "sha": hashlib.sha256(data).hexdigest().upper()})
            continue
        if not dest.exists():
            evidence.append({"source": relative.as_posix(),
                             "dest": str(dest), "state": "missing"})
        elif dest.stat().st_size != source.stat().st_size:
            evidence.append({"source": relative.as_posix(),
                             "dest": str(dest), "state": "size",
                             "size": dest.stat().st_size,
                             "expected": source.stat().st_size})
        else:
            evidence.append({"source": relative.as_posix(),
                             "dest": str(dest), "state": "ok",
                             "sha": sha256(dest)})
    report["targets"] = evidence
    bad = [item for item in evidence if item["state"] != "ok"]
    report["targets_bad"] = len(bad)

    close_launchers([pid for pid in processes("Silkroad.exe")])
    (CAPTURE / "report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print("report:", CAPTURE / "report.json")
    if bad:
        print(f"FAIL: {len(bad)} patched files do not match ({bad[0]})")
        return 1
    if last_svt != 2:
        print("FAIL: handoff incomplete")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
