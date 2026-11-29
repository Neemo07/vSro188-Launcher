import json

data = json.load(open('native_map/message_maps.json', encoding='utf-8'))
wanted = {'.?AVCBSClientApp@@', '.?AVCBSClientDlg@@', '.?AVCAgreement@@',
          '.?AVCConfigWindow@@', '.?AVCDivisionWindow@@', '.?AVCDownloadWindow@@',
          '.?AVCArticleWindow@@', '.?AVCDlgSelectHomePage@@'}
for name, info in data.items():
    if name not in wanted:
        continue
    print('==', name, hex(info['msgmap']), 'entries', len(info['entries']))
    for e in info['entries']:
        print(f"  msg=0x{e['msg']:04X} code={e['code']} id={e['id']} "
              f"last={e['last']} sig=0x{e['sig']:X} pfn=0x{e['pfn']:08X} {e['fn']}")
