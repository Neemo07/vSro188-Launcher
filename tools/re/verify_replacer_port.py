"""Sandbox run of the x64 replacer phase (native sub_404680 / sub_403980).

Builds a throwaway client tree with a tiny Media.pk2, then runs the merged
Silkroad.exe in replacer mode with the native four-token command line:

    Silkroad.exe --sro-replacer Silkroad.exe <moduleBase> <version> <clientDir>

The client tree contains a Replace.pk written in the launcher's own layout, so
the run proves the replacement pipeline end to end: record order, the final
record before the [3] end marker, the Replacer.exe filter, client.exe removal,
the SV.T rewrite through the built-in GFXFileManager, Replace.pk cleanup and
the launcher relaunch. No GFXFileManager.dll is staged into the client tree:
the exe links the file manager in statically (the DLL below is only the
harness's own seeding/reading tool). Nothing outside the temporary directory
is touched.

    python tools\\re\\verify_replacer_port.py
"""
from __future__ import annotations

import ctypes
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "pk2"))

from pk2io import Pk2, decode_svt, encode_svt  # noqa: E402

BUILD = ROOT / "build" / "x64-release"
# Merged build: the updater phase runs from Silkroad.exe itself, dispatched
# by the --sro-replacer flag (see BSClientApp.cpp TryRunReplacerMode).
REPLACER = BUILD / "Silkroad" / "Launcher" / "app" / "Release" / "Silkroad.exe"
STUB = BUILD / "Silkroad" / "Replacer" / "tests" / "Release" / "replacer_launch_stub.exe"
DLL = BUILD / "GFXFileManager_x64" / "Release" / "GFXFileManager.dll"
SELFTEST = BUILD / "Silkroad" / "Launcher" / "tests" / "Release" / "launcher_selftest.exe"

OLD_VERSION = 99
NEW_VERSION = 42
MODULE_BASE = 4194304
SVT_BYTES = 1024


def make_archive(path: Path, dll: Path) -> None:
    """Create an empty container through the DLL (mode 1, version 0x1007)."""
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


def write_u32(out: bytearray, value: int) -> None:
    out += struct.pack("<I", value)


def write_string(out: bytearray, text: str) -> None:
    """The launcher writer sub_43F9A0: u32 length, then text + NUL.

    The NUL is only written for a non-empty string; an empty path is just the
    zero length, which the native reader sub_403910 skips without consuming a
    terminator.
    """
    encoded = text.encode("ascii")
    write_u32(out, len(encoded))
    if encoded:
        out += encoded + b"\0"


def make_package(records: list[tuple[str, str]]) -> bytes:
    """[1], then [2] path file per record, then [3] (sub_43F9A0)."""
    out = bytearray([1])
    for path, name in records:
        out.append(2)
        write_string(out, path)
        write_string(out, name)
    out.append(3)
    return bytes(out)


