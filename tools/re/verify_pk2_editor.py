"""Prove the pk2 editor round-trips the launcher entries.

Builds a throwaway archive with GFXFileManager.dll and writes entries with the
same codecs the window uses.  The real archive is only read: its three entries
are copied byte-for-byte into the throwaway container, written back, compared,
then the save/backup/restore path is exercised.  That avoids touching the 846 MB
Media.pk2 when disk space is tight.

    python tools/re/verify_pk2_editor.py
"""
from __future__ import annotations

import json
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "pk2"))

from pk2io import (  # noqa: E402
    Pk2,
    Pk2Error,
    decode_divisioninfo,
    decode_port,
    decode_svt,
    encode_divisioninfo,
    encode_port,
    encode_svt,
)

CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
DLL = CLIENT / "GFXFileManager.dll"
BUILT_DLL = ROOT / "build" / "x64-release" / "GFXFileManager_x64" / "Release" / "GFXFileManager.dll"
CPP_EDITOR = (ROOT / "build" / "x64-release" / "Silkroad" / "Pk2Tool" / "app" /
              "Release" / "PK2ipinput.exe")
ENTRY_NAMES = ("SV.T", "GATEPORT.TXT", "DIVISIONINFO.TXT")


def pick_dll() -> Path:
    for candidate in (BUILT_DLL, DLL):
        if candidate.is_file():
            return candidate
    raise SystemExit("no GFXFileManager.dll found (build the project first)")


def make_archive(path: Path, dll: Path) -> None:
    """Create an empty container, the way test_gfx_fm.cpp does."""
    import ctypes

    lib = ctypes.WinDLL(str(dll))
    create = lib.GFXDllCreateObject
    create.argtypes = [ctypes.c_int32, ctypes.POINTER(ctypes.c_void_p), ctypes.c_int32]
    create.restype = ctypes.c_int32
    obj = ctypes.c_void_p()
    if create(1, ctypes.byref(obj), 0x1007) != 0 or not obj.value:
        raise SystemExit("GFXDllCreateObject failed")

    vtable = ctypes.cast(obj, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p)))[0]

    def slot(index, restype, *argtypes):
        address = ctypes.cast(vtable[index], ctypes.c_void_p).value
        return ctypes.WINFUNCTYPE(restype, ctypes.c_void_p, *argtypes)(address)

    create_container = slot(3, ctypes.c_int32, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int32)
    close_container = slot(5, ctypes.c_int32)
    if not create_container(obj, str(path).encode(), b"169841", 1):
        raise SystemExit(f"CreateContainer failed for {path}")
    close_container(obj)


def read_shipped() -> tuple[dict[str, bytes], list[str]]:
    """Read the three real entries.  The archive is opened read-only."""
    archive = CLIENT / "Media.pk2"
    if not archive.is_file():
        raise SystemExit(f"shipped archive not found: {archive}")
    with Pk2(archive) as pk2:
        raw = {name: pk2.read(name) for name in ENTRY_NAMES}
    missing = [name for name, data in raw.items() if data is None]
    if missing:
        raise SystemExit(f"shipped archive is missing: {', '.join(missing)}")
    return {name: data for name, data in raw.items() if data is not None}, []


def decoded_case(payload: dict[str, bytes]) -> tuple[int, int, int, list[tuple[str, list[str]]]]:
    return (
        decode_svt(payload["SV.T"]),
        decode_port(payload["GATEPORT.TXT"]),
        *decode_divisioninfo(payload["DIVISIONINFO.TXT"]),
    )


