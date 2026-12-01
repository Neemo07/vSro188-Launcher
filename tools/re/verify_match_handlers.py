"""Prove the matched launcher handlers are byte-identical to Silkroad.exe.

`native_match/launcher_handlers.cpp` is compiled with the original toolchain
(MSVC 8.0 / VS2005, x86, /O2 /GS-) and every function is compared with the
shipped image at the address the message map gives.

Two kinds of four-byte fields are allowed to differ, and both are checked
instead of ignored:

* a DIR32 slot inside ``call dword ptr [__imp_...]``: the object leaves it zero
  and records a relocation, while the linked image holds the resolved IAT
  address. The check requires ``ff 15`` before the slot and the recorded IAT
  address in it.
* a REL32 displacement inside an external ``call`` / ``jmp``: the object leaves
  it zero and records a relocation, while the image holds the displacement to
  the callee. The check requires the recorded callee address, so a wrong call
  target fails even when the instruction shape looks right.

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

IMAGE_REL_I386_DIR32 = 0x0006
IMAGE_REL_I386_REL32 = 0x0014

# The address of every field comes from message_maps.json and from the
# instructions themselves. "iat" maps a DIR32 field offset to the expected IAT
# address; "calls" maps a REL32 field offset to the expected callee address.
FUNCTIONS = (
    {
        "name": "OnSelect",
        "symbol": "?OnSelect@CImgStaticWnd@@",
        "va": 0x444D40, "size": 29,
        "iat": {0x14: (0x4945C0, "InvalidateRect")},
        "calls": {},
    },
    {
        "name": "OnSetCursor",
        "symbol": "?OnSetCursor@CImgStaticWnd@@",
        "va": 0x444A20, "size": 21,
        "iat": {0x09: (0x494590, "SetCursor")},
        "calls": {},
    },
    {
        "name": "OnNullBrush",
        "symbol": "?OnNullBrush@CImgStaticWnd@@",
        "va": 0x444A40, "size": 11,
        "iat": {0x04: (0x4940A8, "GetStockObject")},
        "calls": {},
    },
    {
        "name": "OnCreate",
        "symbol": "?OnCreate@CImgStaticWnd@@",
        "va": 0x444B60, "size": 8,
        "iat": {},
        "calls": {0x01: (0x458BBE, "CWnd::Default")},
    },
    {
        "name": "OnNotifyParent",
        "symbol": "?OnNotifyParent@CImgStaticWnd@@",
        "va": 0x444D00, "size": 60,
        "iat": {
            0x09: (0x4945A0, "GetParent"),
            0x28: (0x4945D4, "SendMessageA"),
            0x36: (0x4945C0, "InvalidateRect"),
        },
        "calls": {0x0F: (0x458C62, "CWnd::FromHandle")},
    },
    {
        "name": "OnMouseMove",
        "symbol": "?OnMouseMove@CImgStaticWnd@@",
        "va": 0x444B70, "size": 124,
        "iat": {
            0x25: (0x494560, "PtInRect"),
            0x35: (0x494568, "ReleaseCapture"),
            0x48: (0x494580, "RedrawWindow"),
            0x65: (0x494580, "RedrawWindow"),
            0x6F: (0x494574, "SetCapture"),
        },
        "calls": {
            0x04: (0x458BBE, "CWnd::Default"),
            0x75: (0x458C62, "CWnd::FromHandle"),
        },
    },
)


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

    def relocations(self, section: dict) -> list[tuple[int, int, int]]:
        out = []
        for index in range(section["nrel"]):
            va, symbol, kind = struct.unpack_from("<IIH", self.data,
                                                 section["rel_ptr"] + index * 10)
            out.append((va, symbol, kind))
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


def compare(coff: Coff, image: bytes, base: int, spec: dict) -> dict:
    va, size = spec["va"], spec["size"]
    symbol = next((entry for entry in coff.symbols
                   if entry["type"] == 0x20 and entry["name"].startswith(spec["symbol"])), None)
    if symbol is None:
        return {"va": va, "size": size, "error": "function symbol missing from the object"}

    section = coff.sections[symbol["section"] - 1]
    produced = section["data"][symbol["value"]:symbol["value"] + size]
    original = image[va - base:va - base + size]
    if len(produced) != size:
        return {"va": va, "size": size,
                "error": f"compiled function is {len(produced)} bytes, the binary has {size}"}

    relocations = {}
    for rva, symidx, kind in coff.relocations(section):
        if symbol["value"] <= rva < symbol["value"] + size:
            relocations[rva - symbol["value"]] = (kind, coff.symbols[symidx]["name"])

    covered: set[int] = set()
    iat_targets: list[dict] = []
    call_targets: list[dict] = []
    problems: list[str] = []
    seen_iat: set[int] = set()
    seen_calls: set[int] = set()

    for off, (kind, symname) in sorted(relocations.items()):
        if kind == IMAGE_REL_I386_DIR32 and off in spec["iat"]:
            seen_iat.add(off)
            expected, label = spec["iat"][off]
            slot = struct.unpack_from("<I", original, off)[0]
            if produced[off:off + 4] != b"\0\0\0\0":
                problems.append(f"IAT slot at {off:#x} is not zero in the object")
            elif original[off - 2:off] != b"\xff\x15":
                problems.append(f"IAT slot at {off:#x} is not a call through [__imp_...]")
            elif slot != expected:
                problems.append(f"IAT slot at {off:#x} points at {slot:#x}, expected {expected:#x}")
            iat_targets.append({"offset": off, "symbol": symname, "label": label, "target": slot})
            covered.update(range(off, off + 4))
        elif kind == IMAGE_REL_I386_REL32 and off in spec["calls"]:
            seen_calls.add(off)
            expected, label = spec["calls"][off]
            target = va + off + 4 + struct.unpack_from("<i", original, off)[0]
            if produced[off:off + 4] != b"\0\0\0\0":
                problems.append(f"call target at {off:#x} is not zero in the object")
            elif original[off - 1] not in (0xE8, 0xE9):
                problems.append(f"call target at {off:#x} is not call/jmp rel32")
            elif target != expected:
                problems.append(f"call at {off:#x} targets {target:#x}, expected {expected:#x}")
            call_targets.append({"offset": off, "symbol": symname, "label": label, "target": target})
            covered.update(range(off, off + 4))
        else:
            problems.append(f"unexpected relocation {kind:#06x} at {off:#x} ({symname})")

    for off in sorted(set(spec["iat"]) - seen_iat):
        problems.append(f"IAT slot at {off:#x} has no DIR32 relocation")
    for off in sorted(set(spec["calls"]) - seen_calls):
        problems.append(f"call target at {off:#x} has no REL32 relocation")

    mismatched = [index for index in range(size)
                  if produced[index] != original[index] and index not in covered]

    record = {
        "symbol": symbol["name"],
        "va": va,
        "size": size,
        "mismatched_bytes": mismatched,
        "iat_targets": iat_targets,
        "call_targets": call_targets,
        "verified": not mismatched and not problems,
    }
    if problems:
        record["errors"] = problems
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
    for spec in FUNCTIONS:
        outcome = compare(coff, image, base, spec)
        outcome["name"] = spec["name"]
        results.append(outcome)
        if not outcome.get("verified"):
            detail = outcome.get("error") or "; ".join(outcome.get("errors", [])) or "bytes differ"
            failures.append(f"{spec['name']} at {spec['va']:#x}: {detail}")

    for entry in results:
        state = "MATCH" if entry.get("verified") else "FAIL"
        fields = len(entry.get("iat_targets", [])) + len(entry.get("call_targets", []))
        print(f"{entry['name']:<15} {entry['va']:#08x} {entry['size']:>3} bytes  {state}"
              f"  fields={fields}")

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
