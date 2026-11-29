import struct
import sys

sys.path.insert(0, 'tools/re')
from pe import PE

pe = PE.load('Silkroad.exe')
d = pe.data
img = pe.image_base
text = next(s for s in pe.sections if s.name == '.text')
for s in pe.sections:
    n = 0
    for off in range(s.raw_ptr, s.raw_end - 4, 4):
        v = struct.unpack_from('<I', d, off)[0]
        if text.va <= v < text.va_end:
            n += 1
    print(f'{s.name:8} code-ptr dwords: {n}  (raw {s.raw_size//4})')

# dump 0x94000 region
start = 0x94000
chunk = d[start:start + 0x120]
for i in range(0, len(chunk), 16):
    row = chunk[i:i + 16]
    print(f'{start + i:06X}  {row.hex(" ")}  ' + ''.join(chr(b) if 32 <= b < 127 else '.' for b in row))
