"""Verify the launcher's patch transfer against the local patch source.

The launcher asks the download server for every file the gateway announced and
stages each decoded payload under ``TempPath`` (root and nested alike). On
0x13F8 it writes ``TempPath\\Replace.pk`` for the helper; the helper imports
archive-backed paths into ``Data.pk2``/``Media.pk2``/``Music.pk2``/
``Particles.pk2``/``Map.pk2`` and moves the rest into the client tree. The
writer layout and the helper's consumption of it are covered by
``verify_replacer_port.py``.

Usage:
    python tools/re/verify_patch_transfer.py [--client DIR] [--source DIR]
                                             [--run] [--final] [--wait SECONDS]

Without ``--final`` the destinations are the staging tree
(``TempPath\\<relative path>``). With ``--final`` archive-backed payloads are
read back from their pk2 and the remaining root files are checked in the client
tree.
"""

import argparse
import hashlib
import subprocess
import sys
import time
from pathlib import Path

DEFAULT_CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
DEFAULT_SOURCE = Path(
    r"C:\Users\ImPro\Downloads\Compressed\Server Files\Patch_Internal"
)

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "pk2"))
from pk2io import Pk2  # noqa: E402


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def destination(client: Path, source_root: Path, source_file: Path,
                final: bool = False) -> Path:
    relative = source_file.relative_to(source_root)
    if final:
        return client / relative
    return client / "TempPath" / relative


def archive_target(client: Path, source_root: Path, source_file: Path):
    """Return (archive, entry) when the source path starts with a pk2 mount."""
    parts = source_file.relative_to(source_root).parts
    if len(parts) < 2:
        return None
    archive = client / (parts[0] + ".pk2")
    if not archive.is_file():
        return None
    return archive, "\\".join(parts[1:])


def expected_pairs(client: Path, source_root: Path, packed, final: bool = False):
    pairs = []
    for source_file in sorted(source_root.rglob("*")):
        if not source_file.is_file():
            continue
        relative = source_file.relative_to(source_root).as_posix()
        if relative in packed:
            # SV.T is written into Media.pk2 by the launcher itself; the helper
            # never sees it in Replace.pk.
            print(f"packed  : {relative} (written into the archive)")
            continue
        pairs.append((source_file,
                      destination(client, source_root, source_file, final)))
    return pairs


def attempt_transfer(client: Path, pairs, timeout: float, progress_wait: float = 25.0) -> bool:
    """Run the launcher once; return False when it never starts writing."""
    executable = client / "Silkroad_probe.exe"
    process = subprocess.Popen([str(executable)], cwd=str(client))
    started = time.time()
    progressed = False
    try:
        while time.time() - started < timeout:
            time.sleep(2)
            if process.poll() is not None:
                break
            if not progressed and any(dst.exists() for _src, dst in pairs):
                progressed = True
            if not progressed and time.time() - started > progress_wait:
                break
            if all(dst.exists() and dst.stat().st_size == src.stat().st_size for src, dst in pairs):
                # Give the launcher a moment to finish the last import.
                time.sleep(3)
                break
    finally:
        if process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
    return progressed


def wait_for_transfer(client: Path, pairs, timeout: float, attempts: int = 3) -> bool:
    executable = client / "Silkroad_probe.exe"
    if not executable.exists():
        print(f"FAIL: missing {executable}")
        return False
    # A launcher started in the first seconds after a gateway restart can miss
    # the patch reply; retry while it never writes a single destination file.
    for index in range(attempts):
        if attempt_transfer(client, pairs, timeout):
            return True
        print(f"retry: launcher attempt {index + 1} wrote nothing")
    return False


def snapshot(pairs):
    return {str(dst): dst.stat().st_mtime_ns for _src, dst in pairs if dst.exists()}


def repatched(client: Path, pairs, seconds: float = 20.0) -> bool:
    """True when a second launch rewrites the destination set."""
    executable = client / "Silkroad_probe.exe"
    before = snapshot(pairs)
    process = subprocess.Popen([str(executable)], cwd=str(client))
    try:
        time.sleep(seconds)
    finally:
        if process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
    after = snapshot(pairs)
    changed = [path for path, stamp in after.items() if before.get(path) != stamp]
    if changed:
        print(f"repatched: {changed[0]}")
        return True
    return False


def check_final(client: Path, source_root: Path, pairs, dll: Path):
    missing = 0
    mismatch = 0
    checked = 0
    for source, _ in pairs:
        target = archive_target(client, source_root, source)
        if target is not None:
            archive, entry = target
            if not archive.is_file():
                missing += 1
                print(f"missing : {archive} ({entry})")
                continue
            with Pk2(archive, dll) as pk2:
                data = pk2.read(entry)
            if data is None:
                missing += 1
                print(f"missing : {archive}:{entry}")
                continue
            checked += 1
            if data != source.read_bytes():
                mismatch += 1
                print(f"mismatch: {archive}:{entry}")
            continue

        dest = client / source.relative_to(source_root)
        if not dest.exists():
            missing += 1
            print(f"missing : {dest}")
            continue
        checked += 1
        if dest.stat().st_size != source.stat().st_size or sha256(source) != sha256(dest):
            mismatch += 1
            print(f"mismatch: {dest}")
    return checked, missing, mismatch


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--client", type=Path, default=DEFAULT_CLIENT)
    parser.add_argument("--source", type=Path, default=DEFAULT_SOURCE)
    parser.add_argument("--run", action="store_true", help="start Silkroad_probe.exe and wait")
    parser.add_argument("--final", action="store_true",
                        help="check the post-helper state (archive entries plus moved root files)")
    parser.add_argument("--wait", type=float, default=180.0)
    parser.add_argument("--packed", action="append", default=["Media/SV.T"],
                        help="source payload written into an archive by the launcher")
    args = parser.parse_args()

    if not args.client.is_dir():
        print(f"FAIL: client directory not found: {args.client}")
        return 1
    if not args.source.is_dir():
        print(f"FAIL: patch source not found: {args.source}")
        return 1

    pairs = expected_pairs(args.client, args.source, set(args.packed), args.final)
    if not pairs:
        print(f"FAIL: no payloads under {args.source}")
        return 1

    if args.run and not wait_for_transfer(args.client, pairs, args.wait):
        return 1

    dll = args.client / "GFXFileManager.dll"
    if args.final:
        checked, missing, mismatch = check_final(args.client, args.source, pairs, dll)
    else:
        missing = 0
        mismatch = 0
        checked = 0
        for source, dest in pairs:
            if not dest.exists():
                missing += 1
                print(f"missing : {dest}")
                continue
            checked += 1
            if dest.stat().st_size != source.stat().st_size or sha256(source) != sha256(dest):
                mismatch += 1
                print(f"mismatch: {dest}")

    print(
        f"patched files={len(pairs)} checked={checked} "
        f"missing={missing} mismatch={mismatch}"
    )
    if missing != 0 or mismatch != 0:
        return 1
    if args.run and repatched(args.client, pairs):
        print("FAIL: a second launch patched again (client version not advanced)")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
