import json
import re
import sys

path = sys.argv[1] if len(sys.argv) > 1 else 'native_map/strings.json'
pat = re.compile(sys.argv[2] if len(sys.argv) > 2 else r'.', re.I)
strings = json.load(open(path, encoding='utf-8'))
seen = set()
for s in strings:
    if pat.search(s['text']) and s['text'] not in seen:
        seen.add(s['text'])
        print(f"0x{s['rva']:06X} {'W' if s['wide'] else 'A'} {s['text']!r}")
