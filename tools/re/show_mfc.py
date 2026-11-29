import json

data = json.load(open('native_map/mfc_classes.json', encoding='utf-8'))
mm = {int(k, 16) + 0x400000: v for k, v in data['message_maps'].items()}
for vt in data['vtables']:
    if vt['msgmap']:
        print(f"vtable 0x{vt['vtable']:08X} slots={len(vt['slots'])} mm=0x{vt['msgmap']:08X} entries={len(mm[vt['msgmap']]['entries_list'])}")
        print('   slots:', ' '.join(f'{s:08X}' for s in vt['slots']))
print()
# which runs contain the runtimeclass thunks?
rc = {v['thunk'] + 0x400000 for v in data['runtime_classes'].values()}
for vt in data['vtables']:
    hits = [s for s in vt['slots'] if s in rc]
    if hits:
        print('RC in vtable', hex(vt['vtable']), [hex(h) for h in hits])
