"""Build a MSVC .res file directly from the launcher's PE .rsrc entries.

rc.exe cannot compile raw resources for standard types (RT_BITMAP/RT_ICON), so
the RESOURCEHEADER stream is emitted here in the exact layout rc.exe produces.
"""
from __future__ import annotations

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import PE  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Silkroad", "Launcher", "app", "Silkroad.res")

MEMORY_FLAGS = 0x1030  # MOVEABLE | PURE | DISCARDABLE (rc.exe default)


def align4(value: int) -> int:
    return (value + 3) & ~3


def ordinal(value: int) -> bytes:
    return struct.pack("<HH", 0xFFFF, value)


def header(value_size: int, rtype: int, name: int, lang: int) -> bytes:
    return b"".join([
        struct.pack("<II", value_size, 32),
        ordinal(rtype),
        ordinal(name),
        struct.pack("<I", 0),                    # DataVersion
        struct.pack("<HH", MEMORY_FLAGS, lang),  # MemoryFlags + LanguageId
        struct.pack("<HH", 0, 0),                # Version + Characteristics
        struct.pack("<I", 0),                    # reserved
    ])


def main() -> None:
    pe = PE.load(os.path.join(ROOT, "Silkroad.exe"))
    rows = []
    for r in pe.resources:
        if len(r.path) != 3:
            continue
        rtype, name, lang = r.path
        if not (rtype.isdigit() and name.isdigit() and lang.isdigit()):
            continue
        rows.append((int(rtype), int(name), int(lang), r.data))

    rows.sort(key=lambda item: (item[0], item[1], item[2]))

    payload = bytearray(header(0, 0, 0, 0))
    for rtype, name, lang, data in rows:
        payload += header(len(data), rtype, name, lang)
        payload += data
        payload += b"\0" * (align4(len(data)) - len(data))

    with open(OUT, "wb") as fh:
        fh.write(payload)
    print(f"wrote {len(rows)} entries -> {os.path.relpath(OUT, ROOT)} ({len(payload)} bytes)")


if __name__ == "__main__":
    main()
