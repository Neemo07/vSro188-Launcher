"""Prove the SroCfg tool round-trips both client config files.

The live client folder is only read: both files are copied into a temp folder
first, so a probe can never disturb the client.  Python re-decodes the bytes
independently of the C++ code, so a codec bug cannot agree with itself.

    python tools/re/verify_config_tool.py
"""
from __future__ import annotations

import hashlib
import json
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
TOOL = ROOT / "build" / "x64-release" / "Silkroad" / "ConfigTool" / "app" / "Release" / "SroCfg.exe"
SELFTEST = (ROOT / "build" / "x64-release" / "Silkroad" / "ConfigTool" / "tests" /
            "Release" / "configtool_selftest.exe")
CONFIG_NAME = "silkcfg.dat"
INI_NAME = "SilkRoadGlobal.ini"
MAGIC1 = 0x32812622
MAGIC2 = 0x32812621


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest().upper()


def decode_config(blob: bytes) -> dict[str, int]:
    """Independent decode of silkcfg.dat, mirroring sub_43B5C0."""
    if len(blob) < 4:
        raise ValueError("shorter than the format field")
    fmt = struct.unpack_from("<I", blob, 0)[0]
    tail = [1, 2, 0, 1, 0, 1, 1]
    if fmt == 1:
        if len(blob) < 20:
            raise ValueError("format 1 needs 20 bytes")
        inner = struct.unpack_from("<I", blob, 4)[0]
        if inner != 1:
            raise ValueError(f"format-1 block starts with {inner}")
        width, height = struct.unpack_from("<II", blob, 8)
        tail[:4] = list(blob[16:20])
        return {"format": 1, "version": 1, "width": width, "height": height,
                "graphic": tail[0], "brightness": tail[1], "changed": tail[2],
                "sound": tail[3], "language": tail[4], "graphic2": tail[5],
                "graphic1_check": tail[6]}
    if fmt in (2, 3):
        need = 21 if fmt == 2 else 23
        if len(blob) < need:
            raise ValueError(f"format {fmt} needs {need} bytes")
        version, width, height = struct.unpack_from("<III", blob, 4)
        count = 5 if fmt == 2 else 7
        tail[:count] = list(blob[16:16 + count])
        return {"format": fmt, "version": version, "width": width, "height": height,
                "graphic": tail[0], "brightness": tail[1], "changed": tail[2],
                "sound": tail[3], "language": tail[4], "graphic2": tail[5],
                "graphic1_check": tail[6]}
    raise ValueError(f"unsupported format {fmt}")


def decode_ini(blob: bytes) -> dict[str, object]:
    """Independent decode of the encoded container."""
    if len(blob) < 16:
        raise ValueError("shorter than the footer")
    magic1, name_len, trailer_len, magic2 = struct.unpack_from("<IIII", blob, len(blob) - 16)
    if magic1 != MAGIC1 or magic2 != MAGIC2:
        raise ValueError("footer magic mismatch")
    name_offset = len(blob) - 16 - name_len - trailer_len
    if name_offset < 0:
        raise ValueError("lengths exceed the file")
    region = blob[name_offset:name_offset + name_len]
    terminated = region.endswith(b"\0")
    return {
        "kind": "encoded",
        "size": len(blob),
        "name": region[:-1].decode("ascii") if terminated else region.decode("ascii"),
        "name_len": name_len,
        "payload_len": name_offset,
        "trailer_len": trailer_len,
        "magic1": magic1,
        "magic2": magic2,
        "name_terminated": terminated,
    }


def run(*arguments: str) -> subprocess.CompletedProcess[str]:
    # A GUI binary would block forever if a switch fell through to the window,
    # so every call is bounded.
    try:
        return subprocess.run([str(TOOL), *arguments], capture_output=True, text=True,
                              encoding="utf-8", timeout=60)
    except subprocess.TimeoutExpired:
        return subprocess.CompletedProcess([str(TOOL), *arguments], 124,
                                           f"TIMEOUT after 60s: {' '.join(arguments)}", "")


def expect_json(result: subprocess.CompletedProcess[str], what: str) -> tuple[dict, list[str]]:
    if result.returncode != 0:
        return {}, [f"{what} exited {result.returncode}: {result.stdout.strip()}{result.stderr.strip()}"]
    try:
        return json.loads(result.stdout), []
    except json.JSONDecodeError as exc:
        return {}, [f"{what} did not print JSON: {exc}"]


