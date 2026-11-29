"""Decode DIVISIONINFO.TXT from Media.pk2 with the reconstructed record format."""
from __future__ import annotations

import ctypes
import os
import struct
import sys

CLIENT = r"C:\Users\ImPro\Downloads\Client"
DLL = os.path.join(CLIENT, "GFXFileManager.dll")
MEDIA = os.path.join(CLIENT, "Media.pk2")

ASSETS = [
    "Launcher\\bg_division_1.dat", "Launcher\\bg_division_2.dat",
    "Launcher\\bg_division_3.dat", "Launcher\\division_1.dat",
    "Launcher\\division_2.dat", "Launcher\\division_3.dat",
    "Launcher\\division_select.dat", "Launcher\\new_scroll_down.dat",
    "Launcher\\LauncherReview.dat",
    "server_dep\\Silkroad\\TextData\\textuisystem.txt",
]


def vcall(instance: int, slot: int, restype, *argtypes):
    vtable = ctypes.cast(instance, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p)))[0]
    fn_ptr = ctypes.cast(vtable[slot], ctypes.c_void_p).value
    proto = ctypes.WINFUNCTYPE(restype, ctypes.c_void_p, *argtypes)
    return proto(fn_ptr)


def main() -> int:
    dll = ctypes.WinDLL(DLL)
    create = dll.GFXDllCreateObject
    create.argtypes = [ctypes.c_int32, ctypes.POINTER(ctypes.c_void_p), ctypes.c_int32]
    create.restype = ctypes.c_int32
    instance = ctypes.c_void_p()
    if create(1, ctypes.byref(instance), 0x1007) != 0 or not instance.value:
        print("FAIL: GFXDllCreateObject")
        return 1

    open_container = vcall(instance.value, 4, ctypes.c_int32,
                           ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int32)
    if not open_container(instance, MEDIA.encode(), b"169841", 0):
        print("FAIL: open Media.pk2")
        return 1

    open_file = vcall(instance.value, 11, ctypes.c_int32,
                      ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint32)
    get_size = vcall(instance.value, 35, ctypes.c_uint32,
                     ctypes.c_int32, ctypes.POINTER(ctypes.c_uint32))
    read = vcall(instance.value, 18, ctypes.c_int32,
                 ctypes.c_int32, ctypes.c_void_p, ctypes.c_uint32,
                 ctypes.POINTER(ctypes.c_uint32))
    close = vcall(instance.value, 17, ctypes.c_int32, ctypes.c_int32)

    def load(name: str) -> bytes | None:
        handle = open_file(instance, name.encode(), 0x80000000, 0)
        if handle < 0:
            return None
        high = ctypes.c_uint32(0)
        size = get_size(instance, handle, ctypes.byref(high))
        buf = ctypes.create_string_buffer(size)
        got = ctypes.c_uint32(0)
        read(instance, handle, buf, size, ctypes.byref(got))
        close(instance, handle)
        return buf.raw[:got.value]

    failures: list[str] = []
    for name in ASSETS:
        data = load(name)
        if name.endswith("LauncherReview.dat"):
            print(f"{name}: {'MISSING' if data is None else 'PRESENT'}")
            if data is not None:
                failures.append("LauncherReview.dat expected to be absent")
            continue
        if data is None or not data:
            failures.append(f"{name} missing")
            print(f"{name}: MISSING")
            continue
        print(f"{name}: size={len(data)}")

    data = load("divisioninfo.txt")
    if data is None:
        failures.append("divisioninfo.txt missing")
    else:
        pos = 0

        def byte() -> int:
            nonlocal pos
            value = data[pos]
            pos += 1
            return value

        def string() -> str:
            nonlocal pos
            (length,) = struct.unpack_from("<I", data, pos)
            pos += 4
            value = data[pos:pos + length].decode("ascii")
            pos += length + 1
            return value

        div_type = byte()
        count = byte()
        divisions = []
        for _ in range(count):
            key = string()
            channels = byte()
            ips = [string() for _ in range(channels)]
            divisions.append((key, ips))
        print(f"divisioninfo.txt: type={div_type} count={count} "
              f"entries={divisions} consumed={pos}/{len(data)}")
        if pos != len(data):
            failures.append(f"divisioninfo.txt payload not fully consumed ({pos}/{len(data)})")
        if not divisions or divisions[0][0] != "DIV01" or divisions[0][1] != ["192.168.1.120"]:
            failures.append(f"divisioninfo.txt content mismatch: {divisions}")

    print(f"failures={len(failures)}")
    for failure in failures:
        print("FAIL:", failure)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
