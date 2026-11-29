"""Verify the deployed launcher binary and the GFXFileManager boundary hash."""
from __future__ import annotations

import hashlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILT = ROOT / "build" / "x64-release" / "Silkroad" / "Launcher" / "app" / "Release" / "Silkroad.exe"
CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
DEPLOYED = CLIENT / "Silkroad.exe"
GFX = CLIENT / "GFXFileManager.dll"
GFX_SHA256 = "E5943B31543BA496D21B3093BFC838DCFB665AE5DCF82BAEFACA64AD6EE133DC"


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
        print(f"built    {BUILT.stat().st_size} {built}")
        print(f"deployed {DEPLOYED.stat().st_size} {deployed}")
        print(f"gfx      {gfx}")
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
