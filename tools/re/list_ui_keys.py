import json

for item in json.load(open('native_map/strings.json', encoding='utf-8')):
    text = item['text']
    if text.startswith(('UILM_', 'UIIT_', '@UIC_', 'UIIT_STT_')):
        print(f"0x{item['rva'] + 0x400000:08X} {text}")
