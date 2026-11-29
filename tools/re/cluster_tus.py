"""Cluster app classes by the .text span their vtable methods occupy.

MSVC links a translation unit's code contiguously, so classes whose methods
land in the same address band came from the same .cpp file.  This gives the
original folder/file map without a PDB.
"""
from __future__ import annotations

import csv
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import PE  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "native_map")
IMG = 0x400000


def main() -> None:
    pe = PE.load(os.path.join(ROOT, "Silkroad.exe"))
    rows = list(csv.reader(open(os.path.join(OUT, "rtti_classes.tsv"), encoding="utf-8"),
                           delimiter="\t"))[1:]

    def slots(vt_va: int, n: int) -> list[int]:
        off = pe.rva_to_off(vt_va - IMG)
        return [struct.unpack_from("<I", pe.data, off + 4 * i)[0] for i in range(n)]

    bands = []
    for r in rows:
        name = r[5]
        if name.startswith(("std::", "ATL::", "_AFX", "type_info", "AFX_", "K::",
                            "VCPackerFM", "PAV", "PAU", "ABW", "ABV", "VCSession",
                            "CWnd::", "COleControlSite::", "COleControlContainer::",
                            "CEnumArray::", "COleMessageFilter::")):
            continue
        vt = int(r[1], 16)
        n = int(r[3])
        ms = [m for m in slots(vt, n) if 0x401000 <= m < 0x493CF3]
        if not ms:
            continue
        bands.append((min(ms), max(ms), name, vt, r[4]))
    bands.sort()
    print(f"{'lo':>10} {'hi':>10} {'size':>7}  class / bases")
    prev_hi = 0
    for lo, hi, name, vt, bases in bands:
        gap = lo - prev_hi
        marker = "  <<< gap" if gap > 0x400 else ""
        print(f"0x{lo:08X} 0x{hi:08X} {hi - lo:7X}  {name:<26} vt=0x{vt:08X} "
              f"gap={gap:#x}{marker}")
        prev_hi = max(prev_hi, hi)


if __name__ == "__main__":
    main()
