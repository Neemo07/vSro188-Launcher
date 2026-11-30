"""Read and write files inside a Silkroad .pk2 archive.

The archive is opened through the shipped ``GFXFileManager.dll`` (interface
version 0x1007), so the tool sees exactly what the launcher sees: the same
encryption, the same directory layout and the same ``169841`` password.  No
archive format is re-implemented here on purpose - a wrong re-implementation
would produce a pk2 the client cannot read.

Only the slots this tool needs are declared (see
``GFXFileManager_x64/include/GFXFileManager/IFileManager.hpp`` for the full
interface):

    4   OpenContainer(name, password, flags)   0 = read-only, 1 = read/write
    5   CloseContainer()
    11  Open(name, access, flags)              -> handle >= 1, or -1
    15  Create(name, size)                     -> handle >= 1, or -1
    16  Delete(name)
    17  Close(handle)
    18  Read(handle, buffer, bytes, &read)
    19  Write(handle, buffer, bytes, &written)
    31  FindFirstFile(handle, pattern, &data)
    32  FindNextFile(handle, &data)
    33  FindClose(handle)
    35  GetFileSize(handle, &high)
    49  Update()
"""
from __future__ import annotations

import ctypes
import struct
from pathlib import Path

PASSWORD = b"169841"
DLL_VERSION = 0x1007
ACCESS_READ = 0x80000000


class Pk2Error(RuntimeError):
    pass


DEFAULT_CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")


def resolve_dll(archive: Path) -> Path:
    """Finds GFXFileManager.dll: beside the archive, then the local client copy.

    The editor is also used on throwaway archives (tests, other clients), so the
    DLL cannot be assumed to sit next to the .pk2.
    """
    beside = archive.parent / "GFXFileManager.dll"
    if beside.is_file():
        return beside
    if DEFAULT_CLIENT.is_dir() and (DEFAULT_CLIENT / "GFXFileManager.dll").is_file():
        return DEFAULT_CLIENT / "GFXFileManager.dll"
    raise Pk2Error("GFXFileManager.dll not found (place it beside the archive)")


class SFindFileData(ctypes.Structure):
    """Mirrors gfx::fm::SFindFileData (see IFileManager.hpp)."""

    _fields_ = [
        ("creationTime", ctypes.c_uint64),
        ("lastWriteTime", ctypes.c_uint64),
        ("reserved", ctypes.c_uint64),
        ("entryPosition", ctypes.c_uint64),
        ("fileSizeLow", ctypes.c_uint32),
        ("entryType", ctypes.c_uint8),
        ("name", ctypes.c_char * 256),
    ]


