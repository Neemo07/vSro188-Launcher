"""Click each headline row in a live launcher and report crashes.

Starts the deployed launcher, waits for the four headline rows, then sends
WM_LBUTTONUP to one row at a time, re-starting the launcher after a crash. The
report records the exit code, the Windows Error Reporting event (if any), and
the row captions.
"""
from __future__ import annotations

import ctypes
import ctypes.wintypes as w
import json
import subprocess
import sys
import time
from pathlib import Path

CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
LAUNCHER = CLIENT / "Silkroad.exe"
CAPTURE = Path(__file__).resolve().parents[2] / "evidence" / "article-click"

user32 = ctypes.WinDLL("user32", use_last_error=True)
WNDENUMPROC = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
user32.SendMessageW.restype = ctypes.c_ssize_t
user32.SendMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
WM_LBUTTONUP = 0x0202
WM_CLOSE = 0x0010


def children(hwnd):
    out = []

    def cb(child, _lp):
        cls = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(child, cls, 64)
        text = ctypes.create_unicode_buffer(512)
        user32.GetWindowTextW(child, text, 512)
        rect = w.RECT()
        user32.GetWindowRect(child, ctypes.byref(rect))
        out.append({"hwnd": child, "class": cls.value, "text": text.value.strip(),
                    "rect": (rect.left, rect.top, rect.right - rect.left,
                             rect.bottom - rect.top),
                    "visible": bool(user32.IsWindowVisible(child))})
        return True

    user32.EnumChildWindows(hwnd, WNDENUMPROC(cb), 0)
    return out


def main_window(pid):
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


def rows(hwnd):
    return sorted([c for c in children(hwnd)
                   if c["class"] == "Static" and c["rect"][2:] == (332, 17)],
                  key=lambda c: c["rect"][1])


def start(timeout=30.0):
    proc = subprocess.Popen([str(LAUNCHER)], cwd=str(CLIENT))
    deadline = time.time() + timeout
    while time.time() < deadline:
        hwnd = main_window(proc.pid)
        if hwnd and len(rows(hwnd)) == 4:
            time.sleep(1.0)
            return proc, hwnd
        if proc.poll() is not None:
            return proc, None
        time.sleep(0.1)
    return proc, None


def wer_events(seconds=5.0):
    out = subprocess.run(["powershell", "-NoProfile", "-Command",
                          "Get-WinEvent -FilterHashtable @{LogName='Application';"
                          "StartTime=(Get-Date).AddSeconds(-%d)} -ErrorAction SilentlyContinue |"
                          " Where-Object { $_.Id -eq 1000 -and $_.Message -match 'Silkroad' } |"
                          " Select-Object -First 1 -ExpandProperty Message" % int(seconds)],
                         capture_output=True, text=True)
    return out.stdout.strip()


def main():
    CAPTURE.mkdir(parents=True, exist_ok=True)
    report = {"rows": [], "clicks": []}
    for index in range(4):
        proc, hwnd = start()
        if hwnd is None:
            report["clicks"].append({"index": index, "error": "launcher did not reach the article page"})
            if proc.poll() is None:
                proc.kill()
            continue
        current = rows(hwnd)
        report["rows"] = [{"text": r["text"], "rect": r["rect"]} for r in current]
        target = current[index]
        before = proc.poll()
        user32.SendMessageW(target["hwnd"], WM_LBUTTONUP, 0, (5 | (5 << 16)))
        time.sleep(2.0)
        code = proc.poll()
        entry = {"index": index, "caption": target["text"], "exit_before": before,
                 "exit_after": code}
        if code is not None:
            entry["wer"] = wer_events(8)
        else:
            entry["article"] = next((c["rect"] for c in children(hwnd)
                                     if c["class"] == "Static" and c["rect"][2:] == (313, 250)), None)
            user32.SendMessageW(hwnd, WM_CLOSE, 0, 0)
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
        report["clicks"].append(entry)
        print(json.dumps(entry, ensure_ascii=False))
    (CAPTURE / "report.json").write_text(json.dumps(report, indent=2, ensure_ascii=False),
                                         encoding="utf-8")
    return 1 if any(c.get("exit_after") is not None for c in report["clicks"]) else 0


if __name__ == "__main__":
    sys.exit(main())
