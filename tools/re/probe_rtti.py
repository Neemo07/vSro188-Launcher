import struct
import sys

sys.path.insert(0, 'tools/re')
from pe import PE

pe = PE.load('Silkroad.exe')
d = pe.data
img = pe.image_base


def u32(o):
    return struct.unpack_from('<I', d, o)[0]


print('--- 0x49B844 region ---')
o = 0x49B844 - img
for i in range(-16, 64, 16):
    row = d[o + i:o + i + 16]
    print(f'{0x49B844 + i:08X}  {row.hex(" ")}  ' + ''.join(chr(b) if 32 <= b < 127 else '.' for b in row))

cols = []
for s in pe.sections:
    for off in range(s.raw_ptr, s.raw_end - 20, 4):
        if u32(off) != 0:
            continue
        tdesc = u32(off + 12)
        cdesc = u32(off + 16)
        if not (0x1000 < tdesc < 0x200000 and 0x1000 < cdesc < 0x200000):
            continue
        t_off = pe.rva_to_off(tdesc)
        if t_off < 0:
            continue
        if d[t_off + 8:t_off + 11] != b'.?A':
            continue
        cols.append((pe.off_to_rva(off), tdesc, cdesc))
print('COLs found:', len(cols))
for c in cols[:10]:
    print('  col', hex(c[0]), 'tdesc', hex(c[1]), d[pe.rva_to_off(c[1]) + 8:pe.rva_to_off(c[1]) + 60].split(b'\0')[0].decode('latin-1'))

# vtable scan: any dword in rdata whose target is a COL, record preceding slot
vt = {}
for s in pe.sections:
    for off in range(s.raw_ptr, s.raw_end - 4, 4):
        v = u32(off)
        if v < 0x1000 or v > 0x200000:
            continue
        for c in cols:
            if c[0] == v:
                vt[pe.off_to_rva(off) - 4] = c
                break
print('vtables:', len(vt))
for k in list(vt)[:10]:
    print('  vt', hex(k), 'col', hex(vt[k][0]))