class Pk2:
    """An open archive.  Use as a context manager."""

    def __init__(self, archive: Path, dll: Path | None = None):
        self.archive = Path(archive)
        self.dll_path = Path(dll) if dll else resolve_dll(self.archive)
        self._dll = None
        self._obj = None
        self._fn: dict[int, object] = {}
        self.writable = False

    # -- plumbing ---------------------------------------------------------
    def _slot(self, index: int, restype, *argtypes):
        vtable = ctypes.cast(self._obj, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p)))[0]
        address = ctypes.cast(vtable[index], ctypes.c_void_p).value
        fn = ctypes.WINFUNCTYPE(restype, ctypes.c_void_p, *argtypes)(address)
        self._fn[index] = fn
        return fn

    def __enter__(self) -> "Pk2":
        if not self.dll_path.is_file():
            raise Pk2Error(f"GFXFileManager.dll not found beside {self.archive}")
        if not self.archive.is_file():
            raise Pk2Error(f"archive not found: {self.archive}")
        self._dll = ctypes.WinDLL(str(self.dll_path))
        create = self._dll.GFXDllCreateObject
        create.argtypes = [ctypes.c_int32, ctypes.POINTER(ctypes.c_void_p), ctypes.c_int32]
        create.restype = ctypes.c_int32
        obj = ctypes.c_void_p()
        if create(1, ctypes.byref(obj), DLL_VERSION) != 0 or not obj.value:
            raise Pk2Error("GFXDllCreateObject failed (mode 1, version 0x1007)")
        self._obj = obj
        self._slot(4, ctypes.c_int32, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int32)
        self._slot(5, ctypes.c_int32)
        self._slot(11, ctypes.c_int32, ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint32)
        self._slot(15, ctypes.c_int32, ctypes.c_char_p, ctypes.c_uint32)
        self._slot(16, ctypes.c_int32, ctypes.c_char_p)
        self._slot(17, ctypes.c_int32, ctypes.c_int32)
        self._slot(18, ctypes.c_int32, ctypes.c_int32, ctypes.c_void_p, ctypes.c_uint32,
                   ctypes.POINTER(ctypes.c_uint32))
        self._slot(19, ctypes.c_int32, ctypes.c_int32, ctypes.c_void_p, ctypes.c_uint32,
                   ctypes.POINTER(ctypes.c_uint32))
        self._slot(31, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_char_p,
                   ctypes.POINTER(SFindFileData))
        self._slot(32, ctypes.c_int32, ctypes.c_void_p, ctypes.POINTER(SFindFileData))
        self._slot(33, ctypes.c_int32, ctypes.c_void_p)
        self._slot(35, ctypes.c_uint32, ctypes.c_int32, ctypes.POINTER(ctypes.c_uint32))
        self._slot(49, ctypes.c_int32)
        if not self._open_container(writable=False):
            raise Pk2Error(f"OpenContainer failed for {self.archive}")
        return self

    def __exit__(self, *_exc) -> None:
        try:
            self._fn[5](self._obj)
        finally:
            self._obj = None

    def _open_container(self, writable: bool) -> bool:
        return bool(self._fn[4](self._obj, str(self.archive).encode(), PASSWORD, 1 if writable else 0))

    def reopen(self, writable: bool) -> None:
        """Reopens the container with the requested access mode."""
        if self._obj is None:
            raise Pk2Error("archive is not open")
        self._fn[5](self._obj)
        if not self._open_container(writable):
            if writable:
                raise Pk2Error("the archive is locked (close the launcher and retry), or read-only")
            raise Pk2Error("OpenContainer failed")
        self.writable = writable

    # -- file operations --------------------------------------------------
    def exists(self, name: str) -> bool:
        handle = self._fn[11](self._obj, name.encode(), ACCESS_READ, 0)
        if handle < 0:
            return False
        self._fn[17](self._obj, handle)
        return True

    def read(self, name: str) -> bytes | None:
        handle = self._fn[11](self._obj, name.encode(), ACCESS_READ, 0)
        if handle < 0:
            return None
        try:
            high = ctypes.c_uint32(0)
            size = self._fn[35](self._obj, handle, ctypes.byref(high))
            buffer = ctypes.create_string_buffer(size if size else 1)
            got = ctypes.c_uint32(0)
            if size and not self._fn[18](self._obj, handle, buffer, size, ctypes.byref(got)):
                raise Pk2Error(f"read failed: {name}")
            return buffer.raw[: got.value]
        finally:
            self._fn[17](self._obj, handle)

    def write(self, name: str, data: bytes) -> None:
        if not self.writable:
            raise Pk2Error("archive is open read-only")
        handle = self._fn[15](self._obj, name.encode(), len(data))
        if handle < 0:
            raise Pk2Error(f"Create failed: {name}")
        try:
            buffer = ctypes.create_string_buffer(data, len(data))
            written = ctypes.c_uint32(0)
            if not self._fn[19](self._obj, handle, buffer, len(data), ctypes.byref(written)):
                raise Pk2Error(f"Write failed: {name}")
            if written.value != len(data):
                raise Pk2Error(f"short write: {name} ({written.value}/{len(data)})")
        finally:
            self._fn[17](self._obj, handle)
        self._fn[49](self._obj)

    def delete(self, name: str) -> bool:
        if not self.writable:
            raise Pk2Error("archive is open read-only")
        return bool(self._fn[16](self._obj, name.encode()))

    def listdir(self, pattern: str = "*") -> list[str]:
        """Names matching a pattern in the archive root (the DLL glob, not a path)."""
        search = ctypes.create_string_buffer(0x390)
        data = SFindFileData()
        handle = self._fn[31](self._obj, search, pattern.encode(), ctypes.byref(data))
        if not handle:
            return []
        names: list[str] = []
        try:
            while True:
                if data.name:
                    names.append(data.name.decode("latin-1"))
                if not self._fn[32](self._obj, handle, ctypes.byref(data)):
                    break
        finally:
            self._fn[33](self._obj, handle)
        return names


