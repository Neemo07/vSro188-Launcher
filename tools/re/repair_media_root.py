"""Remove the bogus Media.pk2 root entry left by the old root-import bug.

The old helper appended a chained directory block but filled its first slot
with uninitialized data. This tool backs up both directory blocks, decrypts the
chain block with the PK2 Blowfish key, clears only the invalid slot, writes the
block back, and verifies the listing and a payload file through the shipped
GFXFileManager.dll afterwards.
"""
from __future__ import annotations

import hashlib
import json
import struct
import sys
from pathlib import Path

ROOT = Path(r"C:\Users\ImPro\Desktop\vSro188-SilkroadLauncher-Source")
CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
ARCHIVE = CLIENT / "Media.pk2"
DLL = CLIENT / "GFXFileManager.dll"
EVIDENCE = ROOT / "evidence" / "live-patch-20261201"
ROOT_BACKUP = EVIDENCE / "Media.rootblock.bak"
CHAIN_BACKUP = EVIDENCE / "Media.chainblock.bak"
PAYLOAD = Path(r"C:\Users\ImPro\Downloads\Compressed\Server Files\Patch_Internal\Media\TESTAT.txt")

HEADER = 256
BLOCK = 2560
ENTRY = 128
BASE_KEY = bytes([0x03, 0xF8, 0xE4, 0x44, 0x88, 0x99, 0x3F, 0x64, 0xFE, 0x35])
PASSWORD = b"169841"

sys.path.insert(0, str(ROOT / "tools" / "pk2"))
from pk2io import _decipher, _encipher, _key_schedule, Pk2  # noqa: E402

KEY = bytes(a ^ b for a, b in zip(PASSWORD, BASE_KEY))
P, S = _key_schedule(KEY)
SVT_P, SVT_S = _key_schedule(b"SILKROAD")
# Keep the loaded DLL and its ctypes thunks alive until the interpreter exits;
# freeing them while a Pk2 instance is collected crashes inside ctypes.
KEEP: list[object] = []


def crypt(data: bytes, encipher: bool) -> bytes:
    out = bytearray()
    for pos in range(0, len(data), 8):
        left, right = struct.unpack_from("<II", data, pos)
        left, right = ((_encipher if encipher else _decipher)(left, right, P, S))
        out += struct.pack("<II", left, right)
    return bytes(out)


def svt_version(blob: bytes) -> int:
    length = struct.unpack_from("<I", blob, 0)[0]
    plain = bytearray()
    for pos in range(4, 4 + ((length + 7) // 8) * 8, 8):
        left, right = struct.unpack_from("<II", blob, pos)
        left, right = _decipher(left, right, SVT_P, SVT_S)
        plain += struct.pack("<II", left, right)
    return int(plain[:length].split(b"\0")[0].strip())


def clean_name(name: bytes) -> bool:
    return all(32 <= byte < 127 for byte in name)


def entry_fields(plain: bytes) -> list[dict]:
    out = []
    for index in range(BLOCK // ENTRY):
        entry = plain[index * ENTRY:(index + 1) * ENTRY]
        out.append({
            "type": entry[0],
            "name": entry[1:90].split(b"\0")[0],
            "position": struct.unpack_from("<Q", entry, 0x6a)[0],
            "size": struct.unpack_from("<I", entry, 0x72)[0],
            "next": struct.unpack_from("<Q", entry, 0x76)[0],
        })
    return out


def read_at(handle, offset: int, count: int) -> bytes:
    handle.seek(offset)
    data = handle.read(count)
    if len(data) != count:
        raise RuntimeError(f"short read at {offset}: {len(data)}/{count}")
    return data


def main() -> int:
    with ARCHIVE.open("r+b") as handle:
        header = read_at(handle, 0, HEADER)
        if header[:21] != b"JoyMax File Manager!\n" or header[34] != 1:
            print("REFUSING: unexpected PK2 header")
            return 1
        root_raw = read_at(handle, HEADER, BLOCK)
        root_plain = crypt(root_raw, encipher=False)
        root_entries = entry_fields(root_plain)
        chain_offset = root_entries[-1]["next"]
        if chain_offset == 0:
            print("REFUSING: the root block has no chain block")
            return 1
        chain_raw = read_at(handle, chain_offset, BLOCK)
        chain_plain = crypt(chain_raw, encipher=False)
        chain_entries = entry_fields(chain_plain)
        print(f"chain block at {chain_offset}")
        for index, entry in enumerate(chain_entries):
            if entry["type"] or entry["name"]:
                print(f"  slot {index}: type={entry['type']} name={entry['name']!r} "
                      f"pos={entry['position']} size={entry['size']}")

        bad_slots = [i for i, entry in enumerate(chain_entries) if not clean_name(entry["name"])]
        repaired = False
        if not bad_slots:
            print("chain block already clean")
        elif bad_slots != [0]:
            print(f"REFUSING: unexpected corrupted slots {bad_slots}")
            return 1
        else:
            keep = [entry for entry in chain_entries[1:] if entry["type"] or entry["name"]]
            if not keep:
                print("REFUSING: chain block has no valid entries to preserve")
                return 1

            EVIDENCE.mkdir(parents=True, exist_ok=True)
            ROOT_BACKUP.write_bytes(root_raw)
            CHAIN_BACKUP.write_bytes(chain_raw)
            print(f"backed up root {hashlib.sha256(root_raw).hexdigest().upper()[:16]} "
                  f"chain {hashlib.sha256(chain_raw).hexdigest().upper()[:16]}")

            fixed = bytearray(chain_plain)
            del fixed[:ENTRY]
            fixed += b"\0" * ENTRY
            handle.seek(chain_offset)
            handle.write(crypt(bytes(fixed), encipher=True))
            handle.flush()
            repaired = True

    pk2 = Pk2(ARCHIVE, DLL)
    pk2.__enter__()
    KEEP.extend([pk2, pk2._dll, pk2._fn])
    after = [name.encode("latin-1") for name in pk2.listdir("*")]
    version = svt_version(pk2.read("SV.T"))
    payload = pk2.read("TESTAT.txt")
    pk2.__exit__()
    dirty = [name for name in after if not clean_name(name)]

    report = {
        "repaired": repaired,
        "entries_after": len(after),
        "chain_offset": chain_offset,
        "names_after": [name.decode("latin-1") for name in after],
        "svt_after": version,
        "testat_ok": payload == PAYLOAD.read_bytes(),
        "root_backup_sha256": (hashlib.sha256(ROOT_BACKUP.read_bytes()).hexdigest().upper()
                               if ROOT_BACKUP.is_file() else None),
        "chain_backup_sha256": (hashlib.sha256(CHAIN_BACKUP.read_bytes()).hexdigest().upper()
                                if CHAIN_BACKUP.is_file() else None),
    }
    (EVIDENCE / "repair-report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")

    print(f"root entries after {len(after)}, non-ASCII {len(dirty)}, SV.T {version}, "
          f"TESTAT {report['testat_ok']}")
    print("names", [name.decode("latin-1") for name in after])
    if dirty or version != 2 or not report["testat_ok"]:
        print("FAIL: repair verification failed")
        return 1
    print("repair ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
