"""Documentation consistency check.

The README is the operator entry point and `.todo.md` is the live checklist, so
both drift easily. This keeps them tied to the tree:

* every `tools/re/verify_*.py` script is listed in the verifier table
* the deployment hashes still match the files that must not change
* `.todo.md` stays parseable by `horus_todo.py` (marker, checked and open items)
"""
from __future__ import annotations

import hashlib
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
README = ROOT / "README.md"
TODO = ROOT / ".todo.md"
TOOLS = ROOT / "tools" / "re"
CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")

GFX_SHA = "D20E592297A5CA10EEA0C12FA74DAD945E5B7BE6314E76D41DF7CF236C3D8A1D"  # Phase 67 error-reporting build
SILKCFG_SHA = "B0D83206436F2AE1EB58D4CE0E5557DFB6E3C9BFB7909F3CBCF08A9311521D08"


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest().upper()


def main() -> int:
    failures: list[str] = []
    readme = README.read_text(encoding="utf-8")

    scripts = sorted(p.name for p in TOOLS.glob("verify_*.py"))
    if not scripts:
        failures.append("no verifier scripts found under tools/re")
    for name in scripts:
        if name not in readme:
            failures.append(f"README does not reference {name} in the run table")

    # The README keeps the file-manager hash in full and silkcfg.dat abbreviated.
    if GFX_SHA not in readme:
        failures.append(f"README lost the deployment hash {GFX_SHA[:16]}")
    if SILKCFG_SHA[:8] not in readme:
        failures.append(f"README lost the silkcfg hash {SILKCFG_SHA[:8]}")

    if not (CLIENT / "GFXFileManager.dll").exists():
        failures.append("client GFXFileManager.dll missing")
    elif sha256(CLIENT / "GFXFileManager.dll") != GFX_SHA:
        failures.append("client GFXFileManager.dll changed")

    todo = TODO.read_text(encoding="utf-8")
    if "horus-todo" not in todo:
        failures.append(".todo.md lost the horus-todo marker")
    done = len(re.findall(r"^- \[x\]", todo, re.MULTILINE))
    open_items = len(re.findall(r"^- \[ \]", todo, re.MULTILINE))
    if done + open_items == 0:
        failures.append(".todo.md has no checklist items")
    print(f"verifiers={len(scripts)} todo done={done} open={open_items}")

    for failure in failures:
        print(f"FAIL: {failure}")
    print("docs consistent" if not failures else f"failures={len(failures)}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
