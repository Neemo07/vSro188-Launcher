"""Cross-checks the launcher message texts against the shipped text table.

`sub_44B2F0` resolves every notice through `UILM_MSG_*` keys in
`server_dep\\Silkroad\\TextData\\textuisystem.txt`. This check:

* collects the keys the native launcher references and the keys the rebuild uses
* resolves each key through the archive and prints the text
* fails when a key the rebuild uses is absent from the table (a typo would show
  an empty message box)
* fails when a reachable native key is not used by the rebuild

`UILM_MSG_SILKROAD_STARTING_HOME` is exempt: its only producer `sub_4554C0` has
no call site anywhere in the dump (it is reached, if at all, through a function
pointer), so the rebuild has no path that can display it.
"""
from __future__ import annotations

import ctypes
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
DUMP = ROOT / "Silkroad.exe.c"
APP = ROOT / "Silkroad" / "Launcher" / "app"
TEXT_ENTRY = "server_dep\\Silkroad\\TextData\\textuisystem.txt"
PASSWORD = b"169841"
DEAD_KEYS = {"UILM_MSG_SILKROAD_STARTING_HOME"}

KEY_RE = re.compile(r"UILM_MSG_[A-Z0-9_]+")


def vcall(instance: int, slot: int, restype, *argtypes):
    vtable = ctypes.cast(instance, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p)))[0]
    fn_ptr = ctypes.cast(vtable[slot], ctypes.c_void_p).value
    return ctypes.WINFUNCTYPE(restype, ctypes.c_void_p, *argtypes)(fn_ptr)


def load_text_table() -> dict[str, str]:
    dll = ctypes.WinDLL(str(CLIENT / "GFXFileManager.dll"))
    create = dll.GFXDllCreateObject
    create.argtypes = [ctypes.c_int32, ctypes.POINTER(ctypes.c_void_p), ctypes.c_int32]
    create.restype = ctypes.c_int32
    instance = ctypes.c_void_p()
    if create(1, ctypes.byref(instance), 0x1007) != 0 or not instance.value:
        raise RuntimeError("GFXDllCreateObject failed")
    open_container = vcall(instance.value, 4, ctypes.c_int32,
                           ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int32)
    if not open_container(instance, str(CLIENT / "Media.pk2").encode(), PASSWORD, 0):
        raise RuntimeError("cannot open Media.pk2")
    open_file = vcall(instance.value, 11, ctypes.c_int32,
                      ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint32)
    get_size = vcall(instance.value, 35, ctypes.c_uint32,
                     ctypes.c_int32, ctypes.POINTER(ctypes.c_uint32))
    read = vcall(instance.value, 18, ctypes.c_int32, ctypes.c_int32, ctypes.c_void_p,
                 ctypes.c_uint32, ctypes.POINTER(ctypes.c_uint32))
    close = vcall(instance.value, 17, ctypes.c_int32, ctypes.c_int32)

    handle = open_file(instance, TEXT_ENTRY.encode(), 0x80000000, 0)
    if handle < 0:
        raise RuntimeError(f"{TEXT_ENTRY} missing from Media.pk2")
    high = ctypes.c_uint32(0)
    size = get_size(instance, handle, ctypes.byref(high))
    buffer = ctypes.create_string_buffer(size)
    got = ctypes.c_uint32(0)
    read(instance, handle, buffer, size, ctypes.byref(got))
    close(instance, handle)

    raw = buffer.raw[: got.value]
    text = raw[2:].decode("utf-16-le", "replace") if raw[:2] == b"\xff\xfe" else raw.decode("latin-1")
    table: dict[str, str] = {}
    for line in text.splitlines():
        parts = [part.strip() for part in line.split("\t") if part.strip()]
        if len(parts) >= 3 and parts[1].startswith("UILM_MSG_"):
            table[parts[1]] = parts[-1]
    return table


def keys_in(paths: list[Path]) -> set[str]:
    found: set[str] = set()
    for path in paths:
        found.update(KEY_RE.findall(path.read_text(encoding="utf-8", errors="replace")))
    return found


def main() -> int:
    table = load_text_table()
    native = keys_in([DUMP])
    ours = keys_in(sorted(APP.glob("*.cpp")) + sorted(APP.glob("*.h")))
    failures: list[str] = []

    print(f"native keys={len(native)} ours={len(ours)} table entries={len(table)}")

    for key in sorted(native):
        if key not in table:
            failures.append(f"{key} referenced by the native launcher but absent from the text table")
            continue
        used = key in ours
        state = "used" if used else ("dead" if key in DEAD_KEYS else "MISSING")
        print(f"{state:8} {key}: {table[key][:70]}")
        if not used and key not in DEAD_KEYS:
            failures.append(f"{key} is reachable in the native launcher but the rebuild never shows it")

    for key in sorted(ours - native):
        failures.append(f"{key} is used by the rebuild but the native launcher never references it")
    for key in sorted(ours):
        if key not in table:
            failures.append(f"{key} does not resolve in the text table (empty message box)")

    for failure in failures:
        print(f"FAIL: {failure}")
    print("texts consistent" if not failures else f"failures={len(failures)}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
