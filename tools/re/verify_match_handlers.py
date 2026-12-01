"""Prove the matched launcher handlers are byte-identical to Silkroad.exe.

`native_match/launcher_handlers.cpp` is compiled with the original toolchain
(MSVC 8.0 / VS2005, x86, /O2 /GS-) and every function is compared with the
shipped image at the address the message map gives. The only bytes allowed to
differ are the four-byte IAT slots inside ``call dword ptr [__imp_...]``: the
object leaves them zero and records a DIR32 relocation, while the linked image
holds the resolved address. The check verifies that shape instead of ignoring
ranges blindly.

The report lands in evidence/matching-handlers/report.json.
"""
from __future__ import annotations

import hashlib
import json
import os
import struct
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXE = ROOT / "Silkroad.exe"
SOURCE = ROOT / "native_match" / "launcher_handlers.cpp"
INCLUDE = ROOT / "native_match"
OUT_DIR = ROOT / "build" / "matching"
OBJ = OUT_DIR / "launcher_handlers.obj"
EVIDENCE = ROOT / "evidence" / "matching-handlers"

VS2005 = Path(os.environ.get("LAUNCHER_MSVC8", r"C:\Program Files (x86)\Microsoft Visual Studio 8"))
CL = VS2005 / "VC" / "bin" / "cl.exe"
IDE = VS2005 / "Common7" / "IDE"

# message_maps.json: 0x464 / WM_SETCURSOR / 0xBC19 on .?AVCImgStaticWnd@@
FUNCTIONS = (
    ("OnSelect", "?OnSelect@CImgStaticWnd@@", 0x444D40, 29),
    ("OnSetCursor", "?OnSetCursor@CImgStaticWnd@@", 0x444A20, 21),
    ("OnNullBrush", "?OnNullBrush@CImgStaticWnd@@", 0x444A40, 11),
)
IMAGE_REL_I386_DIR32 = 0x0006


class Coff:
    """The little of a COFF object this check needs: sections, symbols, relocs."""

    def __init__(self, path: Path) -> None:
        self.data = path.read_bytes()
        (_, nsections, _, symptr, nsyms, optsize, _) = struct.unpack_from("<HHIIIHH", self.data, 0)
        self.sections = []
        for index in range(nsections):
            off = 20 + optsize + index * 40
            rawsize, rawptr, relptr, _ = struct.unpack_from("<IIII", self.data, off + 16)
            self.sections.append({
                "name": self.data[off:off + 8].rstrip(b"\0").decode("latin-1"),
                "data": self.data[rawptr:rawptr + rawsize],
                "rel_ptr": relptr,
                "nrel": struct.unpack_from("<H", self.data, off + 32)[0],
            })
        strtab_off = symptr + nsyms * 18
        strtab_size = struct.unpack_from("<I", self.data, strtab_off)[0]
        strtab = self.data[strtab_off:strtab_off + strtab_size]

        def name_of(raw: bytes) -> str:
            if raw[:4] == b"\0\0\0\0":
                offset = struct.unpack_from("<I", raw, 4)[0]
                end = strtab.find(b"\0", offset)
                return strtab[offset:end].decode("latin-1")
            return raw.rstrip(b"\0").decode("latin-1")

        self.symbols = []
        for index in range(nsyms):
            off = symptr + index * 18
            value, section, kind, _storage, _naux = struct.unpack_from("<IhHBB", self.data, off + 8)
            self.symbols.append({"name": name_of(self.data[off:off + 8]), "value": value,
                                 "section": section, "type": kind})

    def relocations(self, section: dict) -> list[tuple[int, int]]:
        out = []
        for index in range(section["nrel"]):
            va, _symbol, kind = struct.unpack_from("<IIH", self.data, section["rel_ptr"] + index * 10)
            out.append((va, kind))
        return out


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest().upper()


