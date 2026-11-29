"""Read launcher .dat assets from an x64 GFXFileManager.dll and print their headers."""
from __future__ import annotations

import ctypes
import os
import sys

CLIENT = r"C:\Users\ImPro\Downloads\Client"
DLL = os.path.join(CLIENT, "GFXFileManager.dll")
MEDIA = os.path.join(CLIENT, "Media.pk2")

ASSETS = [
    "Launcher\\start.dat", "Launcher\\option.dat", "Launcher\\exit.dat",
    "Launcher\\guide.dat", "Launcher\\movie.dat", "Launcher\\bg_1.dat",
    "Launcher\\bg_2.dat", "Launcher\\bg_3.dat", "Launcher\\patch.dat",
    "Launcher\\window_update.dat", "Launcher\\window_option.dat",
    "Launcher\\window_close.dat", "Launcher\\soundbox.dat",
    "Launcher\\config_box.dat", "Launcher\\config_graphic.dat",
    "Launcher\\config_resolution.dat", "Launcher\\config_bright.dat",
    "Launcher\\gauge.dat", "Launcher\\LauncherReview.dat", "SV.T",
    "divisioninfo.txt", "server_dep\\silkroad\\textuisystem.txt",
]


def vcall(instance: int, slot: int, restype, *argtypes):
    vtable = ctypes.cast(instance, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p)))[0]
    fn_ptr = ctypes.cast(vtable[slot], ctypes.c_void_p).value
    proto = ctypes.WINFUNCTYPE(restype, ctypes.c_void_p, *argtypes)
    return proto(fn_ptr)


def main() -> None:
    dll = ctypes.WinDLL(DLL)
    create = dll.GFXDllCreateObject
    create.argtypes = [ctypes.c_int32, ctypes.POINTER(ctypes.c_void_p), ctypes.c_int32]
    create.restype = ctypes.c_int32
    instance = ctypes.c_void_p()
    rc = create(1, ctypes.byref(instance), 0x1007)
    print(f"create rc={rc} instance={instance.value:x}")

    open_container = vcall(instance.value, 4, ctypes.c_int32,
                           ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int32)
    ok = open_container(instance, MEDIA.encode(), b"169841", 0)
    print(f"open container={ok}")

    open_file = vcall(instance.value, 11, ctypes.c_int32,
                      ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint32)
    get_size = vcall(instance.value, 35, ctypes.c_uint32,
                     ctypes.c_int32, ctypes.POINTER(ctypes.c_uint32))
    read = vcall(instance.value, 18, ctypes.c_int32,
                 ctypes.c_int32, ctypes.c_void_p, ctypes.c_uint32,
                 ctypes.POINTER(ctypes.c_uint32))
    close = vcall(instance.value, 17, ctypes.c_int32, ctypes.c_int32)

    for name in ASSETS:
        handle = open_file(instance, name.encode(), 0x80000000, 0)
        if handle < 0:
            print(f"{name}: MISSING")
            continue
        high = ctypes.c_uint32(0)
        size = get_size(instance, handle, ctypes.byref(high))
        buf = ctypes.create_string_buffer(min(size, 256))
        got = ctypes.c_uint32(0)
        read(instance, handle, buf, min(size, 256), ctypes.byref(got))
        close(instance, handle)
        data = buf.raw[:got.value]
        print(f"{name}: size={size} high={high.value} head={data[:64].hex(' ')}")


if __name__ == "__main__":
    main()
