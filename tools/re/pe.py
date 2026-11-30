"""Minimal PE32 reader used by the launcher reconstruction pipeline.

Only what the analysis needs: sections, imports, exports, resources, RTTI and
string extraction.  Pure stdlib so it runs under any CPython 3.8+.
"""
from __future__ import annotations

import struct
from dataclasses import dataclass, field
from typing import Dict, Iterable, List, Optional, Tuple


@dataclass
class Section:
    name: str
    va: int
    vsize: int
    raw_ptr: int
    raw_size: int
    characteristics: int

    @property
    def raw_end(self) -> int:
        return self.raw_ptr + self.raw_size

    @property
    def va_end(self) -> int:
        return self.va + max(self.vsize, self.raw_size)


@dataclass
class ResourceEntry:
    path: Tuple[str, ...]
    codepage: int
    rva: int
    size: int
    data: bytes = b""


@dataclass
class PE:
    path: str
    data: bytes
    image_base: int
    entry_rva: int
    sections: List[Section] = field(default_factory=list)
    imports: Dict[str, List[str]] = field(default_factory=dict)
    exports: Dict[str, int] = field(default_factory=dict)
    resources: List[ResourceEntry] = field(default_factory=list)
    subsystem: int = 0
    timestamp: int = 0
    checksum: int = 0
    is_64: bool = False

    # ---------------------------------------------------------------- loading
    @classmethod
    def load(cls, path: str) -> "PE":
        with open(path, "rb") as fh:
            data = fh.read()
        pe = cls(path=path, data=data, image_base=0, entry_rva=0)
        pe._parse()
        return pe

    def _u16(self, off: int) -> int:
        return struct.unpack_from("<H", self.data, off)[0]

    def _u32(self, off: int) -> int:
        return struct.unpack_from("<I", self.data, off)[0]

    def _parse(self) -> None:
        d = self.data
        if d[:2] != b"MZ":
            raise ValueError("not an MZ image")
        pe_off = self._u32(0x3C)
        if d[pe_off:pe_off + 4] != b"PE\0\0":
            raise ValueError("missing PE signature")
        coff = pe_off + 4
        n_sections = self._u16(coff + 2)
        self.timestamp = self._u32(coff + 4)
        opt_size = self._u16(coff + 16)
        opt = coff + 20
        magic = self._u16(opt)
        if magic == 0x10B:
            self.is_64 = False
            self.entry_rva = self._u32(opt + 16)
            self.image_base = self._u32(opt + 28)
            dirs = opt + 96
        elif magic == 0x20B:
            self.is_64 = True
            self.entry_rva = self._u32(opt + 16)
            self.image_base = struct.unpack_from("<Q", d, opt + 24)[0]
            dirs = opt + 112
        else:
            raise ValueError(f"unexpected PE magic=0x{magic:X}")
        self.subsystem = self._u16(opt + 68)
        self.checksum = self._u32(opt + 64)
        sec_off = opt + opt_size
        for i in range(n_sections):
            o = sec_off + i * 40
            name = d[o:o + 8].rstrip(b"\0").decode("latin-1")
            vsize, va, raw_size, raw_ptr = struct.unpack_from("<IIII", d, o + 8)
            chars = self._u32(o + 36)
            self.sections.append(Section(name, va, vsize, raw_ptr, raw_size, chars))
        self._parse_imports(self._u32(dirs + 8))
        self._parse_exports(self._u32(dirs))
        self._parse_resources(self._u32(dirs + 16))

    # ------------------------------------------------------------- addressing
    def rva_to_off(self, rva: int) -> int:
        for s in self.sections:
            if s.va <= rva < s.va_end:
                delta = rva - s.va
                if delta >= s.raw_size:
                    return -1
                return s.raw_ptr + delta
        return -1

    def off_to_rva(self, off: int) -> int:
        for s in self.sections:
            if s.raw_ptr <= off < s.raw_end:
                return s.va + (off - s.raw_ptr)
        return -1

    def va_to_off(self, va: int) -> int:
        return self.rva_to_off(va - self.image_base)

    def read_rva(self, rva: int, size: int) -> bytes:
        off = self.rva_to_off(rva)
        if off < 0:
            return b""
        return self.data[off:off + size]

    def read_va(self, va: int, size: int) -> bytes:
        return self.read_rva(va - self.image_base, size)

    def section_of(self, rva: int) -> Optional[Section]:
        for s in self.sections:
            if s.va <= rva < s.va_end:
                return s
        return None

    # ---------------------------------------------------------------- imports
    def _parse_imports(self, rva: int) -> None:
        if not rva:
            return
        off = self.rva_to_off(rva)
        while off > 0:
            ilt, ts, fc, name_rva, iat = struct.unpack_from("<IIIII", self.data, off)
            if not name_rva:
                break
            name_off = self.rva_to_off(name_rva)
            dll = self._cstr(name_off)
            funcs: List[str] = []
            thunk_rva = ilt or iat
            t_off = self.rva_to_off(thunk_rva)
            if self.is_64:
                while t_off > 0:
                    val = struct.unpack_from("<Q", self.data, t_off)[0]
                    if not val:
                        break
                    if val & 0x8000000000000000:
                        funcs.append(f"ord_{val & 0xFFFF}")
                    else:
                        funcs.append(self._cstr(self.rva_to_off(val & 0xFFFFFFFF) + 2))
                    t_off += 8
            else:
                while t_off > 0:
                    val = self._u32(t_off)
                    if not val:
                        break
                    if val & 0x80000000:
                        funcs.append(f"ord_{val & 0xFFFF}")
                    else:
                        funcs.append(self._cstr(self.rva_to_off(val + 2)))
                    t_off += 4
            self.imports[dll] = funcs
            off += 20

    def _cstr(self, off: int) -> str:
        end = self.data.find(b"\0", off)
        if end < 0:
            return ""
        return self.data[off:end].decode("latin-1")

    # ---------------------------------------------------------------- exports
    def _parse_exports(self, rva: int) -> None:
        if not rva:
            return
        off = self.rva_to_off(rva)
        base, n_funcs, n_names, addr_funcs, addr_names, addr_ords = struct.unpack_from(
            "<IIIIII", self.data, off + 16)
        for i in range(n_names):
            name_rva = self._u32(self.rva_to_off(addr_names) + i * 4)
            ord_idx = self._u16(self.rva_to_off(addr_ords) + i * 2)
            func_rva = self._u32(self.rva_to_off(addr_funcs) + ord_idx * 4)
            self.exports[self._cstr(self.rva_to_off(name_rva))] = func_rva

    # -------------------------------------------------------------- resources
    def _parse_resources(self, rva: int) -> None:
        if not rva:
            return
        base = self.rva_to_off(rva)
        if base < 0:
            return

        def walk(off: int, path: Tuple[str, ...]) -> None:
            named, ids = struct.unpack_from("<HH", self.data, off + 12)
            for i in range(named + ids):
                e = off + 16 + i * 8
                name_field, target = struct.unpack_from("<II", self.data, e)
                if name_field & 0x80000000:
                    name_off = base + (name_field & 0x7FFFFFFF)
                    length = self._u16(name_off)
                    label = self.data[name_off + 2:name_off + 2 + length * 2].decode(
                        "utf-16-le", "replace")
                else:
                    label = str(name_field & 0xFFFF)
                if target & 0x80000000:
                    walk(base + (target & 0x7FFFFFFF), path + (label,))
                else:
                    data_off = base + target
                    data_rva, size, cp, _ = struct.unpack_from("<IIII", self.data, data_off)
                    raw = self.read_rva(data_rva, size)
                    self.resources.append(ResourceEntry(path + (label,), cp, data_rva, size, raw))

        walk(base + 0, ())

    def resource(self, *path: str) -> Optional[ResourceEntry]:
        for r in self.resources:
            if r.path == path:
                return r
        return None

    # ------------------------------------------------------------------ rtti
    def rtti_classes(self) -> List["RttiClass"]:
        return RttiClass.scan(self)

    # --------------------------------------------------------------- strings
    def strings(self, min_len: int = 4) -> List[Tuple[int, str]]:
        return extract_strings(self.data, min_len)