def check_roundtrip(archive: Path, dll: Path, shipped: dict[str, bytes]) -> list[str]:
    failures: list[str] = []
    cases: list[tuple[dict[str, bytes], tuple[int, int, int, list[tuple[str, list[str]]]]]] = [
        (shipped, decoded_case(shipped)),
    ]
    for version, port, content_id, divisions in (
        (5, 15880, 22, [("DIV01", ["127.0.0.1", "192.168.1.120"]),
                        ("DIV02", ["10.0.0.5"])]),
        (12345, 1, 0, [("TEST_DIVISION", ["gateway.example.test"])]),
    ):
        payload = {
            "SV.T": encode_svt(version),
            "GATEPORT.TXT": encode_port(port),
            "DIVISIONINFO.TXT": encode_divisioninfo(content_id, divisions),
        }
        cases.append((payload, (version, port, content_id, divisions)))

    for index, (payload, (version, port, content_id, divisions)) in enumerate(cases):
        with Pk2(archive, dll) as pk2:
            pk2.reopen(writable=True)
            for name, data in payload.items():
                pk2.write(name, data)
        with Pk2(archive, dll) as pk2:
            got = {name: pk2.read(name) for name in payload}
        if got != payload:
            failures.append(f"case {index}: bytes changed inside the archive")
        if got["SV.T"] is None or decode_svt(got["SV.T"]) != version:
            failures.append(f"case {index}: SV.T decoded wrong for version {version}")
        if got["GATEPORT.TXT"] is None or decode_port(got["GATEPORT.TXT"]) != port:
            failures.append(f"case {index}: GATEPORT.TXT decoded wrong for port {port}")
        if got["DIVISIONINFO.TXT"] is None:
            failures.append(f"case {index}: DIVISIONINFO.TXT missing after write")
            continue
        type_byte, entries = decode_divisioninfo(got["DIVISIONINFO.TXT"])
        if (type_byte, entries) != (content_id, divisions):
            failures.append(
                f"case {index}: DIVISIONINFO.TXT mismatch {(type_byte, entries)} != "
                f"{(content_id, divisions)}")
    return failures


def check_rejects() -> list[str]:
    failures: list[str] = []
    for blob, why in (
        (b"", "empty SV.T"),
        (b"\x08\x00\x00\x00short", "truncated SV.T"),
        (b"\xff\xff\xff\xff" + b"\0" * 8, "impossible SV.T length"),
    ):
        try:
            decode_svt(blob)
            failures.append(f"{why} was accepted")
        except Pk2Error:
            pass
    for blob, why in ((b"\x16\x01DIV0", "truncated DIVISIONINFO.TXT"),
                      (b"\x16\x01", "count without payload")):
        try:
            decode_divisioninfo(blob)
            failures.append(f"{why} was accepted")
        except Pk2Error:
            pass
    try:
        decode_port(b"99999")
        failures.append("out-of-range port was accepted")
    except Pk2Error:
        pass
    return failures


def check_editor_roundtrip(archive: Path) -> list[str]:
    """The window's own save path: backup, write, read back, restore."""
    failures: list[str] = []
    import pk2_editor

    divisions = [("DIV01", ["192.168.1.120"]), ("DIV02", ["10.0.0.7", "gateway.test"])]
    try:
        pk2_editor.save_all(archive, 42, 15779, 22, divisions)
    except (Pk2Error, OSError) as exc:
        return [f"save_all failed: {exc}"]

    state = pk2_editor.load_all(archive)
    if state["version"] != 42 or state["port"] != 15779:
        failures.append(f"save_all wrote version {state['version']} port {state['port']}")
    if state["content_id"] != 22 or state["divisions"] != divisions:
        failures.append(f"save_all wrote {(state['content_id'], state['divisions'])}")

    backup = archive.with_name(archive.name + pk2_editor.BACKUP_SUFFIX)
    if not backup.is_file():
        failures.append("save_all did not leave a backup beside the archive")
        return failures

    # Move to another state, then restore the pre-save one.
    pk2_editor.save_all(archive, 99, 1234, 0, [("OTHER", ["127.0.0.1"])])
    pk2_editor.restore_entries(archive)
    restored = pk2_editor.load_all(archive)
    if restored["version"] != 42 or restored["port"] != 15779:
        failures.append(
            f"restore gave version {restored['version']} port {restored['port']}, "
            "expected 42 / 15779")
    if restored["divisions"] != divisions:
        failures.append(f"restore gave divisions {restored['divisions']}")
    return failures


