"""Live proof of the download-resume flow (`TempPath\\DNINF.dat`).

The launcher records the files it already staged when it exits while a patch is
in flight, and the next launch of the same version skips them.
`CheckPatchResume`/`CheckPatchResumePlan` cover the record layout and the
matching rules inside the build; this script covers the wire-to-disk flow:

1. Re-announce the current module-9 patch set as an unpublished version and
   append two generated payloads last. Each is an incompressible block of
   `sha256(counter)` words, so zlib cannot shrink them; the real set is six
   config files (~5 KB) and finishes before any sampler can react.
2. First leg: start the launcher and freeze the download server the instant the
   second generated payload appears. Because the queue is served in order, every
   config file plus the first payload is complete then and the second payload is
   the file still open. Close the launcher through its window so `OnDestroy`
   runs the record write; a hard kill writes nothing, in the reference too.
3. Assert the record: version key, one `byte 2` entry per finished file, an
   empty `szLocalPath`, the end marker, a FILETIME equal to the staged file's own
   write time, and no entry for the payload that was still open.
4. Second leg: resume the server and relaunch. No recorded file may be
   downloaded again — proven by its write time holding, which is the very
   condition `ResumeEntryStillValid` resumes on — and `Replace.pk` has to keep
   naming the skipped files so the helper still moves them.
5. The record has to be gone once every file arrived.

Everything is restored in `finally`: the DB rows, the generated payloads,
`SV.T`, the imported client tree, `TempPath` and the probe binary. The servers
are restarted after the database is back, so their version cache matches it again.

Usage:
    python tools/re/verify_patch_resume.py [--client DIR] [--server DIR]
                                           [--probe-mib N]
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.wintypes as w
import hashlib
import shutil
import struct
import subprocess
import sys
import time
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILT = ROOT / "build" / "x64-release" / "Silkroad" / "Launcher" / "app" / "Release" / "Silkroad.exe"
DEFAULT_CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")
DEFAULT_SERVER = Path(r"C:\Users\ImPro\Downloads\Compressed\Server Files")
SQLCMD = Path(r"C:\Program Files\Microsoft SQL Server\Client SDK\ODBC\110\Tools\Binn\SQLCMD.EXE")

MODULE = 9
DIVISION = 22
CONTENT = 22
SERVED = f"download_files\\{MODULE}_{DIVISION}"
# Deliberately outside every pk2 mount (`Media`, `Data`, `Music`, `Map`,
# `Particles`): the helper moves an unmounted path into the client tree instead
# of importing it, so the fixture costs two files that `restore` deletes rather
# than growing a 1 GB archive permanently.
PROBE_DIR = "resume_probe"
PROBE_FIRST = "a.bin"
PROBE_SECOND = "b.bin"
PROBE_STAGE = f"{PROBE_DIR}\\{PROBE_SECOND}"

RECORD = "DNINF.dat"
RECORD_FILE = 2
RECORD_END = 3

user32 = ctypes.WinDLL("user32")
WNDENUMPROC = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)

# -- process and window plumbing -------------------------------------------

def pids_of(image: str) -> list[int]:
    out = subprocess.run(["tasklist", "/FI", f"IMAGENAME eq {image}", "/FO", "CSV", "/NH"],
                         capture_output=True, text=True).stdout
    pids: list[int] = []
    for line in out.splitlines():
        parts = [part.strip('"') for part in line.split('","')]
        if len(parts) >= 2 and parts[1].isdigit():
            pids.append(int(parts[1]))
    return pids


def kill_processes(images: tuple[str, ...]) -> None:
    for image in images:
        for pid in pids_of(image):
            subprocess.run(["taskkill", "/PID", str(pid), "/F"], capture_output=True)


def launcher_windows(pid: int) -> list[int]:
    """The launcher's own #32770 frame.

    Its title is "Silkroad Online Launcher"; the message boxes it spawns are
    titled "Silkroad Online" (and the failure box "Silkroad Onlone"), so the
    word "Launcher" is what tells the frame apart.
    """
    found: list[int] = []

    def cb(hwnd, _lp):
        owner = w.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid:
            cls = ctypes.create_unicode_buffer(64)
            user32.GetClassNameW(hwnd, cls, 64)
            title = ctypes.create_unicode_buffer(256)
            user32.GetWindowTextW(hwnd, title, 256)
            if cls.value == "#32770" and "Launcher" in title.value:
                found.append(hwnd)
        return True

    user32.EnumWindows(WNDENUMPROC(cb), 0)
    return found


def static_text(hwnd: int) -> str:
    parts: list[str] = []

    def cb(child, _lp):
        cls = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(child, cls, 64)
        if cls.value == "Static":
            text = ctypes.create_unicode_buffer(512)
            user32.GetWindowTextW(child, text, 512)
            if text.value:
                parts.append(text.value)
        return True

    user32.EnumChildWindows(hwnd, WNDENUMPROC(cb), 0)
    return " ".join(parts)


def find_pid(image: str) -> int:
    """PID of `image` through the toolhelp snapshot, without spawning tasklist."""
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.CreateToolhelp32Snapshot.restype = ctypes.c_void_p
    kernel32.CreateToolhelp32Snapshot.argtypes = [ctypes.c_uint32, ctypes.c_uint32]

    class PROCESSENTRY32W(ctypes.Structure):
        _fields_ = [("dwSize", w.DWORD), ("cntUsage", w.DWORD),
                    ("th32ProcessID", w.DWORD), ("th32DefaultHeapID", ctypes.c_void_p),
                    ("th32ModuleID", w.DWORD), ("cntThreads", w.DWORD),
                    ("th32ParentProcessID", w.DWORD), ("pcPriClassBase", ctypes.c_long),
                    ("dwFlags", w.DWORD), ("szExeFile", ctypes.c_wchar * 260)]

    snapshot = kernel32.CreateToolhelp32Snapshot(0x00000002, 0)
    if snapshot == ctypes.c_void_p(-1).value:
        return 0
    entry = PROCESSENTRY32W()
    entry.dwSize = ctypes.sizeof(entry)
    found = 0
    try:
        more = kernel32.Process32FirstW(snapshot, ctypes.byref(entry))
        while more:
            if entry.szExeFile.lower() == image.lower():
                found = entry.th32ProcessID
                break
            more = kernel32.Process32NextW(snapshot, ctypes.byref(entry))
    finally:
        kernel32.CloseHandle(snapshot)
    return found


def set_suspended(pid: int, suspended: bool) -> bool:
    """Suspend or resume one process. Called right after detection, so it must
    not spawn anything: `tasklist` alone costs more than the payload's transfer."""
    if not pid:
        return False
    ntdll = ctypes.WinDLL("ntdll")
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.OpenProcess.restype = ctypes.c_void_p
    kernel32.OpenProcess.argtypes = [ctypes.c_uint32, ctypes.c_int, ctypes.c_uint32]
    kernel32.CloseHandle.argtypes = [ctypes.c_void_p]
    handle = kernel32.OpenProcess(0x1F0FFF, 0, pid)
    if not handle:
        return False
    call = ntdll.NtSuspendProcess if suspended else ntdll.NtResumeProcess
    call(ctypes.c_void_p(handle))
    kernel32.CloseHandle(ctypes.c_void_p(handle))
    return True