@dataclass
class RttiClass:
    name: str
    col_va: int
    vtable_va: int
    method_count: int
    base_names: List[str] = field(default_factory=list)

    @classmethod
    def scan(cls, pe: PE) -> List["RttiClass"]:
        """Find MSVC RTTI Complete Object Locators and their vtables.

        COL layout (x86, MSVC 8+):
          +0 signature 0
          +4 offset
          +8 construction displacement
          +12 type descriptor RVA
          +16 class descriptor RVA (hierarchy)
        The vtable slot immediately before the COL pointer is the vftable.
        """
        out: List[RttiClass] = []
        rdata = next((s for s in pe.sections if s.name == ".rdata"), None)
        if rdata is None:
            return out
        seen = set()
        for off in range(rdata.raw_ptr, rdata.raw_end - 20, 4):
            if pe._u32(off) != 0:
                continue
            tdesc = pe._u32(off + 12)
            cdesc = pe._u32(off + 16)
            if not (pe.image_base < tdesc < pe.image_base + 0x200000 and
                    pe.image_base < cdesc < pe.image_base + 0x200000):
                continue
            t_off = pe.rva_to_off(tdesc - pe.image_base)
            if t_off < 0:
                continue
            # TypeDescriptor: vftable, spare, name[]
            name_off = t_off + 8
            if pe.data[name_off:name_off + 3] != b".?A":
                continue
            name = pe._cstr(name_off)
            col_rva = pe.off_to_rva(off)
            # MSVC vftable layout: [-1] = COL pointer, [0..n) = methods.
            # COLs are emitted after the vtables, so scan all of .rdata for
            # the single reference and take the slot that follows it.
            vt_rva = None
            needle = col_rva + pe.image_base
            for slot in range(rdata.raw_ptr, rdata.raw_end - 4, 4):
                if pe._u32(slot) == needle:
                    vt_rva = pe.off_to_rva(slot) + 4
                    break
            if vt_rva is None:
                continue
            if vt_rva in seen:
                continue
            seen.add(vt_rva)
            cls = RttiClass(name=name, col_va=col_rva + pe.image_base,
                            vtable_va=vt_rva + pe.image_base, method_count=0)
            cls.base_names = cls._read_bases(pe, cdesc)
            out.append(cls)
        out.sort(key=lambda c: c.vtable_va)
        for c in out:
            c.method_count = _count_vtable_methods(pe, c.vtable_va - pe.image_base)
        return out

    @staticmethod
    def _read_bases(pe: PE, cdesc_rva: int) -> List[str]:
        off = pe.rva_to_off(cdesc_rva - pe.image_base) if cdesc_rva >= pe.image_base else -1
        if off < 0:
            return []
        # ClassHierarchyDescriptor: signature, attributes, numBaseClasses, pBaseClassArray
        num = pe._u32(off + 8)
        arr_rva = pe._u32(off + 12)
        arr = pe.rva_to_off(arr_rva - pe.image_base) if arr_rva >= pe.image_base else -1
        names: List[str] = []
        if arr < 0:
            return names
        for i in range(min(num, 32)):
            bcd_rva = pe._u32(arr + i * 4)
            b_off = pe.rva_to_off(bcd_rva - pe.image_base) if bcd_rva >= pe.image_base else -1
            if b_off < 0:
                continue
            td_rva = pe._u32(b_off)
            t_off = pe.rva_to_off(td_rva - pe.image_base) if td_rva >= pe.image_base else -1
            if t_off < 0:
                continue
            names.append(pe._cstr(t_off + 8))
        return names


