"""Diff every app-owned vtable against its base to locate overridden slots.

Emits native_map/vtable_overrides.tsv: class, slot, method VA, base VA.
"""
from __future__ import annotations

import csv
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import PE  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "native_map")
IMG = 0x400000


def load_classes() -> dict[str, dict]:
    rows = list(csv.reader(open(os.path.join(OUT, "rtti_classes.tsv"), encoding="utf-8"),
                           delimiter="\t"))[1:]
    out = {}
    for r in rows:
        out[r[5]] = {
            "mangled": r[0], "vtable": int(r[1], 16), "methods": int(r[3]),
            "bases": [b for b in r[4].split(";") if b],
        }
    return out


def main() -> None:
    pe = PE.load(os.path.join(ROOT, "Silkroad.exe"))
    classes = load_classes()

    def slots(vt_va: int, n: int) -> list[int]:
        off = pe.rva_to_off(vt_va - IMG)
        import struct
        return [struct.unpack_from("<I", pe.data, off + 4 * i)[0] for i in range(n)]

    lines = ["class\tslot\tmethod_va\tbase_method_va\tkind"]
    app_prefixes = ("C",)
    skip = {"CWnd", "CDialog", "CButton", "CStatic", "CComboBox", "CDC", "CGdiObject",
            "CBitmap", "CFont", "CBrush", "CRgn", "CMenu", "CFile", "CMemFile",
            "CObject", "CCmdTarget", "CWinApp", "CWinThread", "CException",
            "CSimpleException", "CFileException", "CArchiveException", "CObArray",
            "CStringArray", "CByteArray", "CPtrArray", "CPtrList", "CMapPtrToPtr",
            "COleException", "COleDispatchException", "CMemoryException",
            "CNotSupportedException", "CInvalidArgException", "CResourceException",
            "CUserException", "CClientDC", "CWindowDC", "CPaintDC", "CHandleMap",
            "CCommonDialog", "COleDialog", "COleBusyDialog", "CEnumArray",
            "CEnumUnknown", "CArchiveStream", "COleMessageFilter", "COleControlSite",
            "COleControlContainer", "CCmdUI", "CTestCmdUI", "CDataSourceControl",
            "CAfxStringMgr", "CThreadData", "CControlSiteFactoryMgr", "COccManager",
            "CDllIsolationWrapperBase", "CComCtlWrapper", "CCommDlgWrapper",
            "COleControlSiteFactory", "IControlSiteFactory"}
    summary = []
    for name, info in sorted(classes.items(), key=lambda kv: kv[1]["vtable"]):
        if name.startswith(("std::", "ATL::", "_AFX", "type_info", "AFX_", "K::",
                            "VCPackerFM", "PAV", "PAU", "ABW", "ABV", "VCSession",
                            "CWnd::", "COleControlSite::", "COleControlContainer::",
                            "CEnumArray::", "COleMessageFilter::", "IClientNet")):
            continue
        if name in skip:
            continue
        base = info["bases"][1] if len(info["bases"]) > 1 else None
        base_info = classes.get(base) if base else None
        mine = slots(info["vtable"], info["methods"])
        theirs = slots(base_info["vtable"], base_info["methods"]) if base_info else []
        overrides = []
        for i, m in enumerate(mine):
            bm = theirs[i] if i < len(theirs) else None
            if bm is None:
                overrides.append((i, m, 0, "new"))
            elif m != bm:
                overrides.append((i, m, bm, "override"))
        summary.append((name, info["vtable"], len(mine), base, len(overrides)))
        for i, m, bm, kind in overrides:
            lines.append(f"{name}\t{i}\t0x{m:08X}\t{('0x%08X' % bm) if bm else ''}\t{kind}")
    with open(os.path.join(OUT, "vtable_overrides.tsv"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    for name, vt, n, base, k in summary:
        print(f"{name:<26} vt=0x{vt:08X} slots={n:<3} base={base or '-':<14} overrides={k}")


if __name__ == "__main__":
    main()
