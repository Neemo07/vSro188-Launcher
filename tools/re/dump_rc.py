"""Emit the launcher's original .rsrc blobs as raw binary resources for MSVC rc.exe.

Every resource is kept byte-for-byte from Silkroad.exe and included under its
numeric type so CDialog / AfxFindResourceHandle behave exactly as in the
original MFC 8 executable.
"""
from __future__ import annotations

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import PE  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
RES = os.path.join(ROOT, "Silkroad", "Launcher", "app", "res")
RC = os.path.join(ROOT, "Silkroad", "Launcher", "app", "Silkroad.rc")


def main() -> None:
    os.makedirs(RES, exist_ok=True)
    pe = PE.load(os.path.join(ROOT, "Silkroad.exe"))

    rows = []
    for r in pe.resources:
        if len(r.path) < 3:
            continue
        rtype, name, lang = r.path[0], r.path[1], r.path[2]
        if not rtype.isdigit() or not name.isdigit() or not lang.isdigit():
            continue
        filename = f"r{rtype}_{name}_{lang}.bin"
        with open(os.path.join(RES, filename), "wb") as fh:
            fh.write(r.data)
        rows.append((int(rtype), int(name), int(lang), filename))

    rows.sort()
    lines = [
        "// Native resources extracted byte-for-byte from Silkroad.exe (.rsrc).",
        "#include \"Resource.h\"",
        "",
        "LANGUAGE 1042, 1",
        "",
    ]
    for rtype, name, _lang, filename in rows:
        lines.append(f'{rtype} {name} "res/{filename}"')
    with open(RC, "w", encoding="ascii", newline="\r\n") as fh:
        fh.write("\n".join(lines) + "\n")
    print(f"wrote {len(rows)} raw resources -> {os.path.relpath(RC, ROOT)}")


if __name__ == "__main__":
    main()