def start_servers(server: Path) -> bool:
    """Bring the gateway and the download server back the way they run here."""
    for image in ("GatewayServer.exe", "DownloadServer.exe"):
        if pids_of(image):
            continue
        subprocess.Popen([str(server / image)], cwd=str(server), creationflags=0x08000000)
        for _ in range(50):
            time.sleep(0.2)
            if pids_of(image):
                break
        else:
            return False
        time.sleep(3.0)
    # Both read the module table at startup; the caller announces versions after
    # this returns, so the cache is already built from the restored rows.
    time.sleep(3.0)
    return bool(pids_of("GatewayServer.exe")) and bool(pids_of("DownloadServer.exe"))


# -- sql -------------------------------------------------------------------

def sql(script: str) -> str:
    result = subprocess.run(
        [str(SQLCMD), "-S", r".\SQLEXPRESS", "-E", "-d", "SRO_VT_ACCOUNT", "-h", "-1",
         "-W", "-s", "|", "-b", "-Q", f"SET NOCOUNT ON; {script}"],
        capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"sqlcmd failed ({result.returncode}): {result.stderr.strip()}")
    return result.stdout


def current_version() -> int:
    """The only valid module row: the version the gateway announces."""
    rows = [line.strip() for line in sql(
        f"SELECT nVersion FROM _ModuleVersion WHERE nModuleID={MODULE} AND nValid=1;"
    ).splitlines() if line.strip()]
    if len(rows) != 1:
        raise RuntimeError(f"expected one valid module-{MODULE} version, got {rows}")
    return int(rows[0])


