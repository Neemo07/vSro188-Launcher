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
    return struct.unpack_from('<I', d, off)[0] if off >= 0 else 0


def cstr(va):
    off = pe.rva_to_off(va - img)
    end = d.find(b'\0', off)
    return d[off:end].decode('latin-1', 'replace')


for va in (0x49F748, 0x49FA4C):
    print(f'--- COL? 0x{va:08X} ---')
    for i in range(0, 24, 4):
        print(f'  +{i}: {u32(va + i):08X}')
    t = u32(va + 12)
    print('   tdesc ->', hex(t), cstr(t + 8) if t else '')

rc = json.load(open('native_map/mfc_classes.json', encoding='utf-8'))
mm_thunks = {v['thunk'] + img: (k, v) for k, v in rc['message_maps'].items()}
for thunk, (k, v) in mm_thunks.items():
    hits = []
    for off in range(0, len(d) - 4, 4):
        if struct.unpack_from('<I', d, off)[0] == thunk:
            hits.append(pe.off_to_rva(off) + img)
    # find vtable start: walk back while dword is code pointer
    starts = []
    for h in hits:
        s = h
        while True:
            prev = u32(s - 4)
            if 0x401000 <= prev < 0x493CF3:
                s -= 4
            else:
                break
        starts.append(s)
    print(f'mm 0x{int(k,16)+img:08X} thunk 0x{thunk:08X} entries={len(v["entries_list"])} '
          f'slots={[hex(x) for x in hits]} vtables={[hex(x) for x in starts]}')
