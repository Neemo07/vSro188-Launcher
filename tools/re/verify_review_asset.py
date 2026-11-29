"""Checks whether the launcher review/guide/movie page asset ships at all.

`sub_434330` only builds the review page when `Launcher\\LauncherReview.dat`
exists inside a mounted archive. Every client inspected so far lacks it, which
would make that page unreachable dead code in the native launcher. This probes
every `.pk2` in the client (and the pristine 32-bit copy when present) and exits
0 when none of them carries the asset, 1 when one does.
"""
from __future__ import annotations

import ctypes
import os
import sys
from pathlib import Path

CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
ORIGINAL = CLIENT / "original 32x"
ASSET = "Launcher\\LauncherReview.dat"
PASSWORD = b"169841"


def vcall(instance: int, slot: int, restype, *argtypes):
    vtable = ctypes.cast(instance, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p)))[0]
    fn_ptr = ctypes.cast(vtable[slot], ctypes.c_void_p).value
    return ctypes.WINFUNCTYPE(restype, ctypes.c_void_p, *argtypes)(fn_ptr)


def has_asset(dll, archive: Path) -> bool:
    create = dll.GFXDllCreateObject
    create.argtypes = [ctypes.c_int32, ctypes.POINTER(ctypes.c_void_p), ctypes.c_int32]
    create.restype = ctypes.c_int32
    instance = ctypes.c_void_p()
    if create(1, ctypes.byref(instance), 0x1007) != 0 or not instance.value:
        raise RuntimeError("GFXDllCreateObject failed")
    open_container = vcall(instance.value, 4, ctypes.c_int32,
                           ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int32)
    if not open_container(instance, str(archive).encode(), PASSWORD, 0):
        raise RuntimeError(f"cannot open {archive.name}")
    open_file = vcall(instance.value, 11, ctypes.c_int32,
                      ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint32)
    close = vcall(instance.value, 17, ctypes.c_int32, ctypes.c_int32)
    handle = open_file(instance, ASSET.encode(), 0x80000000, 0)
    if handle >= 0:
        close(instance, handle)
        return True
    return False


def main() -> int:
    dll = ctypes.WinDLL(str(CLIENT / "GFXFileManager.dll"))
    archives: list[Path] = []
    for folder in (CLIENT, ORIGINAL):
        if folder.is_dir():
            archives.extend(sorted(folder.glob("*.pk2")))
    if not archives:
        print("FAIL: no pk2 archives found")
        return 1

    found: list[Path] = []
    for archive in archives:
        try:
            present = has_asset(dll, archive)
        except RuntimeError as error:
            print(f"{archive.name:14} ERROR {error}")
            continue
        print(f"{archive.name:14} {'PRESENT' if present else 'absent'}")
        if present:
            found.append(archive)

    if found:
        print(f"FAIL: {ASSET} exists in {found[0].name}; the review page can be reconstructed")
        return 1
    print(f"{ASSET} absent from {len(archives)} archives -> the review page is dead code")
    return 0


if __name__ == "__main__":
    sys.exit(main())