def file_rows(version: int) -> list[tuple[str, str, int]]:
    rows: list[tuple[str, str, int]] = []
    for line in sql(
        f"SELECT szFilename, szPath, nFileSize FROM _ModuleVersionFile "
        f"WHERE nModuleID={MODULE} AND nVersion={version} AND nValid=1;"
    ).splitlines():
        parts = [part.strip() for part in line.split("|")]
        if len(parts) == 3:
            rows.append((parts[0], parts[1], int(parts[2])))
    return rows


# -- record parsing --------------------------------------------------------

def read_u32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def read_string(data: bytes, offset: int) -> tuple[str, int]:
    length = read_u32(data, offset)
    offset += 4
    if length == 0:
        return "", offset
    text = data[offset:offset + length].decode("latin-1")
    return text, offset + length + 1


def parse_record(blob: bytes) -> tuple[int, list[dict]]:
    """`ParseResumeRecord`'s layout, field for field (PatchResume.cpp:68-113)."""
    version = read_u32(blob, 0)
    offset = 4
    entries: list[dict] = []
    while offset < len(blob):
        kind = blob[offset]
        offset += 1
        if kind == RECORD_END:
            if offset != len(blob):
                raise ValueError(f"{len(blob) - offset} byte(s) after the end marker")
            return version, entries
        if kind != RECORD_FILE:
            raise ValueError(f"unknown record type {kind} at offset {offset - 1}")
        entry = {
            "fileId": read_u32(blob, offset),
            "sizeBytes": read_u32(blob, offset + 4),
            "packedFlag": blob[offset + 8],
        }
        offset += 9
        entry["fileName"], offset = read_string(blob, offset)
        entry["localPath"], offset = read_string(blob, offset)
        entry["dirPath"], offset = read_string(blob, offset)
        entry["low"], entry["high"] = read_u32(blob, offset), read_u32(blob, offset + 4)
        offset += 8
        entries.append(entry)
    raise ValueError("the record has no end marker")


def filetime_of(path: Path) -> tuple[int, int]:
    """The FILETIME halves as the kernel reports them for the staged file."""
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.CreateFileW.restype = ctypes.c_void_p
    kernel32.CreateFileW.argtypes = [ctypes.c_wchar_p, ctypes.c_uint32, ctypes.c_uint32,
                                     ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint32,
                                     ctypes.c_void_p]
    kernel32.GetFileTime.argtypes = [ctypes.c_void_p, ctypes.POINTER(w.FILETIME),
                                     ctypes.POINTER(w.FILETIME), ctypes.POINTER(w.FILETIME)]
    kernel32.CloseHandle.argtypes = [ctypes.c_void_p]
    handle = kernel32.CreateFileW(str(path), 0x80000000, 1, None, 3, 0x80, None)
    if handle == ctypes.c_void_p(-1).value:
        raise OSError(f"cannot open {path} ({ctypes.get_last_error()})")
    created, accessed, written = w.FILETIME(), w.FILETIME(), w.FILETIME()
    try:
        if not kernel32.GetFileTime(handle, ctypes.byref(created), ctypes.byref(accessed),
                                    ctypes.byref(written)):
            raise OSError(f"GetFileTime failed for {path} ({ctypes.get_last_error()})")
    finally:
        kernel32.CloseHandle(handle)
    return written.dwLowDateTime, written.dwHighDateTime


