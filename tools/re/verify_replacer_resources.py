"""Prove the built x64 helper carries the vendor Replacer resources verbatim.

`tools/re/extract_replacer_resources.py` rebuilds `Replacer.res` from the vendor
binary; this verifier checks the *linked* executable, so a broken .res wiring or
a stale build cannot pass the gates:

* the build is a 64-bit GUI image
* dialog 100 (About), dialog 102 (updater), string table 7, icon images 1-6,
  icon group 129 and the manifest slot are byte-identical to
  `Replacer.exe.vendor`
"""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "re"))

from pe import PE  # noqa: E402

VENDOR = Path.home() / "Downloads" / "Client" / "Replacer.exe.vendor"
BUILT = ROOT / "build" / "x64-release" / "Silkroad" / "Replacer" / "app" / "Release" / "Replacer.exe"

ENTRIES = [
    ("5", "100", "1042", "About dialog"),
    ("5", "102", "1042", "updater dialog"),
    ("6", "7", "1042", "About menu string"),
    ("3", "1", "1042", "icon image 1"),
    ("3", "2", "1042", "icon image 2"),
    ("3", "3", "1042", "icon image 3"),
    ("3", "4", "1042", "icon image 4"),
    ("3", "5", "1042", "icon image 5"),
    ("3", "6", "1042", "icon image 6"),
    ("14", "129", "1042", "icon group"),
    ("24", "1", "1033", "manifest"),
]


def main() -> int:
    for required in (VENDOR, BUILT):
        if not required.is_file():
            print(f"FAIL: missing {required}")
            return 2

    vendor = PE.load(str(VENDOR))
    built = PE.load(str(BUILT))
    failures: list[str] = []

    if not built.is_64:
        failures.append("built Replacer.exe is not PE32+")
    if built.subsystem != 2:
        failures.append(f"subsystem is {built.subsystem}, expected 2 (GUI)")

    checked = 0
    for rtype, name, lang, label in ENTRIES:
        source = vendor.resource(rtype, name, lang)
        target = built.resource(rtype, name, lang)
        if source is None:
            failures.append(f"vendor lost {label} ({rtype}/{name}/{lang})")
            continue
        if target is None:
            failures.append(f"build is missing {label} ({rtype}/{name}/{lang})")
            continue
        if source.data != target.data:
            failures.append(f"{label} differs ({len(target.data)} vs {len(source.data)} bytes)")
            continue
        checked += len(source.data)
        print(f"ok   {label}: {len(source.data)} bytes identical")

    for failure in failures:
        print(f"FAIL: {failure}")
    print(f"resources={len(ENTRIES)} bytes={checked} failures={len(failures)}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