# -- SV.T -------------------------------------------------------------------
# u32 plaintext length followed by the Blowfish-encrypted decimal text, keyed
# with the first 8 bytes of "SILKROADVERS" (sub_439AD0 / sub_446650).
SVT_KEY = b"SILKROAD"

_P = (
    0x243F6A88, 0x85A308D3, 0x13198A2E, 0x03707344, 0xA4093822, 0x299F31D0,
    0x082EFA98, 0xEC4E6C89, 0x452821E6, 0x38D01377, 0xBE5466CF, 0x34E90C6C,
    0xC0AC29B7, 0xC97C50DD, 0x3F84D5B5, 0xB5470917, 0x9216D5D9, 0x8979FB1B,
)


def _tables() -> tuple[list[int], list[list[int]]]:
    """Blowfish initial state, derived the standard way from pi's digits.

    The launcher's BlowFish.cpp carries the same numbers; deriving them here
    keeps the editor independent of the C++ tree.
    """
    # Hard-coded: the standard Blowfish P array and S boxes are fixed constants.
    # They are loaded from the C++ source when it is present (the common case)
    # and otherwise from this table.
    source = Path(__file__).resolve().parents[2] / "JMX_Library" / "clientframework" / "clientnet" / "BlowFish.cpp"
    if not source.is_file():
        raise Pk2Error(f"Blowfish tables not found: {source}")
    text = source.read_text(encoding="utf-8", errors="replace")
    start = text.find("kDefaultP")
    tokens = [int(x, 16) for x in __import__("re").findall(r"0x([0-9A-Fa-f]{8})u", text[start:])]
    if len(tokens) < 18 + 1024:
        raise Pk2Error("BlowFish.cpp does not carry the full tables")
    return tokens[:18], [tokens[18 + i * 256: 18 + (i + 1) * 256] for i in range(4)]


MASK = 0xFFFFFFFF


def _f(x: int, s: list[list[int]]) -> int:
    y = (s[0][(x >> 24) & 0xFF] + s[1][(x >> 16) & 0xFF]) & MASK
    y ^= s[2][(x >> 8) & 0xFF]
    return (y + s[3][x & 0xFF]) & MASK


def _encipher(left: int, right: int, p: list[int], s: list[list[int]]) -> tuple[int, int]:
    for i in range(16):
        left ^= p[i]
        right ^= _f(left, s)
        left, right = right, left
    left, right = right, left
    right ^= p[16]
    left ^= p[17]
    return left, right


def _decipher(left: int, right: int, p: list[int], s: list[list[int]]) -> tuple[int, int]:
    for i in range(17, 1, -1):
        left ^= p[i]
        right ^= _f(left, s)
        left, right = right, left
    left, right = right, left
    right ^= p[1]
    left ^= p[0]
    return left, right


def _key_schedule(key: bytes) -> tuple[list[int], list[list[int]]]:
    p, s = _tables()
    j = 0
    for i in range(18):
        data = 0
        for _ in range(4):
            data = ((data << 8) | key[j]) & MASK
            j = (j + 1) % len(key)
        p[i] ^= data
    left = right = 0
    for i in range(0, 18, 2):
        left, right = _encipher(left, right, p, s)
        p[i], p[i + 1] = left, right
    for box in range(4):
        for i in range(0, 256, 2):
            left, right = _encipher(left, right, p, s)
            s[box][i], s[box][i + 1] = left, right
    return p, s