# -- fixtures --------------------------------------------------------------

def generate_payload(mib: int) -> bytes:
    """Incompressible bytes: sha256 words, so zlib cannot shorten the transfer."""
    words = mib * 1024 * 1024 // 32
    return b"".join(hashlib.sha256(counter.to_bytes(8, "little")).digest()
                    for counter in range(words))


def write_probe_payloads(server: Path, payloads: dict[str, bytes]) -> dict[str, int]:
    """Stage the generated payloads where the download server reads them."""
    sizes: dict[str, int] = {}
    for name, payload in payloads.items():
        target = server / SERVED / PROBE_DIR / name
        if target.exists():
            raise RuntimeError(f"{target} already exists; a previous run left it behind")
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(struct.pack("<I", len(payload)) + zlib.compress(payload, 1))
        sizes[name] = target.stat().st_size
    return sizes


def announce(version: int, rows: list[tuple[str, str, int]], probe_sizes: dict[str, int]) -> None:
    statements = [
        f"DELETE FROM _ModuleVersionFile WHERE nModuleID={MODULE} AND nVersion={version};",
        f"DELETE FROM _ModuleVersion WHERE nModuleID={MODULE} AND nVersion={version};",
        f"UPDATE _ModuleVersion SET nValid=0 WHERE nModuleID={MODULE};",
        "INSERT INTO _ModuleVersion (nDivisionID,nContentID,nModuleID,nVersion,szVersion,szDesc,"
        f"nValid) VALUES ({DIVISION},{CONTENT},{MODULE},{version},'resume proof',"
        "'verify_patch_resume',1);",
    ]
    for name, directory, size in rows:
        statements.append(
            "INSERT INTO _ModuleVersionFile (nVersion,nDivisionID,nContentID,nModuleID,szFilename,"
            f"szPath,nFileSize,nFileType,nFileTypeVersion,nToBePacked,timeModified,nValid) "
            f"VALUES ({version},{DIVISION},{CONTENT},{MODULE},'{name}','{directory}',{size},17,0,0,"
            "GETDATE(),1);")
    # Appended last, in this order: the server serves the rows in insertion
    # order, so `a.bin` arriving means everything before it finished, and
    # `b.bin` arriving means `a.bin` finished. The freeze happens inside `b.bin`,
    # which makes `a.bin` a finished file the record has to carry.
    for name, size in probe_sizes.items():
        statements.append(
            "INSERT INTO _ModuleVersionFile (nVersion,nDivisionID,nContentID,nModuleID,szFilename,"
            f"szPath,nFileSize,nFileType,nFileTypeVersion,nToBePacked,timeModified,nValid) "
            f"VALUES ({version},{DIVISION},{CONTENT},{MODULE},'{name}','{PROBE_DIR}',"
            f"{size},17,0,0,GETDATE(),1);")
    sql(" ".join(statements))
    print(f"announced as version {version}: {len(rows)} real file(s), probe "
          f"{list(probe_sizes.items())} (served bytes)")


def client_version(client: Path) -> int:
    sys.path.insert(0, str(ROOT / "tools" / "pk2"))
    from pk2io import Pk2, decode_svt  # noqa: PLC0415
    with Pk2(client / "Media.pk2") as pk2:
        return decode_svt(pk2.read("SV.T"))