def compiler() -> tuple[str, dict[str, str]]:
    if not CL.is_file():
        raise SystemExit(f"FAIL: MSVC 8.0 compiler missing at {CL} (set LAUNCHER_MSVC8)")
    env = os.environ.copy()
    env["PATH"] = f"{IDE};{CL.parent};{env.get('PATH', '')}"
    landed = subprocess.run([str(CL)], capture_output=True, text=True, env=env)
    banner = landed.stdout + landed.stderr
    version = next((line.strip() for line in banner.splitlines() if line.startswith("Microsoft")),
                   "MSVC 8.0")
    return version, env


def compile_object(env: dict[str, str]) -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    command = [str(CL), "/nologo", "/c", "/O2", "/GS-", f"/I{INCLUDE}", f"/Fo{OBJ}", str(SOURCE)]
    result = subprocess.run(command, capture_output=True, text=True, env=env)
    if result.returncode != 0 or not OBJ.is_file():
        print(result.stdout)
        print(result.stderr)
        raise SystemExit(f"FAIL: cl.exe exited {result.returncode}")


def compare(coff: Coff, image: bytes, base: int, prefix: str, va: int, size: int) -> dict:
    symbol = next((entry for entry in coff.symbols
                   if entry["type"] == 0x20 and entry["name"].startswith(prefix)), None)
    if symbol is None:
        return {"va": va, "size": size, "error": "function symbol missing from the object"}

    section = coff.sections[symbol["section"] - 1]
    produced = section["data"][symbol["value"]:]
    original = image[va - base:va - base + size]
    if len(produced) != size:
        return {"va": va, "size": size,
                "error": f"compiled function is {len(produced)} bytes, the binary has {size}"}

    relocations = [rva for rva, kind in coff.relocations(section)
                   if kind == IMAGE_REL_I386_DIR32]
    covered = {rva + byte for rva in relocations for byte in range(4)}
    mismatched = [index for index in range(size)
                  if produced[index] != original[index] and index not in covered]

    bad_relocs = []
    for rva in relocations:
        if rva < 2 or produced[rva:rva + 4] != b"\0\0\0\0" or original[rva - 2:rva] != b"\xff\x15":
            bad_relocs.append(rva)

    record = {
        "symbol": symbol["name"],
        "va": va,
        "size": size,
        "mismatched_bytes": mismatched,
        "relocation_offsets": relocations,
        "relocations_well_formed": not bad_relocs,
        "verified": not mismatched and not bad_relocs,
    }
    if bad_relocs:
        record["error"] = f"unexpected relocation shape at {[hex(r) for r in bad_relocs]}"
    return record


def main() -> int:
    failures: list[str] = []
    if not EXE.is_file() or not SOURCE.is_file():
        print("FAIL: Silkroad.exe or native_match/launcher_handlers.cpp missing")
        return 1

    version, env = compiler()
    compile_object(env)

    import pefile  # local import: the verifier is the only place that needs it

    pe = pefile.PE(str(EXE), fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    image = EXE.read_bytes()

    coff = Coff(OBJ)
    results = []
    for name, prefix, va, size in FUNCTIONS:
        outcome = compare(coff, image, base, prefix, va, size)
        outcome["name"] = name
        results.append(outcome)
        if not outcome.get("verified"):
            failures.append(f"{name} at {va:#x}: {outcome.get('error', 'bytes differ')}")

    for entry in results:
        state = "MATCH" if entry.get("verified") else "FAIL"
        print(f"{entry['name']:<11} {entry['va']:#08x} {entry['size']:>3} bytes  {state}"
              + (f"  relocs={[hex(r) for r in entry.get('relocation_offsets', [])]}"
                 if entry.get("relocation_offsets") else ""))

    EVIDENCE.mkdir(parents=True, exist_ok=True)
    report = {
        "timestamp": datetime.now(timezone.utc).isoformat(),
        "compiler": version,
        "compiler_path": str(CL),
        "image": {"path": str(EXE), "sha256": sha256(EXE)},
        "functions": results,
        "failures": failures,
    }
    (EVIDENCE / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

    print(f"compiler: {version}")
    print(f"matched {sum(1 for r in results if r.get('verified'))}/{len(results)} functions, "
          f"{len(failures)} failures")
    for failure in failures:
        print("FAIL:", failure)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
