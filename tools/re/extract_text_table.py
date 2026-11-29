"""Extract the launcher text table from Media.pk2."""
from __future__ import annotations

import ctypes
from pathlib import Path

CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
DLL = CLIENT / "GFXFileManager.dll"
MEDIA = CLIENT / "Media.pk2"
OUT = Path(r"C:\Users\ImPro\AppData\Local\Temp\opencode\silk_assets\textuisystem.txt")
NAME = r"server_dep\Silkroad\TextData\textuisystem.txt"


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
    read = vcall(instance.value, 18, ctypes.c_int32, ctypes.c_int32, ctypes.c_void_p, ctypes.c_uint32, ctypes.POINTER(ctypes.c_uint32))
    close = vcall(instance.value, 17, ctypes.c_int32, ctypes.c_int32)
    handle = open_file(instance, NAME.encode(), 0x80000000, 0)
    if handle < 0:
        raise SystemExit(f"missing {NAME}")
    high = ctypes.c_uint32()
    size = get_size(instance, handle, ctypes.byref(high))
    buf = ctypes.create_string_buffer(size)
    got = ctypes.c_uint32()
    read(instance, handle, buf, size, ctypes.byref(got))
    close(instance, handle)
    OUT.write_bytes(buf.raw[:got.value])
    print(f"{NAME}: {got.value} bytes -> {OUT}")


if __name__ == "__main__":
    main()
