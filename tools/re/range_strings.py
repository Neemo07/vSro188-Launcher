import json
import sys

path = 'native_map/strings.json'
lo = int(sys.argv[1], 0)
hi = int(sys.argv[2], 0)
strings = json.load(open(path, encoding='utf-8'))
last = None
for s in strings:
    if lo <= s['rva'] <= hi:
        gap = '' if last is None or s['rva'] - last < 24 else '\n'
        print(f"{gap}0x{s['rva']:06X} {'W' if s['wide'] else 'A'} {s['text']!r}")
        last = s['rva']