def check_selftest() -> list[str]:
    if not SELFTEST.is_file():
        return [f"configtool_selftest is not built: {SELFTEST}"]
    try:
        result = subprocess.run([str(SELFTEST)], capture_output=True, text=True,
                                encoding="utf-8", timeout=120)
    except subprocess.TimeoutExpired:
        return ["configtool_selftest timed out"]
    if result.returncode != 0 or "all ok" not in result.stdout:
        return [f"configtool_selftest failed: {result.stdout.strip()}"]
    return []


def check_live_decode(directory: Path) -> list[str]:
    """The tool's JSON must match an independent Python decode of the same bytes."""
    failures: list[str] = []
    report, errors = expect_json(run("--dir", str(directory), "--dump"), "--dump")
    failures += errors
    if errors:
        return failures

    expected_config = decode_config((directory / CONFIG_NAME).read_bytes())
    if report.get("silkcfg") != expected_config:
        failures.append(f"--dump silkcfg {report.get('silkcfg')} != {expected_config}")

    expected_ini = decode_ini((directory / INI_NAME).read_bytes())
    got_ini = report.get("global_ini") or {}
    for key in ("kind", "size", "name", "name_len", "payload_len", "trailer_len"):
        if got_ini.get(key) != expected_ini[key]:
            failures.append(f"--dump global_ini.{key} {got_ini.get(key)!r} != {expected_ini[key]!r}")
    return failures


def check_config_edit(directory: Path) -> list[str]:
    failures: list[str] = []
    path = directory / CONFIG_NAME
    original = path.read_bytes()
    start = decode_config(original)

    width = 1280 if start["width"] != 1280 else 1024
    height = 720 if width == 1280 else 768
    result = run("--dir", str(directory), "--set", f"width={width}", "--set",
                 f"height={height}", "--set", "sound=0")
    report, errors = expect_json(result, "--set")
    failures += errors
    if not errors:
        written = decode_config(path.read_bytes())
        if (written["width"], written["height"], written["sound"]) != (width, height, 0):
            failures.append(f"--set wrote {written}")
        if written["changed"] != 1:
            failures.append("--set did not force changed=1")
        if report.get("width") != width or report.get("sound") != 0:
            failures.append(f"--set report does not match the file: {report}")

    backup = path.with_name(path.name + ".bak")
    if not backup.is_file():
        failures.append("--set left no silkcfg.dat.bak")
    elif backup.read_bytes() != original:
        failures.append("--set backup does not hold the pre-edit bytes")

    # Out-of-range and unknown values are refused without touching the file.
    before = path.read_bytes()
    for arguments, why in (
        (("--set", "width=0"), "width=0"),
        (("--set", "graphic=9"), "graphic=9"),
        (("--set", "sound=7"), "sound=7"),
        (("--set", "nonsense=1"), "unknown key"),
        (("--set", "width=abc"), "non-numeric width"),
        (("--set", "width"), "key without a value"),
    ):
        rejected = run("--dir", str(directory), *arguments)
        if rejected.returncode == 0:
            failures.append(f"--set accepted {why}")
        if path.read_bytes() != before:
            failures.append(f"--set {why} still wrote the file")
            break

    restored = run("--dir", str(directory), "--restore")
    report, errors = expect_json(restored, "--restore")
    failures += errors
    if not errors and path.read_bytes() != original:
        failures.append("--restore did not return the original silkcfg.dat")
    if not errors and not report.get("silkcfg"):
        failures.append(f"--restore did not report the silkcfg restore: {report}")
    return failures