def _count_vtable_methods(pe: PE, vt_rva: int, limit: int = 4096) -> int:
    """Count method slots up to the next RTTI locator pointer.

    A vftable run ends when the following slot is a COL pointer (the marker
    for the *next* vftable) or when the slot stops pointing into .text.
    """
    off = pe.rva_to_off(vt_rva)
    if off < 0:
        return 0
    text = next((s for s in pe.sections if s.name == ".text"), None)
    if text is None:
        return 0

    def is_col(val: int) -> bool:
        if not val:
            return False
        col_off = pe.rva_to_off(val - pe.image_base)
        if col_off < 0 or pe._u32(col_off) != 0:
            return False
        tdesc = pe._u32(col_off + 12)
        t_off = pe.rva_to_off(tdesc - pe.image_base) if tdesc else -1
        return t_off >= 0 and pe.data[t_off + 8:t_off + 11] == b".?A"

    count = 0
    for i in range(limit):
        val = pe._u32(off + i * 4)
        if not (text.va <= (val - pe.image_base) < text.va_end):
            break
        if is_col(val):
            break
        count += 1
    return count


def demangle(name: str) -> str:
    """Very small MSVC name prettifier for the RTTI descriptors we care about."""
    if not name.startswith(".?A"):
        return name
    kind = name[3]
    body = name[4:]
    if body.endswith("@@"):
        body = body[:-2]
    if kind == "V":  # class
        parts = [p for p in body.split("@") if p]
        return "::".join(reversed(parts))
    return body


def extract_strings(data: bytes, min_len: int = 4) -> List[Tuple[int, str]]:
    out: List[Tuple[int, str]] = []
    cur: List[int] = []
    start = 0
    for i, b in enumerate(data):
        if 0x20 <= b < 0x7F or b in (0x09,):
            if not cur:
                start = i
            cur.append(b)
        else:
            if len(cur) >= min_len:
                out.append((start, bytes(cur).decode("latin-1")))
            cur = []
    if len(cur) >= min_len:
        out.append((start, bytes(cur).decode("latin-1")))
    return out


def extract_wide_strings(data: bytes, min_len: int = 3) -> List[Tuple[int, str]]:
    out: List[Tuple[int, str]] = []
    i = 0
    n = len(data) - 1
    while i < n:
        if 0x20 <= data[i] < 0x7F and data[i + 1] == 0:
            start = i
            chars = []
            while i < n and 0x20 <= data[i] < 0x7F and data[i + 1] == 0:
                chars.append(chr(data[i]))
                i += 2
            if len(chars) >= min_len:
                out.append((start, "".join(chars)))
        else:
            i += 1
    return out