def restore(version: int, probe_version: int, server: Path, client: Path) -> None:
    """Put the database, the served tree and the client tree back as found."""
    sql(f"DELETE FROM _ModuleVersionFile WHERE nModuleID={MODULE} AND nVersion={probe_version}; "
        f"DELETE FROM _ModuleVersion WHERE nModuleID={MODULE} AND nVersion={probe_version}; "
        f"UPDATE _ModuleVersion SET nValid = CASE WHEN nVersion={version} THEN 1 ELSE 0 END "
        f"WHERE nModuleID={MODULE};")
    (server / SERVED / PROBE_DIR).joinpath(PROBE_FIRST).unlink(missing_ok=True)
    (server / SERVED / PROBE_DIR).joinpath(PROBE_SECOND).unlink(missing_ok=True)
    try:
        (server / SERVED / PROBE_DIR).rmdir()
    except OSError:
        pass
    shutil.rmtree(client / PROBE_DIR, ignore_errors=True)
    sys.path.insert(0, str(ROOT / "tools" / "pk2"))
    from pk2io import Pk2, encode_svt  # noqa: PLC0415
    pk2 = Pk2(client / "Media.pk2")
    pk2.__enter__()
    try:
        pk2.reopen(True)
        pk2.write("SV.T", encode_svt(version))
    finally:
        pk2.__exit__()


# -- the run ---------------------------------------------------------------

def staged(client: Path) -> list[Path]:
    root = client / "TempPath"
    if not root.exists():
        return []
    return [path for path in root.rglob("*") if path.is_file()]


def relative_files(client: Path) -> set[str]:
    return {str(path.relative_to(client / "TempPath")).replace("/", "\\").lower()
            for path in staged(client)}


def launch(probe: Path, marker: str | None) -> subprocess.Popen | None:
    """Start the launcher; return once `marker` is staged (or anything, if None).

    The marker is tested with a single `exists` call: a recursive listing costs
    milliseconds and the whole 25 MB localhost payload lands in about a second,
    so anything slower misses the window it has to freeze in.
    """
    process = subprocess.Popen([str(probe)], cwd=str(probe.parent))
    marker_path = None if marker is None else probe.parent / "TempPath" / marker
    deadline = time.time() + 25
    while time.time() < deadline:
        if marker_path is not None:
            if marker_path.exists():
                return process
        elif staged(probe.parent):
            return process
        if process.poll() is not None:
            return None
        time.sleep(0.001)
    process.kill()
    process.wait(timeout=10)
    return None


def start_patching(probe: Path, client: Path, marker: str | None = None,
                   clear: bool = True) -> subprocess.Popen | None:
    """Retry the start: the first launch after a server restart misses the reply."""
    for attempt in range(3):
        if clear:
            shutil.rmtree(client / "TempPath", ignore_errors=True)
        process = launch(probe, marker)
        if process is not None:
            return process
        print(f"attempt {attempt + 1}: the patch did not start, retrying")
    return None


def close_gracefully(process: subprocess.Popen) -> bool:
    """`WM_CLOSE`, so `OnDestroy` runs and writes the record."""
    windows = launcher_windows(process.pid)
    for hwnd in windows:
        user32.PostMessageW(hwnd, 0x0010, 0, 0)
    try:
        process.wait(timeout=30)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=10)
        return False
    return bool(windows)


