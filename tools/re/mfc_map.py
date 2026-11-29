"""Recover MFC class metadata from a stripped MSVC 2005 binary.

The launcher keeps no Complete Object Locators, but it does keep:
  * CRuntimeClass objects (`IMPLEMENT_DYNAMIC` / `IMPLEMENT_DYNCREATE`)
  * `GetRuntimeClass()` thunks  -> `mov eax, &runtimeClass ; ret`
  * `GetMessageMap()` thunks    -> `mov eax, &messageMap ; ret`
  * AFX_MSGMAP / AFX_MSGMAP_ENTRY tables in .data
  * vtables in .rdata referencing those thunks

This tool walks those structures and emits a class -> vtable -> handler map.
"""
from __future__ import annotations

import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import PE  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "native_map")


def main() -> None:
    pe = PE.load(os.path.join(ROOT, "Silkroad.exe"))
    d = pe.data
    img = pe.image_base

    def u32_off(off: int) -> int:
        return struct.unpack_from("<I", d, off)[0]

    def rd(rva: int, n: int = 4) -> int:
        off = pe.rva_to_off(rva)
        return struct.unpack_from("<I", d, off)[0] if off >= 0 else 0

    def cstr_at_rva(rva: int) -> str:
        off = pe.rva_to_off(rva)
        if off < 0:
            return ""
        end = d.find(b"\0", off)
        return d[off:end].decode("latin-1", "replace")

    text = next(s for s in pe.sections if s.name == ".text")
    rdata = next(s for s in pe.sections if s.name == ".rdata")
    data = next(s for s in pe.sections if s.name == ".data")

    def in_static(v: int) -> bool:
        rva = v - img if v >= img else v
        return (rdata.va <= rva < rdata.va_end) or (data.va <= rva < data.va_end)

    def in_text(v: int) -> bool:
        rva = v - img if v >= img else v
        return text.va <= rva < text.va_end

    # ---- 1. tiny thunks -----------------------------------------------------
    #   mov eax, imm32 ; ret          (shared body)
    #   jmp rel32                     (per-class entry that reuses a body)
    mov_eax_thunks = {}
    jmp_thunks = {}
    for off in range(text.raw_ptr, text.raw_end - 6):
        if d[off] == 0xB8 and d[off + 5] == 0xC3:
            mov_eax_thunks[pe.off_to_rva(off)] = u32_off(off + 1)
        elif d[off] == 0xE9:
            rel = struct.unpack_from("<i", d, off + 1)[0]
            tgt = pe.off_to_rva(off) + 5 + rel
            if text.va <= tgt < text.va_end:
                jmp_thunks[pe.off_to_rva(off)] = tgt
    print("mov-eax-ret thunks:", len(mov_eax_thunks), "jmp thunks:", len(jmp_thunks))

    def resolve_thunk(rva: int) -> tuple[int, int] | tuple[None, None]:
        """Return (final_mov_eax_rva, target_va) for a thunk entry point."""
        seen = set()
        cur = rva
        while cur in jmp_thunks and cur not in seen:
            seen.add(cur)
            cur = jmp_thunks[cur]
        if cur in mov_eax_thunks:
            return cur, mov_eax_thunks[cur]
        return None, None

    thunks = [(rva, *resolve_thunk(rva)) for rva in
              sorted(set(mov_eax_thunks) | set(jmp_thunks))]
    thunks = [t for t in thunks if t[1] is not None]
    print("resolved thunk entries:", len(thunks))

    # ---- 2. classify targets ------------------------------------------------
    runtime_classes = {}
    message_maps = {}
    for addr, body_rva, target in thunks:
        t_off = pe.rva_to_off(target - img if target >= img else target)
        if t_off < 0:
            continue
        name_ptr = u32_off(t_off)
        name = cstr_at_rva(name_ptr - img if name_ptr >= img else name_ptr)
        size = u32_off(t_off + 4)
        schema = u32_off(t_off + 8)
        if name.startswith("C") and 4 < size < 0x100000 and schema < 0x10000 and name.isascii():
            runtime_classes[target - img if target >= img else target] = {
                "name": name, "size": size, "schema": schema,
                "create": u32_off(t_off + 12),
                "base": u32_off(t_off + 16),
                "next": u32_off(t_off + 20),
                "thunk": addr,
            }
            continue
        # AFX_MSGMAP: { pfnGetBaseMap, lpEntries }
        entries_ptr = u32_off(t_off + 4)
        e_off = pe.rva_to_off(entries_ptr - img if entries_ptr >= img else entries_ptr)
        if e_off > 0 and u32_off(t_off) and in_text(u32_off(t_off)):
            msg, code, eid, last, sig = struct.unpack_from("<IIIII", d, e_off)
            if msg < 0x2000 and code < 0x10 and sig < 0x100 and eid < 0x10000 and last < 0x10000:
                message_maps[target - img if target >= img else target] = {
                    "thunk": addr, "base": u32_off(t_off), "entries": entries_ptr,
                }
    print("CRuntimeClass:", len(runtime_classes), "message maps:", len(message_maps))

    # ---- 3. vtables: contiguous runs of code pointers in .rdata ------------
    runs = []
    off = rdata.raw_ptr
    while off < rdata.raw_end - 4:
        start = off
        while off < rdata.raw_end - 4 and in_text(u32_off(off)):
            off += 4
        if off - start >= 8:
            runs.append((pe.off_to_rva(start), (off - start) // 4))
        off += 4

    vtables = []
    thunk_to_class = {v["thunk"] + img: v["name"] for v in runtime_classes.values()}
    msgmap_thunks = {v["thunk"] + img: k + img for k, v in message_maps.items()}
    for vt_rva, n in runs:
        slots = [rd(vt_rva + 4 * i) for i in range(n)]
        cls = None
        mm = None
        for s in slots:
            if s in thunk_to_class:
                cls = thunk_to_class[s]
            if s in msgmap_thunks and mm is None:
                mm = msgmap_thunks[s]
        vtables.append({"vtable": vt_rva + img, "slots": slots,
                        "class": cls, "msgmap": mm})
    named = [v for v in vtables if v["class"]]
    print("vtable runs:", len(vtables), "named:", len(named))

    # ---- 4. message map entries -------------------------------------------
    def dump_msgmap(mm_rva: int) -> list:
        m = message_maps[mm_rva]
        e_off = pe.rva_to_off(m["entries"] - img)
        out = []
        for i in range(256):
            msg, code, eid, last, sig, pfn = struct.unpack_from("<IIIIII", d, e_off + i * 24)
            if msg == 0 and code == 0 and eid == 0 and last == 0 and sig == 0 and pfn == 0:
                break
            out.append({"msg": msg, "code": code, "id": eid, "last": last,
                        "sig": sig, "pfn": pfn})
        return out

    for mm_rva, m in message_maps.items():
        m["entries_list"] = dump_msgmap(mm_rva)

    # ---- 5. write results --------------------------------------------------
    with open(os.path.join(OUT, "mfc_classes.json"), "w", encoding="utf-8") as fh:
        json.dump({"runtime_classes": {hex(k): v for k, v in runtime_classes.items()},
                   "message_maps": {hex(k): v for k, v in message_maps.items()},
                   "vtables": vtables}, fh, ensure_ascii=False, indent=1)

    lines = ["class\tvtable\tslots\tmsgmap\tbase_map\thandlers"]
    for v in vtables:
        if not v["class"] and not v["msgmap"]:
            continue
        base = ""
        handlers = ""
        if v["msgmap"]:
            mm = message_maps[v["msgmap"] - img]
            base = f"0x{mm['base']:08X}"
            handlers = ";".join(f"0x{e['pfn']:08X}" for e in mm["entries_list"])
        lines.append(f"{v['class'] or '?'}\t0x{v['vtable']:08X}\t{v['slots'].__len__()}\t"
                     f"{('0x%08X' % v['msgmap']) if v['msgmap'] else ''}\t{base}\t{handlers}")
    with open(os.path.join(OUT, "mfc_classes.tsv"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))

    for name in ("CBSClientApp", "CBSClientDlg", "CDownloadMgr", "CConfigWindow",
                 "CDivisionWindow", "CArticleWindow", "CDlgSelectHomePage"):
        for k, v in runtime_classes.items():
            if v["name"] == name:
                print(f"{name}: runtimeclass 0x{k + img:08X} size={v['size']} "
                      f"thunk=0x{v['thunk']:08X} base=0x{v['base']:08X}")
                for vt in vtables:
                    if vt["class"] == name:
                        print(f"   vtable 0x{vt['vtable']:08X} slots={len(vt['slots'])} "
                              f"msgmap={vt['msgmap']}")
                        if vt["msgmap"]:
                            for e in message_maps[vt["msgmap"] - img]["entries_list"]:
                                print(f"      msg=0x{e['msg']:04X} code={e['code']} "
                                      f"id={e['id']} last={e['last']} sig=0x{e['sig']:X} "
                                      f"pfn=0x{e['pfn']:08X}")


if __name__ == "__main__":
    main()