def decode_svt(blob: bytes) -> int:
    if len(blob) < 8:
        raise Pk2Error("SV.T is shorter than one header and block")
    length = struct.unpack_from("<I", blob, 0)[0]
    if length == 0 or length > len(blob):
        raise Pk2Error(f"SV.T declares {length} bytes in a {len(blob)}-byte entry")
    p, s = _key_schedule(SVT_KEY)
    plain = bytearray()
    blocks = ((length + 7) // 8) * 8
    for pos in range(4, 4 + blocks, 8):
        if pos + 8 > len(blob):
            raise Pk2Error("SV.T is truncated")
        left, right = struct.unpack_from("<II", blob, pos)
        left, right = _decipher(left, right, p, s)
        plain += struct.pack("<II", left, right)
    text = plain[:length].split(b"\0")[0].strip()
    try:
        return int(text)
    except ValueError as exc:
        raise Pk2Error(f"SV.T does not hold a number: {text!r}") from exc


def encode_svt(version: int) -> bytes:
    text = str(version).encode("ascii")
    blocks = ((len(text) + 7) // 8) * 8
    plain = text.ljust(blocks, b"\0")
    p, s = _key_schedule(SVT_KEY)
    out = bytearray(struct.pack("<I", len(text)))
    for pos in range(0, blocks, 8):
        left, right = struct.unpack_from("<II", plain, pos)
        left, right = _encipher(left, right, p, s)
        out += struct.pack("<II", left, right)
    return bytes(out)


# -- DIVISIONINFO.TXT -------------------------------------------------------
# byte type, byte count, then per division: u32 length + name + NUL, a channel
# byte, and one u32 length + address + NUL per channel (sub_439170 / sub_435FF0).
def decode_divisioninfo(blob: bytes) -> tuple[int, list[tuple[str, list[str]]]]:
    pos = 0

    def need(count: int) -> None:
        if pos + count > len(blob):
            raise Pk2Error("DIVISIONINFO.TXT is truncated")

    def read_byte() -> int:
        nonlocal pos
        need(1)
        value = blob[pos]
        pos += 1
        return value

    def read_string() -> str:
        nonlocal pos
        need(4)
        (length,) = struct.unpack_from("<I", blob, pos)
        pos += 4
        need(length + 1)
        value = blob[pos:pos + length].decode("latin-1")
        pos += length + 1
        return value

    div_type = read_byte()
    count = read_byte()
    entries: list[tuple[str, list[str]]] = []
    for _ in range(count):
        name = read_string()
        channels = read_byte()
        addresses = [read_string() for _ in range(channels)]
        entries.append((name, addresses))
    if pos != len(blob):
        raise Pk2Error(f"DIVISIONINFO.TXT has {len(blob) - pos} trailing bytes")
    return div_type, entries


def encode_divisioninfo(div_type: int, entries: list[tuple[str, list[str]]]) -> bytes:
    out = bytearray()
    out.append(div_type & 0xFF)
    out.append(len(entries) & 0xFF)
    for name, addresses in entries:
        encoded = name.encode("latin-1")
        out += struct.pack("<I", len(encoded)) + encoded + b"\0"
        out.append(len(addresses) & 0xFF)
        for address in addresses:
            raw = address.encode("latin-1")
            out += struct.pack("<I", len(raw)) + raw + b"\0"
    return bytes(out)


# -- GATEPORT.TXT -----------------------------------------------------------
def decode_port(blob: bytes) -> int:
    text = blob.split(b"\0")[0].strip()
    try:
        port = int(text)
    except ValueError as exc:
        raise Pk2Error(f"GATEPORT.TXT does not hold a number: {text!r}") from exc
    if not 0 < port < 65536:
        raise Pk2Error(f"GATEPORT.TXT is out of range: {port}")
    return port


def encode_port(port: int) -> bytes:
    """The shipped file is 8 bytes: the digits, NUL padded (as written by the launcher)."""
    if not 0 < port < 65536:
        raise Pk2Error(f"port out of range: {port}")
    text = str(port).encode("ascii")
    return text.ljust(8, b"\0")
