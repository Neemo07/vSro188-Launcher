"""Extract the vendor Replacer resources and rebuild them as an MSVC .res file.

The vendor helper is a Korean MFC build. Only the resources the merged
Silkroad.exe does not already carry are kept, byte for byte, renumbered where
the launcher's own resources would collide:

  RT_DIALOG     100 (About)   -> 1200
  RT_DIALOG     102 (updater) -> 1202
  RT_STRING     7             -> 300 (About label id 101 becomes 4789)
  RT_GROUP_ICON 129           -> 129 (unchanged)

The icon images, version info and manifest are not kept: the launcher's
Silkroad.res already carries byte-identical icons and its own version block
and (no) manifest wins for the one merged executable.

The .res stream is emitted in the same layout rc.exe produces (see make_res.py).
"""
from __future__ import annotations

import argparse
import os
import struct
import sys
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_res import align4, header  # noqa: E402
from pe import PE  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
APP = ROOT / "Silkroad" / "Replacer" / "app"
RES_DIR = APP / "res"
RES_FILE = APP / "Replacer.res"

WANTED_TYPES = {"5", "6", "14"}

# Vendor (resource type, resource name) -> merged output name. Everything else
# is dropped (icons/version/manifest already live in the launcher resources).
REMAP = {
    ("5", "100"): ("5", "1200"),
    ("5", "102"): ("5", "1202"),
    ("6", "7"): ("6", "300"),
    ("14", "129"): ("14", "129"),
}


def default_binary() -> Path:
    return Path.home() / "Downloads" / "Client" / "Replacer.exe.vendor"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=default_binary())
    args = parser.parse_args()

    pe = PE.load(str(args.binary))
    rows: list[tuple[int, int, int, bytes]] = []
    for resource in pe.resources:
        if len(resource.path) != 3:
            continue
        rtype, name, lang = resource.path
        if rtype not in WANTED_TYPES or not (rtype.isdigit() and name.isdigit() and lang.isdigit()):
            continue
        mapped = REMAP.get((rtype, name))
        if mapped is None:
            continue
        rows.append((int(mapped[0]), int(mapped[1]), int(lang), resource.data))

    missing = set(REMAP.values()) - {(str(t), str(n)) for t, n, _, _ in rows}
    if missing:
        raise SystemExit(f"missing resources: {sorted(missing)}")

    rows.sort(key=lambda item: (item[0], item[1], item[2]))

    RES_DIR.mkdir(parents=True, exist_ok=True)
    payload = bytearray(header(0, 0, 0, 0))
    for rtype, name, lang, data in rows:
        (RES_DIR / f"r{rtype}_{name}_{lang}.bin").write_bytes(data)
        payload += header(len(data), rtype, name, lang)
        payload += data
        payload += b"\0" * (align4(len(data)) - len(data))

    RES_FILE.write_bytes(payload)
    print(f"wrote {len(rows)} resources -> {RES_FILE.relative_to(ROOT)} ({len(payload)} bytes)")

    # Re-read the emitted stream and prove every payload survived untouched.
    raw = RES_FILE.read_bytes()
    off = 0
    seen: list[tuple[int, int, int, bytes]] = []
    while off + 32 <= len(raw):
        size, _header_size = struct.unpack_from("<II", raw, off)
        rtype = struct.unpack_from("<H", raw, off + 10)[0]
        name = struct.unpack_from("<H", raw, off + 14)[0]
        lang = struct.unpack_from("<H", raw, off + 22)[0]
        off += 32
        if size == 0 and rtype == 0 and name == 0:
            continue
        seen.append((rtype, name, lang, raw[off:off + size]))
        off += align4(size)

    expected = {(t, n, l): d for t, n, l, d in rows}
    checked = 0
    verified = 0
    for rtype, name, lang, data in seen:
        key = (rtype, name, lang)
        if key not in expected:
            continue
        verified += 1
        if data != expected[key]:
            raise SystemExit(f"payload mismatch for {key}")
        checked += len(data)

    for key, data in expected.items():
        found = any((t, n, l) == key for t, n, l, _ in seen)
        if not found:
            raise SystemExit(f"missing entry {key} in {RES_FILE.name}")

    print(f"verified {verified} entries, {checked} payload bytes identical to the vendor")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
