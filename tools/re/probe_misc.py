import json
import struct
import sys

sys.path.insert(0, 'tools/re')
from pe import PE

pe = PE.load('Silkroad.exe')
d = pe.data
img = pe.image_base


def u32(va):
    off = pe.rva_to_off(va - img)
    return struct.unpack_from('<I', d, off)[0] if off >= 0 else None


def dis(va, n=24):
    off = pe.rva_to_off(va - img)
    return d[off:off + n].hex(' ')


print('0x439E40:', dis(0x439E40, 32))
print('0x439AC0:', dis(0x439AC0, 32))
print('0x45BF46:', dis(0x45BF46, 16))
print('0x45B363:', dis(0x45B363, 16))
print('slot10 CBSClientDlg ->', hex(u32(0x439E40 + 1)) if d[pe.rva_to_off(0x439E40 - img)] == 0xB8 else '?')

# raw version resource
for r in pe.resources:
    if r.path[0] == '16':
        print('\nVERSION raw', r.path, len(r.data))
        print(r.data[:200].hex(' '))
        # VS_VERSIONINFO: wLength,wValueLength,wType,szKey
        off = 0
        while off + 6 <= len(r.data):
            length, vlen, vtype = struct.unpack_from('<HHH', r.data, off)
            if length == 0:
                break
            key = r.data[off + 6:off + 6 + 40].split(b'\x00\x00')[0]
            try:
                key = key.decode('utf-16-le')
            except Exception:
                key = repr(key)
            print(f'  blk off={off} len={length} vlen={vlen} type={vtype} key={key!r}')
            off += (length + 3) & ~3
        print('  tail:', r.data[-120:].hex(' '))
        print('  ascii:', ''.join(chr(b) if 32 <= b < 127 else '.' for b in r.data[-200:]))
