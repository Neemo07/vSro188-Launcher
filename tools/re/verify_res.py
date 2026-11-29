"""Verify x64 Silkroad.exe carries all 65 original .rsrc blobs byte-for-byte."""
from __future__ import annotations

import hashlib
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import PE  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
EXE = os.path.join(ROOT, "build", "x64-release", "Silkroad", "Launcher", "app", "Release", "Silkroad.exe")


def resource_section(blob: bytes) -> tuple[int, int]:
    peoff = struct.unpack_from("<I", blob, 0x3C)[0]
    magic = struct.unpack_from("<H", blob, peoff + 24)[0]
    ddoff = peoff + 24 + (112 if magic == 0x20B else 96)
    rrva, _ = struct.unpack_from("<II", blob, ddoff + 16)
    nsec = struct.unpack_from("<H", blob, peoff + 6)[0]
    optsize = struct.unpack_from("<H", blob, peoff + 20)[0]
    secbase = peoff + 24 + optsize
    for i in range(nsec):
        sec = secbase + i * 40
        vsize, va, rawsize, rawptr = struct.unpack_from("<IIII", blob, sec + 8)
        if va <= rrva < va + max(vsize, rawsize):
            return rawptr + (rrva - va), rrva
    raise ValueError(f"no section for resource RVA 0x{rrva:X}")


def main() -> None:
    src = PE.load(os.path.join(ROOT, "Silkroad.exe"))
    expected = {}
    for r in src.resources:
        if len(r.path) == 3 and all(p.isdigit() for p in r.path):
            expected[tuple(int(p) for p in r.path)] = hashlib.sha256(r.data).hexdigest()

    blob = open(EXE, "rb").read()
    raw, rrva = resource_section(blob)
    found = {}

    def walk_dir(dir_rva: int, prefix: tuple[int, ...]) -> None:
        named, ids = struct.unpack_from("<HH", blob, raw + dir_rva + 12)
        for i in range(named + ids):
            ent = raw + dir_rva + 16 + i * 8
            name, target = struct.unpack_from("<II", blob, ent)
            if name & 0x80000000:
                sroff = raw + (name & 0x7FFFFFFF) - rrva
                length = struct.unpack_from("<H", blob, sroff)[0]
                key = (blob[sroff + 2:sroff + 2 + length * 2].decode("utf-16-le"),)
            else:
                key = (name & 0xFFFF,)
            if target & 0x80000000:
                walk_dir(target & 0x7FFFFFFF, prefix + key)
            else:
                drva, size = struct.unpack_from("<II", blob, raw + target)
                foff = raw + drva - rrva
                found[prefix + key] = hashlib.sha256(blob[foff:foff + size]).hexdigest()

    walk_dir(0, ())
    missing = [k for k in expected if k not in found]
    mismatch = [k for k in expected if k in found and expected[k] != found[k]]
    print(f"expected={len(expected)} found={len(found)} missing={len(missing)} mismatch={len(mismatch)}")
    if missing:
        print("missing sample:", missing[:8])
    if mismatch:
        print("mismatch sample:", mismatch[:8])


if __name__ == "__main__":
    main()
