"""Extract selected launcher .dat assets from Media.pk2 to disk via the x64 GFM DLL."""
from __future__ import annotations

import ctypes
import os
from pathlib import Path

CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
DLL = CLIENT / "GFXFileManager.dll"
MEDIA = CLIENT / "Media.pk2"
OUT = Path(r"C:\Users\ImPro\AppData\Local\Temp\opencode\silk_assets")
ASSETS = [
    "bg_1.dat", "bg_2.dat", "bg_3.dat", "patch.dat", "start.dat",
    "option.dat", "exit.dat", "guide.dat", "movie.dat", "homepage_1.dat",
    "homepage_2.dat", "homepage_3.dat", "gauge.dat",
    "window_option.dat", "ok.dat", "soundbox.dat", "config_box.dat", "new_scroll_down.dat",
]


def vcall(instance: int, slot: int, restype, *argtypes):
    vtable = ctypes.cast(instance, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p)))[0]
    fn_ptr = ctypes.cast(vtable[slot], ctypes.c_void_p).value
    proto = ctypes.WINFUNCTYPE(restype, ctypes.c_void_p, *argtypes)
    return proto(fn_ptr)


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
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
    for asset in ASSETS:
        name = f"Launcher\\{asset}".encode()
        handle = open_file(instance, name, 0x80000000, 0)
        if handle < 0:
            print(f"{asset}: MISSING")
            continue
        high = ctypes.c_uint32()
        size = get_size(instance, handle, ctypes.byref(high))
        buf = ctypes.create_string_buffer(size)
        got = ctypes.c_uint32()
        read(instance, handle, buf, size, ctypes.byref(got))
        close(instance, handle)
        target = OUT / asset.replace(".dat", ".bmp")
        target.write_bytes(buf.raw[:got.value])
        print(f"{asset}: {got.value} bytes -> {target}")


if __name__ == "__main__":
    main()
