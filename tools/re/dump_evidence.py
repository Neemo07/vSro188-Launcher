"""Dump launcher evidence: sections, imports, RTTI classes, resources, strings."""
from __future__ import annotations

import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import PE, demangle, extract_wide_strings  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
BIN = os.path.join(ROOT, "Silkroad.exe")
OUT = os.path.join(ROOT, "native_map")
os.makedirs(OUT, exist_ok=True)


def main() -> None:
    pe = PE.load(BIN)
    print(f"image_base=0x{pe.image_base:X} entry=0x{pe.entry_rva:X} subsystem={pe.subsystem}")
    for s in pe.sections:
        print(f"  {s.name:8} va=0x{s.va:08X} vsize=0x{s.vsize:X} raw=0x{s.raw_ptr:X}/{s.raw_size:X}")

    with open(os.path.join(OUT, "imports.txt"), "w", encoding="utf-8") as fh:
        for dll, funcs in pe.imports.items():
            fh.write(f"[{dll}] ({len(funcs)})\n")
            for fn in funcs:
                fh.write(f"  {fn}\n")

    classes = pe.rtti_classes()
    with open(os.path.join(OUT, "rtti_classes.tsv"), "w", encoding="utf-8") as fh:
        fh.write("class\tvtable_va\tcol_va\tmethods\tbases\tdemangled\n")
        for c in classes:
            fh.write(f"{c.name}\t0x{c.vtable_va:X}\t0x{c.col_va:X}\t{c.method_count}\t"
                     f"{';'.join(demangle(b) for b in c.base_names)}\t{demangle(c.name)}\n")
    print(f"rtti classes: {len(classes)}")

    with open(os.path.join(OUT, "resources.tsv"), "w", encoding="utf-8") as fh:
        fh.write("type\tname\tlang\tcodepage\trva\tsize\n")
        for r in pe.resources:
            p = list(r.path) + ["", "", ""]
            fh.write(f"{p[0]}\t{p[1]}\t{p[2]}\t{r.codepage}\t0x{r.rva:X}\t{r.size}\n")
    print(f"resources: {len(pe.resources)}")

    strings = []
    for off, s in pe.strings(4):
        strings.append({"rva": pe.off_to_rva(off), "text": s, "wide": False})
    for off, s in extract_wide_strings(pe.data, 3):
        strings.append({"rva": pe.off_to_rva(off), "text": s, "wide": True})
    strings.sort(key=lambda x: x["rva"])
    with open(os.path.join(OUT, "strings.json"), "w", encoding="utf-8") as fh:
        json.dump(strings, fh, ensure_ascii=False, indent=0)
    print(f"strings: {len(strings)}")

    with open(os.path.join(OUT, "exports.txt"), "w", encoding="utf-8") as fh:
        for name, rva in sorted(pe.exports.items()):
            fh.write(f"0x{rva:X}\t{name}\n")


if __name__ == "__main__":
    main()
