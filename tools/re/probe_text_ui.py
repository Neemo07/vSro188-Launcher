"""Probe PK2 for text tables used by the native launcher config dialog."""
from __future__ import annotations

import ctypes
from pathlib import Path

CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
DLL = CLIENT / "GFXFileManager.dll"
MEDIA = CLIENT / "Media.pk2"
NAMES = [
    "TextData\\textuisystem.txt",
    "server_dep\\silkroad\\textuisystem.txt",
    "TextData\\manylanguage.txt",
    "server_dep\\Silkroad\\TextData\\textuisystem.txt",
    "Launcher\\LauncherReview.dat",
]


def vcall(instance: int, slot: int, restype, *argtypes):
    vtable = ctypes.cast(instance, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p)))[0]
    fn_ptr = ctypes.cast(vtable[slot], ctypes.c_void_p).value
    proto = ctypes.WINFUNCTYPE(restype, ctypes.c_void_p, *argtypes)
    return proto(fn_ptr)


def main() -> None:
    dll = ctypes.WinDLL(str(DLL))
    create = dll.GFXDllCreateObject
    create.argtypes = [ctypes.c_int32, ctypes.POINTER(ctypes.c_void_p), ctypes.c_int32]
    create.restype = ctypes.c_int32
    instance = ctypes.c_void_p()
    if create(1, ctypes.byref(instance), 0x1007) != 0:
        raise SystemExit("GFXDllCreateObject failed")
    open_container = vcall(instance.value, 4, ctypes.c_int32, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int32)
    if open_container(instance, str(MEDIA).encode(), b"169841", 0) != 1:
        raise SystemExit("OpenContainer failed")
    open_file = vcall(instance.value, 11, ctypes.c_int32, ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint32)
    get_size = vcall(instance.value, 35, ctypes.c_uint32, ctypes.c_int32, ctypes.POINTER(ctypes.c_uint32))
    close = vcall(instance.value, 17, ctypes.c_int32, ctypes.c_int32)
    for name in NAMES:
        handle = open_file(instance, name.encode(), 0x80000000, 0)
        if handle < 0:
            print(f"{name}: MISSING")
            continue
        high = ctypes.c_uint32()
        size = get_size(instance, handle, ctypes.byref(high))
        close(instance, handle)
        print(f"{name}: size={size}")


if __name__ == "__main__":
    main()