def write_text(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def wait_for(path: Path, seconds: float) -> bool:
    deadline = time.time() + seconds
    while time.time() < deadline:
        if path.exists():
            return True
        time.sleep(0.1)
    return path.exists()


def main() -> int:
    for required in (REPLACER, STUB, DLL, SELFTEST):
        if not required.is_file():
            print(f"FAIL: missing {required} (build the x64-release preset first)")
            return 2

    work = Path(tempfile.mkdtemp(prefix="sro_replacer_port_"))
    client = work / "client"
    failures: list[str] = []

    def check(condition: bool, text: str) -> None:
        if condition:
            print(f"ok   {text}")
        else:
            print(f"FAIL {text}")
            failures.append(text)

    try:
        client.mkdir()
        shutil.copyfile(STUB, client / "Silkroad.exe")

        make_archive(client / "Media.pk2", DLL)
        with Pk2(client / "Media.pk2", DLL) as pk2:
            pk2.reopen(writable=True)
            pk2.write("SV.T", encode_svt(OLD_VERSION))
        with Pk2(client / "Media.pk2", DLL) as pk2:
            initial = pk2.read("SV.T")
        if initial is None:
            check(False, "seeded archive carries SV.T")
        else:
            check(decode_svt(initial) == OLD_VERSION, f"archive starts at version {OLD_VERSION}")

        write_text(client / "client.exe", b"stale client")
        write_text(client / "a.txt", b"old-a")
        write_text(client / "sub" / "b.txt", b"old-b")
        write_text(client / "c.txt", b"old-c")
        write_text(client / "TempPath" / "a.txt", b"new-a")
        write_text(client / "TempPath" / "sub" / "b.txt", b"new-b")
        write_text(client / "TempPath" / "sub" / "c.txt", b"new-c")
        write_text(client / "TempPath" / "Replacer.exe", b"stub-replacer")
        write_text(
            client / "TempPath" / "Replace.pk",
            make_package([
                ("", "Replacer.exe"),
                ("", "a.txt"),
                ("sub", "b.txt"),
                ("", "c.txt"),
            ]),
        )

        command = f"{REPLACER} --sro-replacer Silkroad.exe {MODULE_BASE} {NEW_VERSION} {client}"
        print(f"run  {command}")
        process = subprocess.Popen(command)
        try:
            code = process.wait(timeout=60)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=10)
            check(False, "helper finished within 60 s")
            return 1
        check(code == 0, f"helper exit code {code}")
        check(not (client / "GFXFileManager.dll").exists(),
              "no GFXFileManager.dll in the client tree")

        check((client / "a.txt").read_bytes() == b"new-a", "root record replaced")
        check((client / "sub" / "b.txt").read_bytes() == b"new-b", "subdirectory record replaced")
        check((client / "sub" / "c.txt").read_bytes() == b"new-c",
              "record terminated by the [3] marker replaced (sticky path)")
        check((client / "c.txt").read_bytes() == b"old-c",
              "empty path keeps the previous record's directory")
        check(not (client / "TempPath" / "a.txt").exists(), "root source moved out of TempPath")
        check(not (client / "TempPath" / "sub" / "b.txt").exists(), "subdirectory source moved out of TempPath")
        check(not (client / "TempPath" / "sub" / "c.txt").exists(),
              "final record's source moved out of TempPath")
        check((client / "TempPath" / "Replacer.exe").read_bytes() == b"stub-replacer",
              "Replacer.exe record filtered case-insensitively")
        check(not (client / "TempPath" / "Replace.pk").exists(), "Replace.pk removed after success")
        check(not (client / "client.exe").exists(), "client.exe removed")

        with Pk2(client / "Media.pk2", DLL) as pk2:
            svt = pk2.read("SV.T")
        if svt is None:
            check(False, "SV.T present in the archive")
        else:
            check(len(svt) == SVT_BYTES, f"SV.T entry is {SVT_BYTES} bytes")
            header = struct.unpack_from("<I", svt, 0)[0] if len(svt) >= 4 else -1
            check(header == 8, "SV.T header is one Blowfish block")
            check(decode_svt(svt) == NEW_VERSION, f"SV.T rewritten to version {NEW_VERSION}")

        marker = client / "launcher_started.txt"
        check(wait_for(marker, 15), "relaunched launcher wrote its marker")
        if marker.exists():
            recorded = marker.read_text(encoding="ascii")
            expected = str(client / "Silkroad.exe")
            check(recorded == expected, f"relaunch command line is {expected}")

        # Writer -> reader: launcher_selftest emits the package exactly as
        # sub_43F9A0 does, then the helper consumes it. This proves both halves
        # agree on the layout, not just that each matches a hand-built fixture.
        writer_client = work / "writer_client"
        writer_client.mkdir()
        shutil.copyfile(STUB, writer_client / "Silkroad.exe")
        make_archive(writer_client / "Media.pk2", DLL)
        with Pk2(writer_client / "Media.pk2", DLL) as pk2:
            pk2.reopen(writable=True)
            pk2.write("SV.T", encode_svt(OLD_VERSION))
        write_text(writer_client / "a.txt", b"old-a")
        write_text(writer_client / "b.txt", b"old-b")
        write_text(writer_client / "TempPath" / "a.txt", b"new-a")
        write_text(writer_client / "TempPath" / "b.txt", b"new-b")
        write_text(writer_client / "TempPath" / "Replacer.exe", b"stub-replacer")

        writer = subprocess.run(
            [str(SELFTEST), "--make-replace-pk", str(writer_client),
             "a.txt", "Replacer.exe", "b.txt"],
            capture_output=True, text=True, timeout=60)
        check(writer.returncode == 0, f"launcher writer exit code {writer.returncode}")
        manifest = writer_client / "TempPath" / "Replace.pk"
        check(manifest.is_file(), "launcher writer left TempPath\\Replace.pk")
        if manifest.is_file():
            expected_manifest = make_package([
                ("", "a.txt"),
                ("", "Replacer.exe"),
                ("", "b.txt"),
            ])
            check(manifest.read_bytes() == expected_manifest,
                  "launcher manifest matches the sub_43F9A0 layout")

        process = subprocess.Popen(
            f"{REPLACER} --sro-replacer Silkroad.exe {MODULE_BASE} {NEW_VERSION} {writer_client}")
        try:
            code = process.wait(timeout=60)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=10)
            check(False, "writer package helper finished within 60 s")
        else:
            check(code == 0, f"writer package helper exit code {code}")
            check((writer_client / "a.txt").read_bytes() == b"new-a",
                  "launcher manifest moved a.txt")
            check((writer_client / "b.txt").read_bytes() == b"new-b",
                  "launcher manifest moved b.txt")
            check(not (writer_client / "TempPath" / "a.txt").exists(),
                  "launcher manifest cleared TempPath a.txt")
            check((writer_client / "TempPath" / "Replacer.exe").read_bytes() == b"stub-replacer",
                  "helper skipped the manifest's Replacer.exe record")
            check(not (writer_client / "TempPath" / "Replace.pk").exists(),
                  "writer manifest removed after success")

        # Archive import: archive-backed records are written into their pk2 by
        # the helper instead of being moved out as loose files. The Media leg
        # fills the root block to its 20-entry limit first: GFXFileManager's
        # frozen Create() otherwise puts the appended directory block on the
        # file's reserved data offset (the reported root-level import bug).
        archive_client = work / "archive_client"
        archive_client.mkdir()
        shutil.copyfile(STUB, archive_client / "Silkroad.exe")
        make_archive(archive_client / "Media.pk2", DLL)
        with Pk2(archive_client / "Media.pk2", DLL) as pk2:
            pk2.reopen(writable=True)
            pk2.write("SV.T", encode_svt(OLD_VERSION))
            for index in range(18):
                pk2.write(f"fill{index:02d}.dat", bytes([index]) * 4)
            root_names = pk2.listdir("*")
            check(len(root_names) == 20, "Media.pk2 root block filled to 20 entries")
        make_archive(archive_client / "Data.pk2", DLL)
        with Pk2(archive_client / "Data.pk2", DLL) as pk2:
            pk2.reopen(writable=True)
            pk2.write("Dungeon\\x.dof", b"old-dof")
        write_text(archive_client / "TempPath" / "Data" / "Dungeon" / "x.dof", b"new-dof")
        write_text(archive_client / "TempPath" / "Media" / "extra.dat", b"root-payload")
        write_text(archive_client / "TempPath" / "Replace.pk",
                   make_package([("Data\\Dungeon", "x.dof"), ("Media", "extra.dat")]))

        process = subprocess.Popen(
            f"{REPLACER} --sro-replacer Silkroad.exe {MODULE_BASE} {NEW_VERSION} {archive_client}")
        try:
            code = process.wait(timeout=60)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=10)
            check(False, "archive helper finished within 60 s")
        else:
            check(code == 0, f"archive helper exit code {code}")
            with Pk2(archive_client / "Data.pk2", DLL) as pk2:
                entry = pk2.read("Dungeon\\x.dof")
            check(entry == b"new-dof", "helper imported the payload into Data.pk2")
            with Pk2(archive_client / "Media.pk2", DLL) as pk2:
                root_entry = pk2.read("extra.dat")
                root_names = pk2.listdir("*")
            check(root_entry == b"root-payload",
                  "helper imported a root-level payload into the full Media.pk2 root")
            check("__sro_grow__.tmp" not in root_names,
                  "folder-growth probe removed from the archive root")
            check(all(name.isascii() for name in root_names),
                  "full-root import left no corrupted directory entry")
            check(not (archive_client / "TempPath" / "Data" / "Dungeon" / "x.dof").exists(),
                  "archive source removed from TempPath")
            check(not (archive_client / "TempPath" / "Media" / "extra.dat").exists(),
                  "root-level archive source removed from TempPath")
            check(not (archive_client / "Data" / "Dungeon" / "x.dof").exists(),
                  "no loose archive payload written")
    finally:
        shutil.rmtree(work, ignore_errors=True)

    print(f"failures={len(failures)}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
