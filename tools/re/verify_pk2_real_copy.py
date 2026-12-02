"""Save/restore proof on a full-size copy of the shipped Media.pk2.

The editor must work on the real archive, not just a 3 KB throwaway container.
Copying an 846 MB pk2 needs free disk space, so this proof cleans up its copy in
a finally block and never writes the shipped file.  The C++ port dumps the copy
and performs the restore; the Python reference writes the edits.

    python tools/re/verify_pk2_real_copy.py
"""
from __future__ import annotations

import hashlib
import json
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "pk2"))

import pk2_editor  # noqa: E402

CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
SOURCE = CLIENT / "Media.pk2"
WORK = CLIENT / "pk2_editor_proof"
COPY = WORK / "Media.pk2"
CPP_EDITOR = (ROOT / "build" / "x64-release" / "Silkroad" / "Pk2Tool" / "app" /
              "Release" / "PK2ipinput.exe")
NAMES = ("SV.T", "GATEPORT.TXT", "DIVISIONINFO.TXT")


def short_sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()[:16]


def expect(condition: bool, message: str) -> None:
    if not condition:
        raise SystemExit(f"FAIL: {message}")


def cpp_dump(archive: Path) -> dict:
    if not CPP_EDITOR.is_file():
        raise SystemExit(f"FAIL: PK2ipinput is not built: {CPP_EDITOR}")
    result = subprocess.run([str(CPP_EDITOR), "--dump", str(archive)],
                            capture_output=True, text=True, encoding="utf-8")
    expect(result.returncode == 0, f"PK2ipinput --dump failed: {result.stdout.strip()}")
    try:
        return json.loads(result.stdout)
    except json.JSONDecodeError as exc:
        raise SystemExit(f"FAIL: PK2ipinput --dump did not print JSON: {exc}")


def main() -> int:
    if not SOURCE.is_file():
        raise SystemExit(f"shipped archive not found: {SOURCE}")
    WORK.mkdir(parents=True, exist_ok=True)
    backup = COPY.with_name(COPY.name + pk2_editor.BACKUP_SUFFIX)
    for path in (COPY, backup):
        if path.exists():
            path.unlink()

    shutil.copy2(SOURCE, COPY)
    original = pk2_editor.load_all(SOURCE)
    copied = pk2_editor.load_all(COPY)
    for name in NAMES:
        expect(copied["raw"][name] == original["raw"][name],
               f"the copy changed {name} ({short_sha(copied['raw'][name])} != "
               f"{short_sha(original['raw'][name])})")
    size = COPY.stat().st_size
    print(f"copy: {size} bytes")

    try:
        divisions = [("DIVCOPY", ["127.0.0.1", "192.168.1.120"])]
        pk2_editor.save_all(COPY, 321, original["port"], original["content_id"], divisions)
        changed = pk2_editor.load_all(COPY)
        expect(changed["version"] == 321, f"version stayed {changed['version']}")
        expect(changed["port"] == original["port"], f"port became {changed['port']}")
        expect(changed["content_id"] == original["content_id"],
               f"content id became {changed['content_id']}")
        expect(changed["divisions"] == divisions,
               f"divisions became {changed['divisions']}")
        print(f"changed: version={changed['version']} divisions={changed['divisions']}")

        report = cpp_dump(COPY)
        expected = {
            "archive": str(COPY),
            "present": changed["present"],
            "version": changed["version"],
            "port": changed["port"],
            "content_id": changed["content_id"],
            "divisions": [{"name": name, "addresses": addresses}
                          for name, addresses in changed["divisions"]],
        }
        expect(report == expected,
               f"PK2ipinput --dump does not match: {report} != {expected}")
        print("PK2ipinput --dump matches the edited state")

        restore = subprocess.run([str(CPP_EDITOR), "--restore", str(COPY)],
                                 capture_output=True, text=True, encoding="utf-8")
        expect(restore.returncode == 0 and "restored" in restore.stdout,
               f"PK2ipinput --restore failed: {restore.stdout.strip()} "
               f"{restore.stderr.strip()}")
        restored = pk2_editor.load_all(COPY)
        for name in NAMES:
            expect(restored["raw"][name] == original["raw"][name],
                   f"{name} did not return to the shipped bytes "
                   f"({short_sha(restored['raw'][name])} != "
                   f"{short_sha(original['raw'][name])})")
        expect(restored["version"] == original["version"],
               f"version restored to {restored['version']}")
        expect(restored["port"] == original["port"],
               f"port restored to {restored['port']}")
        expect(restored["content_id"] == original["content_id"],
               f"content id restored to {restored['content_id']}")
        expect(restored["divisions"] == original["divisions"],
               f"divisions restored to {restored['divisions']}")
        print(f"restored: version={restored['version']} port={restored['port']} "
              f"content={restored['content_id']} divisions={restored['divisions']}")
        print(f"archive size: {size} -> {COPY.stat().st_size} bytes "
              "(Create appends new entry bytes; the values were restored)")
        print("PASS: save and restore work on a full-size Media.pk2 copy")
        return 0
    finally:
        for path in (COPY, backup):
            if path.exists():
                path.unlink()
        try:
            WORK.rmdir()
        except OSError:
            pass
        print("cleanup: proof copy removed")


if __name__ == "__main__":
    sys.exit(main())