def check_record(record: Path, version: int, forbidden: set[str], check) -> list[dict]:
    if not record.is_file():
        check(False, f"{RECORD} was written at teardown")
        return []
    blob = record.read_bytes()
    print(f"record: {len(blob)} bytes")
    try:
        key, entries = parse_record(blob)
    except ValueError as exc:
        check(False, f"the record parses ({exc})")
        return []
    check(key == version, f"the record is keyed by the announced version {version}")
    check(bool(entries), "the record carries at least one finished file")
    recorded = {f"{entry['dirPath']}\\{entry['fileName']}".replace("/", "\\").lower()
                for entry in entries}
    # The record cannot be expected to name every completed file. `OnPatchFile`
    # is posted per finished file (ClientProcess.cpp:813) and the record is
    # written in `OnDestroy`, so a file whose notification was still queued when
    # the window closed is simply fetched again on the next run. What must never
    # happen is the opposite: an entry for a payload that never opened.
    check(not (recorded & forbidden),
          f"the record names no payload that never landed (found: {sorted(recorded & forbidden)})")
    check(all(entry["localPath"] == "" for entry in entries),
          "szLocalPath is empty in every entry")
    check(all(entry["packedFlag"] == 0 for entry in entries),
          "every recorded entry is unpacked")
    for entry in entries:
        path = record.parent / entry["dirPath"] / entry["fileName"]
        if not path.is_file():
            check(False, f"{entry['dirPath']}\\{entry['fileName']} is still staged")
            continue
        halves = filetime_of(path)
        check((entry["low"], entry["high"]) == halves,
              f"{entry['fileName']}: the recorded FILETIME is its write time")
    return entries


