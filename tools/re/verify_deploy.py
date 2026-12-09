"""Verify the deployed merged launcher binary and the immutable client hashes.

Merged build: there is no separate Replacer.exe anymore - the updater phase
runs from Silkroad.exe itself (see BSClientApp.cpp dispatch). The vendor
Replacer.exe.vendor reference copy is hash-checked whenever this client
carries it; its absence (seen transiently on the clean client) is reported
but is not a deployment failure. A present copy must match the pin.
"""
from __future__ import annotations

import hashlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILT = ROOT / "build" / "x64-release" / "Silkroad" / "Launcher" / "app" / "Release" / "Silkroad.exe"
CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
DEPLOYED = CLIENT / "Silkroad.exe"
REPLACER_VENDOR = CLIENT / "Replacer.exe.vendor"
GFX = CLIENT / "GFXFileManager.dll"
GFX_SHA256 = "B0BDF805E4F4970B25BEAA06091BE8B6AD2EA57A49F30826F815B97FACB9BCF5"  # 458752-byte vendor build currently in the client folder; launcher built-in since Phase 69, does not load it
VENDOR_SHA256 = "B568F2058E8F317E96514FBFC58EE33618C9245B89C350065FF2961D3E52E9BF"


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest().upper()


def main() -> int:
    failures: list[str] = []
    for path in (BUILT, DEPLOYED, GFX):
        if not path.is_file():
            failures.append(f"missing {path}")

    if not failures:
        built = sha256(BUILT)
        deployed = sha256(DEPLOYED)
        gfx = sha256(GFX)
        print(f"built            {BUILT.stat().st_size} {built}")
        print(f"deployed         {DEPLOYED.stat().st_size} {deployed}")
        if REPLACER_VENDOR.is_file():
            vendor = sha256(REPLACER_VENDOR)
            print(f"replacer vendor  {REPLACER_VENDOR.stat().st_size} {vendor}")
            if vendor != VENDOR_SHA256:
                failures.append(f"Replacer.exe.vendor hash changed: {vendor}")
        else:
            print("replacer vendor  absent from this client (pin not applicable)")
        print(f"gfx              {gfx}")
        if built != deployed:
            failures.append("deployed Silkroad.exe does not match the build output")
        if gfx != GFX_SHA256:
            failures.append(f"GFXFileManager.dll hash changed: {gfx}")

    print(f"failures={len(failures)}")
    for failure in failures:
        print("FAIL:", failure)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