def check_cpp_editor(archive: Path) -> list[str]:
    """The C++ port: --dump must match Python, --restore must read its backup."""
    failures: list[str] = []
    if not CPP_EDITOR.is_file():
        return [f"PK2ipinput is not built: {CPP_EDITOR}"]
    import pk2_editor

    dump = subprocess.run([str(CPP_EDITOR), "--dump", str(archive)],
                          capture_output=True, text=True, encoding="utf-8")
    if dump.returncode != 0:
        return [f"PK2ipinput --dump exited {dump.returncode}: {dump.stdout.strip()}"]
    try:
        report = json.loads(dump.stdout)
    except json.JSONDecodeError as exc:
        return [f"PK2ipinput --dump did not print JSON: {exc}"]

    state = pk2_editor.load_all(archive)
    expected = {
        "archive": str(archive),
        "present": state["present"],
        "version": state["version"],
        "port": state["port"],
        "content_id": state["content_id"],
        "divisions": [{"name": name, "addresses": addresses}
                      for name, addresses in state["divisions"]],
    }
    if report != expected:
        failures.append(f"PK2ipinput --dump does not match: {report} != {expected}")

    # Leave a Python-written backup holding state 77, then restore with C++.
    first = [("DIV01", ["127.0.0.1"]), ("DIV02", ["gateway.test"])]
    pk2_editor.save_all(archive, 77, 15880, 22, first)
    pk2_editor.save_all(archive, 55, 1, 0, [("NEXT", ["10.0.0.2"])])
    restore = subprocess.run([str(CPP_EDITOR), "--restore", str(archive)],
                             capture_output=True, text=True, encoding="utf-8")
    if restore.returncode != 0 or "restored" not in restore.stdout:
        failures.append(f"PK2ipinput --restore failed: {restore.stdout.strip()} "
                        f"{restore.stderr.strip()}")
    else:
        restored = pk2_editor.load_all(archive)
        got = (restored["version"], restored["port"], restored["content_id"],
               restored["divisions"])
        if got != (77, 15880, 22, first):
            failures.append(f"PK2ipinput --restore gave {got}")
    return failures


def check_cpp_restore_without_backup(dll: Path, directory: Path) -> list[str]:
    archive = directory / "NoBackup.pk2"
    make_archive(archive, dll)
    result = subprocess.run([str(CPP_EDITOR), "--restore", str(archive)],
                            capture_output=True, text=True, encoding="utf-8")
    if result.returncode == 0 or "FAIL" not in result.stdout:
        return [f"PK2ipinput --restore accepted an archive without a backup: "
                f"{result.stdout.strip()}"]
    return []


def main() -> int:
    dll = pick_dll()
    print(f"dll={dll}")
    failures = check_rejects()
    shipped, _ = read_shipped()
    version, port, content_id, divisions = decoded_case(shipped)
    print(f"shipped: version={version} port={port} content={content_id} divisions={divisions}")
    if not divisions:
        failures.append("the shipped division list is empty")
    with tempfile.TemporaryDirectory(prefix="pk2_editor_") as temp:
        archive = Path(temp) / "Editor.pk2"
        make_archive(archive, dll)
        failures += check_roundtrip(archive, dll, shipped)
        failures += check_editor_roundtrip(archive)
        failures += check_cpp_editor(archive)
        failures += check_cpp_restore_without_backup(dll, Path(temp))
        size = archive.stat().st_size
        print(f"throwaway archive: {size} bytes")
        if size <= 0:
            failures.append("the archive stayed empty")
    print(f"failures={len(failures)}")
    for failure in failures:
        print("FAIL:", failure)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