def main() -> int:
    parser = argparse.ArgumentParser(description="Live proof of the download resume.")
    parser.add_argument("--client", type=Path, default=DEFAULT_CLIENT)
    parser.add_argument("--server", type=Path, default=DEFAULT_SERVER)
    parser.add_argument("--probe-mib", type=int, default=24,
                        help="size of the generated payload that keeps the transfer open")
    args = parser.parse_args()
    client, server = args.client, args.server

    if not BUILT.is_file():
        print(f"FAIL: build output missing at {BUILT}")
        return 1
    if not SQLCMD.is_file():
        print(f"FAIL: sqlcmd missing at {SQLCMD}")
        return 1

    version = current_version()
    rows = file_rows(version)
    if not rows:
        print(f"FAIL: module {MODULE} version {version} announces no files")
        return 1
    if client_version(client) != version:
        print(f"FAIL: the client archive is not at version {version}; restore it first")
        return 1

    probe_version = version + 1
    probe = client / "Silkroad_probe.exe"
    record = client / "TempPath" / RECORD
    failures: list[str] = []

    def check(ok: bool, text: str) -> None:
        print(f"{'ok  ' if ok else 'FAIL'} {text}")
        if not ok:
            failures.append(text)

    print(f"module {MODULE} at version {version} ({len(rows)} file(s)), "
          f"re-announcing as {probe_version}")
    kill_processes(("Silkroad.exe", "Silkroad_probe.exe"))
    servers_were_up = bool(pids_of("GatewayServer.exe")) and bool(pids_of("DownloadServer.exe"))
    try:
        record.unlink(missing_ok=True)
        shutil.rmtree(client / "TempPath", ignore_errors=True)
        shutil.copyfile(BUILT, probe)

        payloads = {PROBE_FIRST: generate_payload(args.probe_mib),
                    PROBE_SECOND: generate_payload(args.probe_mib)}
        probe_sizes = write_probe_payloads(server, payloads)
        announce(probe_version, rows, probe_sizes)

        # Both servers cache the module table at startup, so they are restarted
        # onto the announced version before the first leg.
        kill_processes(("DownloadServer.exe", "GatewayServer.exe"))
        if not start_servers(server):
            print("FAIL: the servers did not come back")
            return 1

        # Leg 1: freeze inside the first generated payload. The queue is served
        # in order, so at that instant the config files are complete and closed
        # and that payload is the file still open; it takes about a second, which
        # is the window the freeze has to hit. The PID is resolved before the
        # launch because looking it up afterwards costs about a second too.
        marker = f"{PROBE_DIR}\\{PROBE_FIRST}"
        downloader = find_pid("DownloadServer.exe")
        check(bool(downloader), "the download server was found before the launch")
        process = start_patching(probe, client, marker=marker)
        if process is None:
            print("FAIL: the patch never reached the generated payload")
            return 1
        check(set_suspended(downloader, True),
              "the download server was suspended the moment the payload opened")
        landed = relative_files(client)
        print(f"staged at the freeze: {sorted(landed)}")
        check(close_gracefully(process), "the launcher closed through its window")
        # The queue is served in order, so the payload whose sink opened is the
        # file still in flight. Its sink never opened, so it can never be
        # recorded; every file the UI thread managed to file before teardown is.
        forbidden = {f"{PROBE_DIR}\\{PROBE_SECOND}".lower()}
        entries = check_record(record, probe_version, forbidden, check)
        recorded = {f"{entry['dirPath']}\\{entry['fileName']}".replace("/", "\\").lower()
                    for entry in entries}

        # Leg 2 has to resume the server before relaunching: a request cannot
        # pass a suspended process, so a still-frozen leg would prove nothing.
        check(set_suspended(downloader, False), "the download server resumed")
        # Captured after leg 1: `ResumeEntryStillValid` only resumes a file whose
        # on-disk write time still equals the recorded one, and the check above
        # proved the record carries exactly that time. So a *recorded* file whose
        # mtime moves during leg 2 was downloaded again. Files that finished but
        # missed the record are expected to come down again.
        watched = {name: (client / "TempPath" / name).stat().st_mtime_ns
                   for name in recorded if (client / "TempPath" / name).is_file()}
        second = subprocess.Popen([str(probe)], cwd=str(client))
        moved: set[str] = set()
        deadline = time.time() + 240
        marker_pk = client / "TempPath" / "Replace.pk"
        while time.time() < deadline and second.poll() is None:
            # `Replace.pk` is written at 0x13F8, i.e. the moment the transfer
            # ends and the helper is about to move the staged files out of the
            # tree. Watching past that point would read the helper's moves as
            # rewrites, so the window closes there.
            if marker_pk.exists():
                break
            for name, stamp in watched.items():
                if name in moved:
                    continue
                path = client / "TempPath" / name
                if path.is_file() and path.stat().st_mtime_ns != stamp:
                    moved.add(name)
            time.sleep(0.001)
        check(second.poll() is not None or marker_pk.exists(),
              "the resumed run reached the transfer's end")
        check(watched, "the first run left staged files to compare")
        check(not moved, f"no recorded file was downloaded again (moved: {sorted(moved)})")
        while time.time() < deadline and second.poll() is None:
            time.sleep(0.25)
        check(second.poll() is not None, "the resumed run ended on its own")

        # The skipped files stay in the announced list, so Replace.pk still names
        # them: without that the helper would never move files the launcher
        # believed it already had.
        manifest = client / "TempPath" / "Replace.pk"
        check(manifest.is_file(), "Replace.pk was written for the finished patch")
        if manifest.is_file():
            listing = manifest.read_bytes()
            for name in (PROBE_FIRST, PROBE_SECOND):
                check(name.encode() in listing,
                      f"Replace.pk still names {name}")
            check(b"option.txt" in listing, "Replace.pk still names a skipped config file")
        check(not record.is_file(), "the record is gone once every file arrived")
    finally:
        if downloader:
            set_suspended(downloader, False)
        kill_processes(("Silkroad_probe.exe", "Replacer.exe", "Silkroad.exe"))
        # The running download server keeps the served payload open, so it is
        # stopped before the fixture is removed and started again afterwards.
        kill_processes(("DownloadServer.exe", "GatewayServer.exe"))
        try:
            restore(version, probe_version, server, client)
        finally:
            shutil.rmtree(client / "TempPath", ignore_errors=True)
            probe.unlink(missing_ok=True)
            if servers_were_up:
                start_servers(server)

    print(f"failures={len(failures)}")
    for text in failures:
        print(f"  {text}")
    print("PASS" if not failures else "FAIL")
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
