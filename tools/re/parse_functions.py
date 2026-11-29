"""Parse the Hex-Rays dump into a function index with string/global references."""
from __future__ import annotations

import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
C_PATH = os.path.join(ROOT, "Silkroad.exe.c")
OUT = os.path.join(ROOT, "native_map")

FUNC_RE = re.compile(r"^//----- \((?P<addr>[0-9A-Fa-f]{8})\) -+$", re.M)
SIG_RE = re.compile(
    r"^(?P<sig>[A-Za-z_][\w\s\*&:<>,]*?)\b(?P<name>sub_[0-9A-Fa-f]{6}|nullsub_[0-9A-Fa-f]+|"
    r"start|j_sub_[0-9A-Fa-f]+|unknown_libname_[0-9A-Fa-f]+)\s*\((?P<args>[^;{]*)\)\s*\{?",
    re.M)
REF_RE = re.compile(r"\b(?:dword|word|byte|off|unk|loc|sub|stru|flt|dbl|qword|asc|a|byte|dword)_([0-9A-Fa-f]{5,8})\b")
STR_RE = re.compile(r"\b(?:a|asc|asc_|a_)([A-Za-z0-9_@?$]{2,60})\b")


def main() -> None:
    text = open(C_PATH, encoding="utf-8", errors="replace").read()
    markers = list(FUNC_RE.finditer(text))
    strings = json.load(open(os.path.join(OUT, "strings.json"), encoding="utf-8"))
    by_rva = {}
    for s in strings:
        by_rva.setdefault(s["rva"], s["text"])
    funcs = []
    for i, m in enumerate(markers):
        start = m.end()
        end = markers[i + 1].start() if i + 1 < len(markers) else len(text)
        body = text[start:end]
        addr = int(m.group("addr"), 16)
        head = body[:400]
        sig = None
        for line in head.splitlines():
            line = line.strip()
            if "(" in line and ")" in line and not line.startswith("//"):
                sig = line
                break
        refs = sorted({int(x, 16) for x in REF_RE.findall(body)})
        strs = []
        for r in refs:
            if r in by_rva:
                strs.append(by_rva[r])
        # numeric string literals inside calls (Hex-Rays inlines short strings)
        for lit in re.findall(r'"((?:[^"\\]|\\.){3,120})"', body):
            strs.append(lit)
        funcs.append({
            "addr": addr, "end": (int(markers[i + 1].group("addr"), 16) if i + 1 < len(markers) else None),
            "sig": sig, "refs": refs, "strings": strs[:40],
        })
    with open(os.path.join(OUT, "functions.json"), "w", encoding="utf-8") as fh:
        json.dump(funcs, fh, ensure_ascii=False, indent=0)
    print("functions parsed:", len(funcs))
    with open(os.path.join(OUT, "function_index.tsv"), "w", encoding="utf-8") as fh:
        fh.write("addr\tsize\tsignature\tstrings\n")
        for f in funcs:
            size = (f["end"] - f["addr"]) if f["end"] else 0
            sig = (f["sig"] or "").replace("\t", " ")
            ss = " | ".join(s.replace("\t", " ").replace("\n", " ")[:60] for s in f["strings"][:4])
            fh.write(f"0x{f['addr']:08X}\t{size}\t{sig}\t{ss}\n")


if __name__ == "__main__":
    main()