def check_ini_edit(directory: Path) -> list[str]:
    failures: list[str] = []
    path = directory / INI_NAME
    original = path.read_bytes()
    start = decode_ini(original)

    # Rename the embedded name, keeping the terminator the file used.
    renamed = run("--ini", str(path), "--ini-name", "Global_Test.ini")
    report, errors = expect_json(renamed, "--ini-name")
    failures += errors
    if not errors:
        now = decode_ini(path.read_bytes())
        if now["name"] != "Global_Test.ini":
            failures.append(f"--ini-name stored {now['name']!r}")
        if now["name_terminated"] != start["name_terminated"]:
            failures.append("--ini-name changed the terminator style")
        if now["payload_len"] != start["payload_len"]:
            failures.append("--ini-name changed the payload length")
        if report.get("name") != "Global_Test.ini":
            failures.append(f"--ini-name report {report}")
        if path.with_name(path.name + ".bak").read_bytes() != original:
            failures.append("--ini-name backup does not hold the original container")

    for bad in ("Global.txt", "", "Global\nTest.ini"):
        rejected = run("--ini", str(path), "--ini-name", bad)
        if rejected.returncode == 0:
            failures.append(f"--ini-name accepted {bad!r}")

    # Payload export then import must be byte-identical.
    payload_file = directory / "payload.bin"
    exported = run("--ini", str(path), "--ini-payload-out", str(payload_file))
    report, errors = expect_json(exported, "--ini-payload-out")
    failures += errors
    if not errors:
        before_payload = path.read_bytes()
        meta = decode_ini(before_payload)
        expected_payload = before_payload[:meta["payload_len"]]
        if payload_file.read_bytes() != expected_payload:
            failures.append("--ini-payload-out wrote different bytes")
        if report.get("payload_bytes") != len(expected_payload):
            failures.append(f"--ini-payload-out reported {report}")

        imported = run("--ini", str(path), "--ini-payload-in", str(payload_file))
        report, errors = expect_json(imported, "--ini-payload-in")
        failures += errors
        if not errors:
            after = path.read_bytes()
            if decode_ini(after)["payload_len"] != len(expected_payload):
                failures.append("--ini-payload-in changed the payload length")
            if after != before_payload:
                failures.append("--ini-payload-in did not reproduce the container")

    # Trailer export then import must be byte-identical, and the backup written
    # by that save is what --restore puts back (one-step undo, as in Pk2Tool).
    trailer_file = directory / "trailer.bin"
    exported = run("--ini", str(path), "--ini-trailer-out", str(trailer_file))
    report, errors = expect_json(exported, "--ini-trailer-out")
    failures += errors
    if not errors:
        before_trailer = path.read_bytes()
        meta = decode_ini(before_trailer)
        begin = meta["payload_len"] + meta["name_len"]
        expected_trailer = before_trailer[begin:begin + meta["trailer_len"]]
        if trailer_file.read_bytes() != expected_trailer:
            failures.append("--ini-trailer-out wrote different bytes")

        imported = run("--ini", str(path), "--ini-trailer-in", str(trailer_file))
        report, errors = expect_json(imported, "--ini-trailer-in")
        failures += errors
        if not errors and path.read_bytes() != before_trailer:
            failures.append("--ini-trailer-in did not reproduce the container")

        restored = run("--dir", str(directory), "--restore")
        report, errors = expect_json(restored, "--restore")
        failures += errors
        if not errors:
            if not report.get("global_ini"):
                failures.append(f"--restore did not report the ini restore: {report}")
            if path.read_bytes() != before_trailer:
                failures.append("--restore did not put back the pre-edit container")
    return failures


def check_plain_text(directory: Path) -> list[str]:
    failures: list[str] = []
    path = directory / "plain.ini"
    first = b"[Global]\r\nCountry=1\r\n"
    second = b"[Global]\r\nCountry=2\r\n"
    path.write_bytes(first)

    report, errors = expect_json(run("--ini", str(path)), "--ini")
    failures += errors
    if not errors and report.get("kind") != "text":
        failures.append(f"--ini called a plain INI {report.get('kind')!r}")

    replacement = directory / "replacement.ini"
    replacement.write_bytes(second)
    report, errors = expect_json(run("--ini", str(path), "--ini-text", str(replacement)), "--ini-text")
    failures += errors
    if not errors and path.read_bytes() != second:
        failures.append("--ini-text did not write the file")
    if path.with_name(path.name + ".bak").read_bytes() != first:
        failures.append("--ini-text left no backup of the previous text")

    # NUL bytes and empty text are refused.
    for blob, why in ((b"", "empty text"), (b"[Global]\0", "NUL byte")):
        bad = directory / "bad.ini"
        bad.write_bytes(blob)
        if run("--ini", str(path), "--ini-text", str(bad)).returncode == 0:
            failures.append(f"--ini-text accepted {why}")

    # A whole-file replace takes an encoded container or plain text only.
    blob = directory / "random.bin"
    blob.write_bytes(bytes(range(256)) * 2)
    if run("--ini", str(path), "--ini-replace", str(blob)).returncode == 0:
        failures.append("--ini-replace accepted an unrecognized blob")
    return failures


