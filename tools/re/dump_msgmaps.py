"""Resolve AFX_MSGMAP tables for each RTTI class via vtable slot 10 thunks."""
from __future__ import annotations

import csv
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import PE  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
IMG = 0x400000


def main() -> None:
    pe = PE.load(os.path.join(ROOT, "Silkroad.exe"))
    d = pe.data
    text = next(s for s in pe.sections if s.name == ".text")

    def u32(off: int) -> int:
        return struct.unpack_from("<I", d, off)[0]

    def rva_off(rva: int) -> int:
        return pe.rva_to_off(rva)

    mov = {}
    jmp = {}
    for off in range(text.raw_ptr, text.raw_end - 6):
        if d[off] == 0xB8 and d[off + 5] == 0xC3:
            mov[pe.off_to_rva(off)] = u32(off + 1)
        elif d[off] == 0xE9:
            rel = struct.unpack_from("<i", d, off + 1)[0]
            tgt = pe.off_to_rva(off) + 5 + rel
            if text.va <= tgt < text.va_end:
                jmp[pe.off_to_rva(off)] = tgt

    def resolve(rva: int) -> int | None:
        seen = set()
        cur = rva
        while cur in jmp and cur not in seen:
            seen.add(cur)
            cur = jmp[cur]
        return mov.get(cur)

    funcs = {}
    for r in csv.reader(open(os.path.join(ROOT, "native_map/function_index.tsv"), encoding="utf-8"),
                        delimiter="\t"):
        if r[0] == "addr":
            continue
        funcs[int(r[0], 16)] = r[2]

    out = {}
    rows = list(csv.reader(open(os.path.join(ROOT, "native_map/rtti_classes.tsv"), encoding="utf-8"),
                           delimiter="\t"))[1:]
    for row in rows:
        name, vt_va, _, n, _, _ = row
        vt = int(vt_va, 16) - IMG
        off = rva_off(vt + 10 * 4)
        if off < 0:
            continue
        slot = u32(off)
        rva = slot - IMG if slot >= IMG else slot
        mm = resolve(rva)
        if mm is None:
            continue
        mm_off = rva_off(mm - IMG if mm >= IMG else mm)
        if mm_off < 0:
            continue
        entries_ptr = u32(mm_off + 4)
        e_off = rva_off(entries_ptr - IMG if entries_ptr >= IMG else entries_ptr)
        if e_off < 0:
            continue
        entries = []
        for i in range(256):
            values = struct.unpack_from("<IIIIII", d, e_off + i * 24)
            if not any(values):
                break
            msg, code, eid, last, sig, pfn = values
            entries.append({"msg": msg, "code": code, "id": eid, "last": last,
                            "sig": sig, "pfn": pfn,
                            "fn": funcs.get(pfn, "")})
        if entries:
            out[name] = {"vtable": int(vt_va, 16), "msgmap": mm, "entries": entries}

    with open(os.path.join(ROOT, "native_map/message_maps.json"), "w", encoding="utf-8") as fh:
        json.dump(out, fh, indent=1, ensure_ascii=False)
    for name, info in out.items():
        print(f"== {name} vt=0x{info['vtable']:08X} mm=0x{info['msgmap']:08X} "
              f"entries={len(info['entries'])}")
        for e in info["entries"]:
            print(f"  msg=0x{e['msg']:04X} code={e['code']} id={e['id']} "
                  f"sig=0x{e['sig']:X} pfn=0x{e['pfn']:08X} {e['fn']}")


if __name__ == "__main__":
    main()
