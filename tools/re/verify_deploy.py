"""Verify the deployed merged launcher binary and the immutable client hashes.

Merged build: there is no separate Replacer.exe anymore - the updater phase
runs from Silkroad.exe itself (see BSClientApp.cpp dispatch). The vendor
Replacer.exe.vendor reference copy is still hash-checked, untouched.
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
GFX_SHA256 = "D20E592297A5CA10EEA0C12FA74DAD945E5B7BE6314E76D41DF7CF236C3D8A1D"  # Phase 67 error-reporting build
VENDOR_SHA256 = "B568F2058E8F317E96514FBFC58EE33618C9245B89C350065FF2961D3E52E9BF"


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest().upper()


def main() -> int:
    failures: list[str] = []
    for path in (BUILT, DEPLOYED, REPLACER_VENDOR, GFX):
        if not path.is_file():
            failures.append(f"missing {path}")

    if not failures:
        built = sha256(BUILT)
        deployed = sha256(DEPLOYED)
        vendor = sha256(REPLACER_VENDOR)
        gfx = sha256(GFX)
        print(f"built            {BUILT.stat().st_size} {built}")
        print(f"deployed         {DEPLOYED.stat().st_size} {deployed}")
        print(f"replacer vendor  {REPLACER_VENDOR.stat().st_size} {vendor}")
        print(f"gfx              {gfx}")
        if built != deployed:
            failures.append("deployed Silkroad.exe does not match the build output")
        if vendor != VENDOR_SHA256:
            failures.append(f"Replacer.exe.vendor hash changed: {vendor}")
        if gfx != GFX_SHA256:
            failures.append(f"GFXFileManager.dll hash changed: {gfx}")

    print(f"failures={len(failures)}")
    for failure in failures:
        print("FAIL:", failure)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