def check_arguments(directory: Path) -> list[str]:
    failures: list[str] = []
    cases = (
        (("--bogus",), "unknown switch"),
        (("--ini-name", "x.ini"), "--ini-* without --ini"),
        (("--dir", str(directory), "--dump", "--restore"), "--dump with --restore"),
        (("--dir", str(directory), "--set", "width=1024", "--dump"), "--set with --dump"),
    )
    for arguments, why in cases:
        if run(*arguments).returncode == 0:
            failures.append(f"SroCfg accepted {why}")
    help_result = run("--help")
    if help_result.returncode != 0 or "silkcfg keys" not in help_result.stdout:
        failures.append("--help did not print the usage text")
    return failures


# -- window ------------------------------------------------------------------

WM_GETTEXT = 0x000D
WM_CLOSE = 0x0010
WINDOW_CLASS = b"SilkroadConfigToolWindow"
ID_FOLDER = 100
ID_FORMAT = 110
ID_WIDTH = 112
ID_HEIGHT = 113
ID_INI_INFO = 130
ID_STATUS = 160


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


def check_window(directory: Path) -> list[str]:
    """The window must show the files it opened, and exit cleanly."""
    import ctypes
    import ctypes.wintypes as wintypes
    import time

    failures: list[str] = []
    subsystem = pe_subsystem(TOOL)
    if subsystem != 2:
        failures.append(f"PE subsystem is {subsystem}, expected 2 (Windows GUI: "
                        "double-clicking must not open a console)")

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

    process = subprocess.Popen([str(TOOL), "--dir", str(directory)],
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    window = 0
    deadline = time.monotonic() + 20.0
    while time.monotonic() < deadline:
        if process.poll() is not None:
            break
        window = user32.FindWindowA(WINDOW_CLASS, None)
        if window:
            break
        time.sleep(0.1)
    if not window:
        process.kill()
        return failures + [f"the SroCfg window did not appear (exit {process.returncode})"]

    config = decode_config((directory / CONFIG_NAME).read_bytes())
    ini = decode_ini((directory / INI_NAME).read_bytes())

    if control_text(window, ID_FOLDER) != str(directory):
        failures.append(f"folder field is {control_text(window, ID_FOLDER)!r}")
    for control_id, expected, label in ((ID_FORMAT, config["format"], "format"),
                                        (ID_WIDTH, config["width"], "width"),
                                        (ID_HEIGHT, config["height"], "height")):
        got = control_text(window, control_id)
        if got != str(expected):
            failures.append(f"{label} field is {got!r}, expected {expected}")

    info = control_text(window, ID_INI_INFO)
    expected_info = (f"encoded container: payload {ini['payload_len']} B, "
                     f"name {ini['name_len']} B, trailer {ini['trailer_len']} B, "
                     f"total {ini['size']} B")
    if info != expected_info:
        failures.append(f"container line is {info!r}, expected {expected_info!r}")

    status = control_text(window, ID_STATUS)
    if "silkcfg.dat ok" not in status or "SilkRoadGlobal.ini encoded" not in status:
        failures.append(f"status line is {status!r}")

    user32.PostMessageA(window, WM_CLOSE, 0, 0)
    try:
        code = process.wait(timeout=15)
    except subprocess.TimeoutExpired:
        process.kill()
        code = None
    if code != 0:
        failures.append(f"the window did not exit cleanly: {code}")

    if not failures:
        print(f"window: {status}")
    return failures


def main() -> int:
    if not TOOL.is_file():
        print(f"FAIL: SroCfg is not built: {TOOL}")
        return 1
    if not (CLIENT / CONFIG_NAME).is_file() or not (CLIENT / INI_NAME).is_file():
        print(f"FAIL: the live client folder is missing {CONFIG_NAME} or {INI_NAME}")
        return 1

    live_hashes = {name: sha256(CLIENT / name) for name in (CONFIG_NAME, INI_NAME)}
    failures = check_selftest()

    with tempfile.TemporaryDirectory(prefix="srocfg_") as temp:
        directory = Path(temp)
        for name in (CONFIG_NAME, INI_NAME):
            shutil.copy2(CLIENT / name, directory / name)

        failures += check_live_decode(directory)
        failures += check_config_edit(directory)
        failures += check_ini_edit(directory)
        failures += check_plain_text(directory)
        failures += check_arguments(directory)
        failures += check_window(directory)

    for name, digest in live_hashes.items():
        if sha256(CLIENT / name) != digest:
            failures.append(f"the live {name} changed during the run")

    print(f"failures={len(failures)}")
    for failure in failures:
        print("FAIL:", failure)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
