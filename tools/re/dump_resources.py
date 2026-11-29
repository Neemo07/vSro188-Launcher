"""Decode .rsrc: dialog templates, menus, string tables, version info."""
from __future__ import annotations

import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import PE  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "native_map")
os.makedirs(OUT, exist_ok=True)

RT_NAMES = {
    "1": "CURSOR", "2": "BITMAP", "3": "ICON", "4": "MENU", "5": "DIALOG",
    "6": "STRING", "7": "FONTDIR", "8": "FONT", "9": "ACCELERATOR",
    "10": "RCDATA", "11": "MESSAGETABLE", "12": "GROUP_CURSOR",
    "14": "GROUP_ICON", "16": "VERSION", "17": "DLGINCLUDE",
    "19": "PLUGPLAY", "20": "VXD", "21": "ANICURSOR", "22": "ANIICON",
    "23": "HTML", "24": "MANIFEST",
}


def read_sz(buf: bytes, off: int) -> tuple[str, int]:
    """Read a NUL-terminated UTF-16 string."""
    out = []
    while off + 1 < len(buf):
        ch = struct.unpack_from("<H", buf, off)[0]
        off += 2
        if ch == 0:
            break
        out.append(chr(ch))
    return "".join(out), off


def align4(off: int) -> int:
    return (off + 3) & ~3


def parse_dialog(data: bytes) -> dict:
    """Parse a DLGTEMPLATE (extended or classic) into a readable structure."""
    style, exstyle, cdit, x, y, cx, cy = struct.unpack_from("<IIHHHHH", data, 0)
    off = 18
    menu, off = read_sz(data, off)
    cls, off = read_sz(data, off)
    title, off = read_sz(data, off)
    if style & 0x40:  # DS_SETFONT
        pointsize, = struct.unpack_from("<H", data, off)
        off += 2
        typeface, off = read_sz(data, off)
        off = align4(off)
        font = {"size": pointsize, "face": typeface}
    else:
        font = None
    controls = []
    for _ in range(cdit):
        off = align4(off)
        cstyle, cexstyle, cx_, cy_, cw, ch, cid = struct.unpack_from("<IIhhhhH", data, off)
        off += 18
        ccls, off = read_sz(data, off)
        ctext, off = read_sz(data, off)
        extra = b""
        if cstyle & 0x40:  # WS_EX_? actually DS_SETFONT on control
            pass
        # creation data
        if off + 1 < len(data):
            cb, = struct.unpack_from("<H", data, off)
            off += 2
            if cb:
                extra = data[off:off + cb]
                off += cb
        controls.append({
            "id": cid, "class": ccls or "STATIC", "text": ctext,
            "style": f"0x{cstyle:08X}", "exstyle": f"0x{cexstyle:08X}",
            "x": cx_, "y": cy_, "cx": cw, "cy": ch,
            "data": extra.hex(),
        })
    return {"style": f"0x{style:08X}", "exstyle": f"0x{exstyle:08X}",
            "x": x, "y": y, "cx": cx, "cy": cy, "menu": menu, "class": cls,
            "title": title, "font": font, "controls": controls}


def parse_menu(data: bytes) -> list:
    """Parse a classic MENU resource into nested items."""
    items = []
    off = 0

    def read_item(off: int, depth: int) -> int:
        while off + 4 <= len(data):
            flags, = struct.unpack_from("<H", data, off)
            off += 2
            if flags & 0x10:  # MF_POPUP
                text, off = read_sz(data, off)
                children = []
                sub = {"flags": f"0x{flags:04X}", "text": text, "children": children}
                items.append(sub)
                off = read_item(off, depth + 1)
            else:
                if flags & 0x400:  # MF_SEPARATOR
                    items.append({"flags": f"0x{flags:04X}", "text": "-"})
                    continue
                text, off = read_sz(data, off)
                items.append({"flags": f"0x{flags:04X}", "text": text})
        return off

    read_item(0, 0)
    return items


def parse_string_table(data: bytes) -> list[str]:
    out = []
    off = 0
    while off + 2 <= len(data):
        length, = struct.unpack_from("<H", data, off)
        off += 2
        if length == 0:
            out.append("")
            continue
        out.append(data[off:off + length * 2].decode("utf-16-le", "replace"))
        off += length * 2
    return out


def parse_version(data: bytes) -> dict:
    """Extract the VS_FIXEDFILEINFO + StringFileInfo pairs."""
    info = {}
    if len(data) < 40:
        return info
    # signature at 0, then VS_VERSIONINFO structure; walk string file info
    def walk(off: int, end: int, depth: int, path: list[str]):
        while off + 6 <= end:
            start = off
            length, value_len, vtype = struct.unpack_from("<HHH", data, off)
            if length == 0:
                break
            key, p = read_sz(data, off + 6)
            p = align4(p)
            if vtype == 1 and key:  # text value
                if value_len:
                    val = data[p:p + value_len * 2].decode("utf-16-le", "replace").rstrip("\0")
                else:
                    val = ""
                info["/".join(path + [key])] = val
                off = start + length
            else:
                walk(p, start + length, depth + 1, path + ([key] if key else []))
                off = start + length
    walk(0, len(data), 0, [])
    return info


def main() -> None:
    pe = PE.load(os.path.join(ROOT, "Silkroad.exe"))
    out = {"dialogs": {}, "menus": {}, "strings": {}, "version": {}, "other": []}
    for r in pe.resources:
        rtype = RT_NAMES.get(r.path[0], r.path[0])
        name = r.path[1] if len(r.path) > 1 else ""
        lang = r.path[2] if len(r.path) > 2 else ""
        key = f"{rtype}/{name}/{lang}"
        try:
            if rtype == "DIALOG":
                out["dialogs"][key] = parse_dialog(r.data)
            elif rtype == "MENU":
                out["menus"][key] = parse_menu(r.data)
            elif rtype == "STRING":
                out["strings"][key] = parse_string_table(r.data)
            elif rtype == "VERSION":
                out["version"][key] = parse_version(r.data)
            else:
                out["other"].append({"key": key, "size": len(r.data),
                                     "head": r.data[:32].hex()})
        except Exception as exc:  # noqa: BLE001
            out["other"].append({"key": key, "size": len(r.data), "error": str(exc)})
    with open(os.path.join(OUT, "resources.json"), "w", encoding="utf-8") as fh:
        json.dump(out, fh, ensure_ascii=False, indent=1)
    print("dialogs:", len(out["dialogs"]), "menus:", len(out["menus"]),
          "string tables:", len(out["strings"]), "version:", len(out["version"]))

    lines: list[str] = []
    for k, v in out["dialogs"].items():
        lines.append(f"\n=== {k}  title={v['title']!r} size={v['cx']}x{v['cy']} "
                     f"style={v['style']} font={v['font']}")
        for c in v["controls"]:
            lines.append(f"   [{c['id']:5}] {c['class']:<14} {c['text']!r:<40} "
                         f"({c['x']},{c['y']},{c['cx']},{c['cy']}) style={c['style']}")
    for k, v in out["version"].items():
        lines.append(f"\n=== {k}")
        for kk, vv in v.items():
            lines.append(f"   {kk} = {vv!r}")
    for k, v in out["strings"].items():
        lines.append(f"\n=== {k}")
        for i, s in enumerate(v):
            if s:
                lines.append(f"   {i}: {s!r}")
    with open(os.path.join(OUT, "resources_report.txt"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print("wrote native_map/resources_report.txt")


if __name__ == "__main__":
    main()
