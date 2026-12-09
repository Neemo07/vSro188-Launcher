# Findings

## Native config dialog reconstruction (T1.1)

Authoritative anchors read from `Silkroad.exe.c` this session:

- `sub_43D6F0`: `CConfigWindow` ctor defaults at object offsets: format `+392=1`; width `+396=1024`; height `+400=768`; `+404=1`; `+405=2`; `+406=0`; `+407=1`; `+408=0`; `+409=1`; `+410=1`; language list at `+452/+456/+460`; `+388=3`; resolution table seeded with the native 11 entries if global `dword_4BAF78` is empty.
- `sub_43DE60`: optional `manylanguage.txt` loader when `dword_4BAF90==4`; client rect into `+356`; font from `UIC_STT_FONTNAME` via `CreateFontA(12,6,...,face)`; calls control creation, bitmap init, text drawing, then `sub_43B5C0`; on load failure sets `+406=1`, and when language mode 4 sets `+404=0`,`+408=4`, then saves.
- `sub_43B5C0` / `sub_43B850`: exact binary `silkcfg.dat` format. Header U32 format; format 1 stores 16 raw bytes; otherwise U32 width, U32 height, bytes `+404..+408`, and `+409/+410` only for format 3. Writer always emits format + 3 U32s + 7 bytes.
- `sub_43BFA0`: dynamic controls and their positional specs: 1109 OK/ok.dat; 1107/1108 sound On/Off using soundbox.dat; 1100 resolution combo; 1102/1103 language combo when language mode 4; 1104/1105 graphic On/Off buttons; 1106 second graphic combo; 1102/1103 first/primary graphic combo; 1104/1105 brightness combo. Native strings are resolved through `CTextStringManager`; missing text source falls back to keys.
- `sub_43A780`: memory DC sized to client rect; selected base background `bg_1/bg_2/bg_3.dat`; blits `window_option.dat` using specs `3004` (position) and `6` (size).
- `sub_43AB30`: draws translated labels via vtable slot 104: `UILM_TEXT_RESOLUTION`, `UIIT_STT_GRAPHIC_QUALITY_CONTROL1/2`, `UILM_TEXT_BRIGHT`, optional `UILM_TEXT_MANY_LANGUAGES_SUPPORT`, `UILM_TEXT_SOUND`, `UILM_TEXT_TURN_ON`, `UILM_TEXT_TURN_OFF`.
- `sub_43D170` / `sub_43D2E0`: sync combo selection from state; on OK read `CB_GETCURSEL`, map resolution via global table, update state, save, and `PostMessageA(parent, WM_USER+0x470, 2, 0)`.

Runtime anchors already confirmed earlier: config child window `332x231`; controls at relative rects: OK `(161,290,217,319)`, sound `(197,256,217,276)`/`(257,256,277,276)`, resolution combo `(47,149,159,169)`, brightness combo `(197,149,309,223)` area, graphic buttons `(47,181,67,201)`/`(197,181,217,201)`, secondary combo `(197,203,309,223)`. These match spec positions after `-100` Y adjustment in native code.

Evidence correction (same session): the lowercase probe path is absent, but `server_dep\Silkroad\TextData\textuisystem.txt` exists in `Media.pk2` (1,040,428 bytes, UTF-16LE BOM). Extracted to `C:\Users\ImPro\AppData\Local\Temp\opencode\silk_assets\textuisystem.txt` via `tools\re\extract_text_table.py`. Confirmed key captions include `UILM_TEXT_RESOLUTION="Set Resolution"`, `UILM_TEXT_BRIGHT="Set Brightness"`, `UILM_TEXT_SOUND="Set Sound"`, `UILM_TEXT_TURN_ON="On"`, `UILM_TEXT_TURN_OFF="Off"`, `UIIT_STT_LOW="Low"`, `UIIT_STT_MIDDLE="Medium"`, `UIIT_STT_HIGH="High"`, `UIIT_STT_GRAPHIC_QUALITY_CONTROL1="Graphic 1"`, `UIIT_STT_GRAPHIC_QUALITY_CONTROL2="Graphic 2"`, `UIC_STT_FONTNAME="Arial"`. The visible `Environment Setting` title comes from native spec rendering/dialog chrome, not a simple text key; use the exact visible caption only where the original screenshot proves it.

Remaining evidence limit: `Launcher\LauncherReview.dat` remains absent from `Media.pk2`; review/guide/movie visible content cannot be fabricated.

## Config controls: native ids, assets, and commit (verified 2026-11-29)

`sub_43BFA0` creates the controls at runtime with ids `1,2,3,5,6,7,8,9,10`, and the OK button is the dialog member bound by `DDX_Control(a2, 0x3F1, this + 29)` (`0x3F1 = 1009`). The `11xx` numbers come from `sub_448A00(field, 11xx)` and select layout rects only, never control ids. Creating the OK button as `1109` silently disables `ON_BN_CLICKED(1009)` and the config is never committed. Probe proof after the fix: `silkcfg.dat` goes from `03 00 00 00 01 00 00 00 00 05 00 00 00 04 00 00 02 02 00 01 00 02 01` to `03 00 00 00 01 00 00 00 20 03 00 00 58 02 00 00 03 04 01 01 00 02 01` (23 bytes, 800x600, brightness 4, graphic1 3).

Combo assets: `sub_4436E0(combo, "\\Launcher\\config_box.dat", "\\Launcher\\new_scroll_down.dat")`. `config_box.dat` is 183x14 (1 px light border, black interior) and is stretched into the item rect `(0, 0, rcButton.left, clientHeight)`. `new_scroll_down.dat` is 20x60: three 20x20 frames stacked vertically, selected by the byte at `+224` (`sub_443250`: 0 normal, 1 focus -> srcY = 2H/3, 2 pressed -> srcY = H/3). `soundbox.dat` is 40x20 = two frames, frame 0 unchecked and frame 1 checked, confirmed by a 0.0 pixel diff for all four check boxes.

Label rendering: `sub_43AB30` draws every caption with `DrawTextA(..., flags = 0)`, i.e. DT_LEFT|DT_TOP inside the 14 px spec rect. DT_VCENTER|DT_SINGLELINE shifted every glyph one pixel down; with `DT_LEFT` the label pixel bounds match the reference exactly (`Set Resolution` at x33..104 / y38..44).

Pixel verification (probe screenshot vs the original 332x231 capture, per-control rects): caption, resolution combo, brightness combo, graphic-1/2 checkboxes, graphic-1/2 combos, On/Off and OK all report `avg 0.00, max 0`. The only whole-window residual is the launcher background, because `byte_4BAF66 = rand() % 3` picks `bg_1/bg_2/bg_3` per process; with the matching variant the blit at `(15,99)` is exact.

## Division/article/download dialogs and launcher event flow (verified 2026-11-29)

`DIVISIONINFO.TXT` is binary, parsed by `sub_439170` with the reader `sub_435FF0` (string = `u32 length` + `length + 1` bytes including the NUL):

```
u8  type                 // byte_4BAF64: 1 = Silkroad_TestIn, 6 = Silkroad_TestExt, else Silkroad
u8  count
count * {
    str  text_key        // resolved through textuisystem ("DIV01" -> "Yahoo Division 01"); empty -> "Unknown"
    u8   channels
    channels * str ip
}
```

The shipped file is 31 bytes: type `0x16`, count 1, key `DIV01`, 1 channel, `192.168.1.120`; every byte is consumed exactly. The selected division (`byte_4BAF65`, `0xFF` = none) persists at `HKLM\SOFTWARE\Joymax\<application>\Division` as `REG_DWORD`, where application is `Silkroad`, `Silkroad_TestIn` or `Silkroad_TestExt` derived from the type byte (`sub_436060`, `sub_436110`, `sub_452610`).

`CDivisionWindow` layout comes from spec 9/10/11: window 274x121 at (384,99); list rows start at x 3, y 50, width 252, row stride 24, and each row borrows the `bg_division_N` slice at source y `50 + 21*i`. `division_select.dat` is blitted at (15,5) for the selected row. Column text rects: name x 36 to the client width, ping x 136 to right edge 186 (right-aligned, `spec[2]` is the right edge in this handler), condition x 211 to the client width. Ping > 100000 renders "N/A"; 1 ms <= ping < 500 ms renders `UILM_STT_DIVISION_RECOMMENDATION`, otherwise `UILM_STT_DIVISION_NOT_RECOMMENDATION`. The window calls `SetTimer(hwnd, 1, 0x2710)` (`sub_452580`), kills it on close (`sub_452850`), and posts `WM_USER+0x7E8` to its parent (`sub_452700`).

Native message maps (native_map/message_maps.json, now mirrored in the reconstruction):

| class | messages |
|---|---|
| CDivisionWindow | 20 WM_ERASEBKGND, 16 WM_CLOSE, 275 WM_TIMER, 2 WM_DESTROY, 1124 = 0x464 (row click), 3024 = 0xBD0 (ping reply) |
| CArticleWindow | 20, 513 WM_LBUTTONDOWN, 2, 275, 32 WM_SETCURSOR, 522 = 0x20A |
| CDownloadWindow | 16 WM_CLOSE, 20 WM_ERASEBKGND |
| CBSClientDlg | 55 WM_QUERYDRAGICON, 273/1000-1012 commands, 20, 132 WM_NCHITTEST, 16 WM_CLOSE, 522, 1135-1137, 5104-5115, 2024 = 0x7E8, 275 |

Message-id convention (corrected 2026-11-29): the native map entries are the literal message ids, and `sub_40BE30` posts them unchanged with `PostMessageA(hwnd, a1, ...)` (`sub_40BE30` only subtracts `WM_USER` for the queue-dispatch path). So the launcher notifications are `0x13F0..0x13FB` and `0x464/0x46F/0x470/0x471/0x7E8/0xBD0` as-is, not `WM_USER + id`. The reconstruction previously registered `WM_USER + id` (0x400 higher), so every live notification was dropped while the hand-written probes posted the same wrong value and passed. All registrations, posts and probe scripts now use the raw ids.

The headline rows keep two states: `0x464` with `wParam 2` selects and `0` clears (`sub_444D40`), and a row click (`sub_444D00`, custom `0xBD11`) posts `0x471` with the row index to the parent, which `sub_434B50` maps to `sub_434A30(this, 1)` + `sub_44C6D0(article, index)`.

`sub_4351D0` launches `sro_client.exe` with the literal command line `"<dir>\sro_client.exe" <hwnd> /<divisiontype> <division> <language>` (256 language when the network engine did not report one). `sub_434EA0`/`sub_4350F0`/`sub_435010` open `IEXPLORE.EXE` with the URLs from `launcher\reflinkurl.txt` (`{ 1, "url" }` homepage, 2 movie, 3 guide), and fall back to `MessageBoxA("Explorer Execute ERROR")` when `ShellExecuteA` returns < 32.

Startup (`sub_439E50`): one division connects directly, otherwise the division window is shown; for the Korea configuration (`dword_4BAF90 == 0`) the review window is created from `LauncherReview.dat` and the refresh timer is `0xBF` at 3,600,000 ms.

Asset check against the shipped `Media.pk2`: `bg_division_1..3.dat` (34472 B), `division_1..3.dat` (10580 B), `division_select.dat` (1056 B) and `new_scroll_down.dat` (2276 B) are all present, so the division window can be rendered from real data. `Launcher\LauncherReview.dat` remains MISSING, which is why the review/guide/movie *content* pages cannot be reconstructed.

The shipped `divisioninfo.txt` contains exactly one division, so the native startup path never opens the division window with this client. The window was validated with a temporary variant that always creates it: child `#32770` at (384,99) size 274x121 with a 252x24 row, the text-table name `Yahoo Division 01`, the `N/A` ping column, the recommendation condition and the `division_select.dat` overlay all rendering from the real assets.

## Gateway handshake and client notifications (T5.1-T5.5, verified 2026-11-29)

`sub_439AD0` (`LoadServerConfig`) validates the client files in this order: `sub_439170`/`DIVISIONINFO.TXT` -> `UILM_MSG_FAILED_LOAD_CONNECT_IP`, `SV.T` -> `UILM_MSG_FAILED_LOAD_VERSION`, `GATEPORT.TXT` -> `UILM_MSG_FAILED_LOAD_CONNECT_PORT`, empty port -> `UILM_MSG_INVALID_CONNECT_PORT`. On success it stores the port at object `+1386` (`u16`) and the decoded version at `+1388` (`u32`).

`SV.T` is `u32 length` + a Blowfish-encrypted payload; the shipped file is 1024 bytes with length 8 and decodes to `"1"` with key `"SILKROAD"` (the first 8 bytes of the 12-byte `"SILKROADVERS"` literal copied by `qmemcpy(v31, "SILKROADVERS", 12)`; `sub_446650` receives key length 8 and `sub_446BE0` runs the block loop). `GATEPORT.TXT` is the ASCII text `"15779"`.

`sub_438CA0` performs the handshake: `SetCurrentDirectoryA(+1364)`, then `CClientNet::StartupAndConnect(1, hwnd(+32), (u8)byte_4BAF64, "SR_Client", version(+1388), gateway list(+1372), &channel(+1384), port(+1386), rootDir(+1364), lpLastError, 0)`. The gateway list is built by `sub_438330`, which selects the stored division (`byte_4BAF65`) out of the parsed division vector (+1396) and appends one node per channel with the random ping value, the channel index and the address; `StartupAndConnect` therefore tries the inner address, then the outer one. `sub_439000` interprets the result: `9` -> `UILM_MSG_GATEWAY_NOT_IN_SERVICE` formatted with `"http://"`, any other non-zero value -> `UILM_MSG_FAILED_INIT_NETENGINE` formatted with `(code, GetLastError())`.

Startup rule (`sub_439E50`): with exactly one division `byte_4BAF65` is forced to `0` and `sub_439000` runs inside `OnInitDialog`; with several divisions `byte_4BAF65` stays `0xFF` and the handshake starts from the division window close notification. The reconstruction mirrors this with `CBSClientDlg::ConnectGateway()`, called from `OnInitDialog` for the single-division case and from the `WM_USER+0x7E8` handler otherwise.

Notification map from `native_map/message_maps.json` plus disassembly of the bodies Hex-Rays could not emit:

| id | body | behavior |
|---|---|---|
| 0x13F0 (5104) | `sub_421B50` | `return 0`; the launcher drops game packets |
| 0x13F1 (5105) | `sub_438540` | switch wParam: 1 `UILM_MSG_DETECTED_ABNORMAL_DIRECTX`, 2 download-manager init (`sub_440870` then `RequestShardList`), 3 `UILM_MSG_GATEWAY_NOT_IN_SERVICE`, 4 `UILM_MSG_DETECTED_ABNORMAL_MODULE`, 5 `UILM_MSG_DETECTED_PATCH_DIABLE` then browser and exit |
| 0x13F4 (5108) | `sub_434AD0` | copies `CClientNet::GetShardList()` into the runtime server combo |
| 0x13F5 (5109) | `sub_4344D0` | `sub_43E740(window)`, state 2, invalidate |
| 0x13F6 (5110) | `sub_4335F0` | `sub_43E750(window, wParam, patchProgress)` |
| 0x13F7 (5111) | `sub_4335D0` | `sub_440380(window, currentFile)` |
| 0x13F8 (5112) | `sub_4388A0` | `sub_43F9A0(window)`, patch flag and target version, then `sub_437C00` |
| 0x13F9 (5113) | `sub_437B30` | `UILM_MSG_FAILED_PATCH` formatted with the error code, teardown, app exit |
| 0x13FA (5114) | `sub_437990` | teardown, `CClientNet::Shutdown()` |
| 0x13FB (5115) | `sub_4379B0` | `UILM_MSG_SERVICE_GATEWAY_CONNECT`, then `UILM_MSG_SERVICE_GATEWAY_SELECT` (MB_YESNO), teardown, `Shutdown()` |
| 0x7E8 (2024) | `sub_439640` | if `GetConnectingFlag()==0` run `sub_439000` |

`sub_437C00` (used by 0x13F8) keeps a live session when `GetConnectingFlag()==1` and `RequestCharacterList()` succeeds; otherwise it tears down and shuts the engine down. The reconstruction implements that branch verbatim.

Remaining evidence limit: the runtime server combo built by `sub_434590`/`sub_4346C0` (called from `sub_434A20`) is absent from the dump, so the 0x13F4 shard-list notification has no UI target and stays unmapped; the `IDD_BSCLIENTDLG` template (resource 102) contains only the six buttons, so the combo is created at runtime and cannot be rebuilt from the resource alone. `sub_434AD0` is decoded and ready once that combo exists.

Correction (Phase 6 disassembly): `sub_434590`/`sub_4346C0` do not create a server combo. They create the two persistent child pages decoded below, and 0x13F4's `sub_44C910` fills the article page from `CClientNet+0x1BC`, whose container element layout is still undecoded.

Runtime proof of the handshake: `Silkroad_probe.exe` (this build) held `TCP 192.168.1.120:31454 -> 192.168.1.120:15779 ESTABLISHED` while the main `#32770` dialog stayed at 700x419 with no message box, confirming that the port from `GATEPORT.TXT` and the division address from `divisioninfo.txt` reach the gateway. The deployed `C:\Users\ImPro\Downloads\Client\Silkroad.exe` (484864 bytes, SHA-256 `27DA5F3C0F860DB41B365A75F3E44965B4BA0E3A4BBF7242EDFA5FE3D0E5DF97`) reproduced the same result (`TCP 192.168.1.120:31529 -> 192.168.1.120:15779 ESTABLISHED`, dialog 700x419), `GFXFileManager.dll` stayed at `E5943B31543BA496D21B3093BFC838DCFB665AE5DCF82BAEFACA64AD6EE133DC`, and `silkcfg.dat` is byte-identical to the backup.

## Persistent child pages and page switching (T6.1-T6.4, verified 2026-11-29)

Disassembly of the two functions called by `sub_434A20` inside `OnInitDialog` shows that the launcher never opens the option page or the article page as modal windows:

- `sub_434590` allocates `0x1D0` bytes, runs the `CConfigWindow` constructor (`sub_43D6F0`), calls virtual slot `0x134` (index 77) as `Create(0x9C, parent)`, `MoveWindow(spec 6 = 15, 99, 332, 231, FALSE)` and `ShowWindow(SW_HIDE)`. The pointer lands in `+0x4F0` and `+0x4F4`.
- `sub_4346C0` calls `sub_44C7C0(+0x52C, parent)`, which allocates `0x278` bytes, runs the `CArticleWindow` constructor (`sub_44D360`, vtable `0x49784C`), calls `Create(0xAC, parent)`, `MoveWindow(spec 3 = 15, 99, 332, 231, TRUE)` and `ShowWindow(SW_HIDE)`. `sub_40E610` reads `+8`, so `+0x4EC` holds the article HWND.
- The same function then places the six template buttons with `sub_448A00` specs `0x3ED/0x3E9/0x3EA/0x3EB/0x3E8/0x3EC` (1005 start, 1001 home, 1002 exit, 1003 movie, 1000 start-in-template, 1004 exit-in-template) and `MoveWindow(..., TRUE)`.

Page machinery:

| anchor | behavior |
|---|---|
| `+0x4E4` | active page byte, `0` after a hide |
| `+0x4E8[1]` | article HWND |
| `+0x4E8[2]`, `+0x4E8[3]` | option page object (`CConfigWindow`) |
| `sub_434A30(index)` | hide the active page via `sub_434670`, `ShowWindow(SW_SHOW)` the requested page, store it in `+0x4E4` |
| `sub_434670(index)` | hide the active page; when `index == 1` also resets the article scroll with `sub_44C610(article, 0)` |
| `WM_USER+0x46F` | `sub_434A30(wParam)`: show page |
| `WM_USER+0x470` | `sub_434670(wParam)`: hide the active page, posted by the option page after a commit |
| `WM_USER+0x471` | `sub_434B50`: when `wParam < 4` show page 1 and select that article entry |
| command 1006 | `sub_434B80`: skip when already on page 2, else show page 2 and run `sub_43D540` = reload `silkcfg.dat`, sync controls, redraw |
| `WM_NCHITTEST` | `sub_433750` returns `2` (HTCLIENT) for every point |
| `WM_MOUSEWHEEL` | `sub_434550` forwards to the article window through `sub_44D530`, then calls the base handler |
| `WM_CLOSE` | `sub_434530` posts `WM_DESTROY`, which is `sub_437C40` = teardown plus `PostQuitMessage(-1)` |

The reconstruction now creates both pages as hidden children (`CreateClientWindows`), keeps `m_pages[1..3]`, implements `ShowPage`/`HidePage`, routes `0x46F`/`0x470`/`0x471`, forwards wheel input to the article page, returns `HTCLIENT` from `WM_NCHITTEST`, and sets the window caption with `SetWindowTextA("Silkroad Online Launcher")` as `sub_455C04` does.

Runtime proof (`Silkroad_probe.exe`, this build): the main `#32770` reports the title `Silkroad Online Launcher`; `EnumChildWindows` lists the six buttons plus two hidden `#32770` children of 332x231; `WM_USER+0x471` with `wParam = 1` makes the article page visible, `WM_USER+0x470` hides it again, and command 1006 shows the option page with its combos/checks. Pressing the option page OK button writes `silkcfg.dat` and hides the page. Background sampling with the page hidden and shown returns identical pixels at the same screen coordinates, so the child page blits the correct launcher-background slice; only the per-process `rand()%3` background variant explains any residual against the older modal capture.

`tools\re\verify_pages.py` reproduces that sequence against the client directory and is the gate for this phase. The deployed `C:\Users\ImPro\Downloads\Client\Silkroad.exe` (489984 bytes, SHA-256 `A36CCC7127D50AB0660C40F3F7FFDF8E1C61E8DE8AF94DB2B47124E650D1BA38`) passed build, `ctest` 2/2, `verify_res.py` 65/65 and `verify_deploy.py`; `silkcfg.dat` was restored byte-identical to the backup after the commit probe.

## Download strip (T7.1-T7.4, verified 2026-11-29)

The patch strip is a real child dialog, not a text overlay:

- `sub_43E8D0` reads spec 2 = `(0, 376, 700, 43)`, allocates `0xB4` bytes for the `CDialog` template `0xB0` (176 = `IDD_DOWNLOAD`), calls `Create(176, parent)`, `MoveWindow(..., 1)` and then `sub_441020`.
- `sub_441020` caches the client rect, calls `sub_440B80` (gauges) and `sub_440EC0` (background cache), then blits the cache.
- `sub_440EC0` loads `\Launcher\bitmap_g.dat` as the strip background.
- `sub_440B80` creates gauge A (id 145) at spec 7 = `(6, 6, 688, 13)` and gauge B (id 146) at spec 8 = `(6, 24, 688, 13)`; both use the `sub_445660` ctor, `sub_4457D0(ctrl, 0)` (black cell cache), `sub_445920(ctrl, "\Launcher\gauge.dat")`, and start hidden.
- `sub_445A00(ctrl, value)`: percent = `value / max * 100`, the gauge bitmap is stretched into `percent * width / 100` at full height, and the caption is either the custom string (`sub_445E00`) or `"NN%"`, drawn with `DrawText` flags `1` (DT_CENTER) over `(0, 0, width, height - 1)`; the cache is then blitted to the window.
- `sub_43E740` (0x13F5) shows both gauges, clears gauge A's caption and invalidates the strip.
- `sub_441060` (0x13F6) sets gauge A to the reported percent, formats `"%s\%s"` from the patch entry (`+264` directory, `+4` file name) for gauge B's caption, and sets gauge B to the same percent.
- `sub_440380` (0x13F7) adds a `0x32C`-byte patch entry to the strip and pushes its progress.
- `sub_43F9A0` (0x13F8) marks the strip complete.

Reconstruction: `CDownloadWindow` now moves itself to the spec-2 strip, paints `bitmap_g.dat`, hosts two `CProgress` children (ids 145/146) fed by `gauge.dat`, and `CProgress::OnPaint` reproduces `sub_445A00` (black cell, stretched gauge, centred caption). `0x13F1` case 2 creates the strip through `Begin`, `0x13F5` reveals the gauges, `0x13F6`/`0x13F7` update percent and file caption, `0x13F8` completes it.

Runtime proof (`tools\re\verify_download.py`): after `0x13F1` with `wParam = 2` the strip exists at `(333, 531, 700, 43)` in screen coordinates (client `(0, 376)`), gauges at `(339, 537, 688, 13)` and `(339, 555, 688, 13)`, both hidden; `0x13F5` makes them visible. A capture of the strip shows 1366 distinct sampled colours from `bitmap_g.dat` plus black cells with 87 near-white text pixels (the `"0%"` caption).

Deployed `C:\Users\ImPro\Downloads\Client\Silkroad.exe` (497664 bytes, SHA-256 `4200172CEF2F81FDDE55827CA91735D433E0E4576D33D240772CE588AE03DD79`) passed build, `ctest` 2/2, `verify_res.py` 65/65, `verify_pages.py`, `verify_download.py`, `verify_dialogs.py` 70/70, `verify_gateway.py` 34/34, `verify_article.py` and `verify_deploy.py`; `silkcfg.dat` stayed at the backup hash `B0D83206...1521D08`.

## Headline rows and article fill (0x13F4, verified 2026-11-29)

The four texts above the article page are the gateway shard list, not static
news. Evidence chain:

- `sub_44C7C0(this+1324, launcher)` stores the parent, resizes the row vector
  with `sub_44C420`, calls `sub_44C4A0` (rows), then creates the article dialog
  (`0x278` bytes, template `0xAC` = 172) at spec 3 and hides it.
- `sub_44C4A0` reads `sub_448A00(..., 5)` from `launcher\refresources.txt`,
  which is `{ 5, 17, 21, 332, 17 }` ("article headline"). It creates exactly four
  `CImgStaticWnd` controls (`0xD8` bytes, `sub_444A80`) at
  `(17, 21 + 18*i, 349, 38 + 18*i)`, ids 0..3, and hides each one.
- Each row loads `\\Launcher\\bg_N.dat` (the same variant as the main window),
  `\\Launcher\\update_focus.dat` and `\\Launcher\\update_select.dat` through
  `sub_445560` -> `sub_4451B0`. Both overlay bitmaps are 332x17x8bpp.
- `sub_455C04` (SetWindowText) sets the caption and `sub_455C9E` shows the row;
  a row only becomes visible once it has text.
- `sub_444E80` (WM_PAINT): unselected rows blit the background slice at the
  control's parent-relative origin (`sub_444D60` caches it), selected rows blit
  `update_select.dat`; the caption uses Arial 12 (weight 600 and `RGB(255,255,255)`
  when selected, weight 400 and `RGB(255,229,180)` otherwise) inside
  `(14, 0, right, bottom)` with `DrawTextA` flags 52 (VCENTER|SINGLELINE|EXPANDTABS).
- `sub_434AD0` (0x13F4) guards on `this+1416` (the review page flag, set when
  `LauncherReview.dat` opens) and defers with `this+1420`; otherwise it calls
  `sub_44C910(article, GetShardList())`, and when the vector is non-empty
  `sub_434A30(this, 1)` shows page 1 and `sub_44C6D0(article, 0)` selects entry 0.
- `sub_44C910` walks the shard vector, formats each entry through `sub_44BEE0`
  (`sprintf("%d.%d %s", u16@58, u16@60, name)`), calls `sub_44C690(index, text)`
  and advances the append counter at `this[12]`. `sub_44C690` indexes the row
  vector at `+0x14/+0x18` and sets the text, so more than four shards would throw
  `std::out_of_range`; the reconstruction clamps to four rows.
- `sub_44C6D0(index)` deselects the previous row and sends `0x464` with `wParam 2`
  to the new one (`sub_444D40` stores the state byte and invalidates).

Reconstruction: `CImgStaticWnd` now carries the native row behaviour
(`SetImages`, `SetSliceOrigin`, `SetRowText`, `SetSelected`, `SetRowIndex`, the
`0x464` state message and the `0x471` click post). `CBSClientDlg` creates four
hidden rows at spec 5, `0x13F4` fills them through
`launcher::FormatArticleCaption` (unit-tested `"%d.%d %s"`), then shows page 1
and selects row 0; `0x471` selects the clicked row.

Live data flow, corrected in Phase 9: `0xA104` is the gateway's launcher article
list, not a download abort. The wire format was proven from a 1356-byte capture
(`a104.bin`):

```
u8   count
per entry:
  u16 len + title (cp949)
  u16 len + body  (cp949, CRLF line endings, <br> is the drawer's break)
  6 x u16        timestamp y, m, d, h, mi, s
  u32            checksum
```

The capture parses exactly four entries (`Test 4 .. Test 1`, bodies 312/312/312/
315 bytes, dated 2026-11-29) and `ParseArticleList` rejects any mismatch between
the declared count and the consumed bytes. The 1356-byte payload plus its 64-byte
zero tail is kept as `tools\re\fixtures\a104_article_list.bin` and re-parsed by
`tools\re\verify_article_wire.py`. The old `OnMsgServerList` (0xA101) and
`OnMsgDownloadAbort` (0xA104) handlers were removed; `0xA101` is never registered
by the shipped launcher in this flow. The caption is article month/day plus
title, so `FormatShardCaption` was replaced by `FormatArticleCaption`.

Article page rendering matched against the shipped launcher pixel for pixel:

- the page blits its own `(15, 99)` slice of the launcher background and draws
  `window_update.dat` (332x23) as the "Notice" caption bar;
- the body is white text in a box inset 10 px from the page left, starting 30 px
  below the page top and clipped at the scroll column (x 313);
- the drawer font is `UIC_STT_FONTNAME` resolved through the launcher text table
  (Arial) at 12 px; the native lays the body out on a 19 px line pitch and wraps
  at the page width, so eleven `Test` words fill 281 px and the twelfth starts
  the next line;
- `CImgScrollBar` (sub_444600) is the composed native control: `scroll_up` /
  `scroll_down` carry three 16 px frames (normal, focus, pressed),
  `scroll_move.dat` is the thumb and `scroll_back*.dat` the track; the bar is
  created hidden and only appears when the body is taller than the text box.

Deviations and limits recorded here:

- The native review-page guard (`this+1416` / `this+1420`) has no counterpart
  because `Launcher\LauncherReview.dat` is absent from `Media.pk2`; the article
  list handler always applies.
- `sub_44C690` indexes the row vector and throws `std::out_of_range` past four
  articles; the reconstruction clamps to four rows.
- The real patch-file transfer (`CDownloadMgr` / `fileTransMgr`, opcode `0x6004`)
  is still not exercised: the article list arrives on the `0xA100 -> 0x6104 ->
  0xA104` exchange, so no patch files are requested by this gateway.

Runtime proof (`tools\re\verify_article.py`): the four rows exist at
`(350, 176)`, `(350, 194)`, `(350, 212)`, `(350, 230)`, each `332x17`; with the
gateway online all four carry `11.29 <title>` captions and are visible, the page
opens on `0x13F4`, its rendered body has white pixels inside the text box, and
`0x470` hides the page again. A screen capture of the reconstruction matches the
shipped launcher's article page: identical eight wrapped lines at y 132, 151,
170, 189, 208, 227, 246 and 265 with spans 281/21/281/281/281/47/281/73.

## Patch transfer leg (Phase 10)

`CFileTransMgr::OnFileTransferEvent` imports a completed download through
`CPackerFM::ImportCompletedFile`, and `CUncompZlib::DecompressFile` expands
`[u32 unpackedSize][zlib stream]` payloads first. Both legs are now covered by
`launcher_selftest` (`CheckFileTransferImport`): it mounts a temporary client
root, imports 4096 plain bytes, decompresses the 19-byte zlib fixture for
`"ABCDEFGH" x 8`, and compares the written files byte for byte. The test needs
`GFXFileManager.dll`, so the test target copies the built DLL beside itself.

Bug fixed in the completion path: `OnMsgDownloadComplete` used to hand `nullptr`
to `OnFileTransferEvent`, so a real transfer could never decompress or import
anything. The native code passes the session's sink file (`CSession+36`), which
the reconstruction now exposes as `CNetEngine::GetOpenFile(sessionId)`.

Live gateway behaviour, measured against the running server (account DB
`SRO_VT_ACCOUNT`, patch metadata in `_ModuleVersion` / `_ModuleVersionFile`):

- `_ModuleVersionFile` is empty on this server, so the gateway answers `0xA100`
  with `result=1` (client up to date) and the article list follows.
- Inserting one `_ModuleVersionFile` row and raising `_ModuleVersion.nVersion`
  to 2 changes nothing while `LastFullVersion_SR_Client` stays 1: the shipped
  gateway compares the launcher version against that full-version value.
- Raising `LastFullVersion_SR_Client` to 2 makes the gateway answer `result=2`
  with `errCode=5`, i.e. "full client required". Both the shipped 32-bit
  launcher and the reconstruction render the same prompt, `UILM_MSG_DETECTED_PATCH_DIABLE`
  ("You have to install the full client. ...") in the `Silkroad Onlone` dialog,
  which proves the `0xA100` error path end to end.
- The patch-list branch (`result=2`, `errCode=2`, file list, `0x6004` transfer)
  is unreachable with this gateway configuration: the server has no patch
  generation setup (`Patch_Internal` is empty, no `download_files` payloads, no
  registered patch server beyond the local `DownloadServer.exe`), so the file
  transfer itself stays an evidence limit for the wire protocol. Everything
  downstream of the received bytes is proven by the selftest above.

The live experiment was reverted: `_ModuleVersionFile` is empty again, every
`_ModuleVersion.nVersion` is 1, `Server.cfg` matches its backup
(`4ABD7D14632E7C510960EDCFA7CBA03C5BC31D8B4DA97FD0828634A019EEB507`), the
`download_files` fixture is deleted, and both services were restarted.

## Patch client leg against a live patch list (Phase 11)

Module 9 is `SR_Client` in this server's `_ModuleVersion` table. With one
`_ModuleVersionFile` row (module 9, version 2, `patch_test.txt`, 304 bytes) the
gateway sends the real patch reply: `0xA100 result=2, errCode=2`, then the ansi
download-server IP, `u16` port, `u32` target version (=2) and one file record
(index, name, dir, size, packed flag). The reconstruction parsed the list
exactly (`patch_test.txt`, 304 bytes), which is the first end-to-end proof of
the client half of the patch message.

Three client bugs surfaced and were fixed on the way:

- `CFileTransMgr::Initialize` was called with an empty client root, because
  `ClientNetPatchProgress::clientRoot` is only filled by the "DownloadServer"
  identify path. `OnMsgPatchInfo` now falls back to
  `ClientNetSharedState::clientRootDir`, which `StartupAndConnect` already
  stores.
- `CPackerFM::MountRoot` opened every container in mode 1 and failed on
  `Media.pk2`; the shipped archives accept mode 0 (the launcher's own
  `OpenContainer("Media.pk2", "169841", 0)`), after which the client directory
  and all five pk2 archives mount.
- The launcher never opened the download-server session named in the patch
  reply, so `StartTransfers` could never run. `OnMsgPatchInfo` now connects to
  that address and points `activeSessionId` at the new session; the existing
  `OnMsgServerIdentify("DownloadServer")` handler then builds the request list
  and starts the transfer.

Limit: this machine's patch pipeline is not configured (`Patch_Internal` has no
payloads, no `Patch_Internal_Comp` is generated and the `DownloadServer` keeps
no patch relay), so the download server closes the connection right after
accept (`0x1001` then `0x1002`) without its `0x2001` identify. The `0x6004`
transfer therefore still cannot be completed against this server; everything
downstream of the received bytes is covered by `CheckFileTransferImport`.

The experiment was reverted again: the `_ModuleVersionFile` row is deleted,
`_ModuleVersion` is back to version 1, `Patch_Internal` is empty and the
services were restarted.


## Patch transfer end to end (Phase 12)

The server side now carries a real patch: module 9 version 2 (`_ModuleVersion`
row `Test1`, valid) with 55 `_ModuleVersionFile` records and the payloads in
`Patch_Internal`, `Patch_Internal_Comp` and `download_files\9_22`. Against that
setup the launcher performs the whole exchange:

1. `0xA100 result=2 errCode=2` -> download server `192.168.1.120`:`15881`,
   target version 2, 55 file records (`sro_client.exe` first, 4,273,707 bytes).
2. `0x6104` acknowledgement to the gateway (4-byte body, matching the native
   writer at `0x40AB77`).
3. A second session to the download server, `0x2001` identify, the server
   answers `0x2001 "DownloadServer"` and the transfer loop starts.
4. Per file: `0x6004 (index, offset)`, 4090-byte `0x1001` data chunks, a
   one-byte `0xA004` status from the server, then the client's own one-byte
   `0xA004` ack and the next `0x6004`.

Every payload arrives as `[u32 uncompressedSize][zlib stream]`, is decoded and
imported; the 55 imported files are byte-identical to `Patch_Internal`
(`python tools/re/verify_patch_transfer.py --run` -> `patched files=55
checked=55 missing=0 mismatch=0`). Root-level names are staged in `TempPath`
(the native rule) and everything else keeps its relative path; all five pk2
archives stay untouched because every record has `nToBePacked = 0`.

Five client defects were found while finishing the leg:

- `CSession::OpenFile` called `CSockStream::BeginFileTransfer`, which sets the
  send-file loop and pushed a 4096-byte chunk of the empty sink at the server
  right after `0x6004`. The download server dropped the session on it. Opening
  a sink no longer enters the send loop.
- `OnMsgDownloadComplete` read a `sessionId`/`fileId` pair from `0xA004`, but
  the server sends a single status byte; the over-read tripped `/GS`
  (`0xc0000409` in `ucrtbase`). The handler now reads that byte.
- `CSockStream::OnSessionMessage` closed the sink as soon as the last chunk
  arrived, so `CNetEngine::GetOpenFile` returned `nullptr` at import time and
  every import failed. The sink now stays open until `0xA004`.
- `CloseFileOrSession(0, fileId)` left the session's active-file slot set, so
  the next `OpenFileForSession` was refused and the transfer stalled after the
  first file. It is now called with the session id.
- The queue popped the finished file but never sent the next `0x6004`; the
  completion handler now dispatches it.

`verify_patch_transfer.py` is the repeatable proof: it maps every payload to its
client destination (root files to `TempPath`), optionally runs
`Silkroad_probe.exe`, and compares sizes and SHA-256. After the run the client
was restored (loose patch trees deleted, `sro_client.exe` still
`EB0F3094...`), the probe binary removed and the server left exactly as the
operator configured it (`_ModuleVersion` 9/1 invalid + 9/2 `Test1` valid,
`Patch_Internal` populated, gateway and download server running).

Note for the UI verifiers: while the gateway advertises version 2 the launcher
enters the patch flow instead of showing its pages, so `verify_pages.py` and
`verify_article.py` are run with the module version temporarily back at 1.

The operator then rolled the patch back and later re-uploaded a regenerated
one, so the launcher has been checked in both states. Rolled back
(`_ModuleVersion` module 9 at version 1, empty `_ModuleVersionFile`) the
gateway answers `0xA100 result=1` and `verify_pages.py`, `verify_article.py`,
`verify_download.py` and `verify_deploy.py` pass with no database toggle. With
the regenerated patch (module 9 version 2, 55 records, different payloads: the
dungeon files and `sro_client.exe` at 11,489,280 uncompressed bytes) the
transfer again delivers 55/55 byte-identical files.

One environment behaviour worth knowing: the first launcher start in the
seconds right after a gateway restart writes nothing (the patch reply is
missed), and the next start transfers normally. `verify_patch_transfer.py`
therefore retries the launch while no destination file appears.

## Closing the patch loop with the version file (Phase 13)

The launcher reports its client version from `SV.T` inside `Media.pk2`
(`LoadClientVersionInfo`: u32 plaintext length + the decimal text encrypted with
Blowfish key `SILKROAD`, padded to 8 bytes). The gateway compares that value
with `_ModuleVersion`, so a patch that only writes loose files leaves the client
at version 1 and every launch patches again. Publishing `SV.T` inside the patch
closes it:

- `_ModuleVersionFile` gains a packed record for module 9 version 2:
  `szFilename = SV.T`, `szPath = Media`, `nToBePacked = 1`, `nFileSize = 24`
  (the zlib payload), with the compressed blob at
  `download_files\9_22\media\sv.t`.
- The client side had to be able to write into an archive. `CPackerFM::MountRoot`
  now opens every mount read/write and only falls back to read-only, and the
  launcher releases its own `Media.pk2` container for the duration of a patch
  through `CClientNet::SetPatchContainerHook` (release on the patch reply,
  reopen when the queue drains or the transfer fails).
- `SplitMountAndInnerPath` then maps the record to `media.pk2` + `SV.T`, and
  `CPackerFM::ImportCompletedFile` appends the 12-byte blob. `Media.pk2` grows
  from 887,123,968 to 887,123,980 bytes and carries the updated entry
  (`SR_Client` version 2), so the next launcher start gets `0xA100 result=1`.

`launcher_selftest --make-svt <version> <path>` produces the blob with the same
`CBlowFish` schedule the decoder uses and asserts the round trip. Maintenance
rule: every time the module version is bumped, regenerate `SV.T`, re-compress it
into the `download_files\<module>_<version>` tree and add the packed record,
otherwise updated clients keep re-patching.

`verify_patch_transfer.py` now knows about packed records (`--packed
Media/SV.T`, excluded from the loose-file comparison) and asserts afterwards
that a second launch does not rewrite any destination; the packed record is
proven by that no-repatch check plus the archive growth.

`verify_pages.py` and `verify_article.py` now report a precondition instead of a
puzzling "pages not found" when the client is being patched: no page controls
plus a `TempPath` staging directory in the client root means the launcher is
mid-patch, and the scripts print `SKIP: client is mid-patch ...` with exit code
2. The failing state itself was observed twice today (a stale client at SV.T 1
against module version 2 leaves the launcher without its child pages); the skip
branch cannot be reproduced while the client is already updated, so it will be
exercised on the next version bump.

Unrelated observation from trying to force that state: raising `_ModuleVersion`
to 3 while `LastFullVersion_SR_Client` stayed at 1 produced no patch reply at
all, even with 56 file rows copied to version 3 - the gateway treated the client
(reporting 2) as up to date. Patch eligibility therefore also depends on
`LastFullVersion_SR_Client`, not only on the module version; that experiment was
reverted (module back to 2, the version-3 rows deleted, the SV.T payload
restored).

## Reference project checked: JellyBitz/SilkroadLauncher (C# / WPF)

Evaluated as a possible source for the missing launcher page assets. Result: it
cannot supply them, but it independently confirms three things this rebuild
guessed correctly.

**What it does not have.** The repository is a from-scratch WPF launcher with its
own asset namespace: `Client Resources/media/launcher_wpf/` holds 58 `.dat`
images plus `link_website.txt`, and `LauncherAssets` reads only
`launcher_wpf/...` paths from `Media.pk2`. There is no `Launcher/LauncherReview.dat`,
no `Launcher/*.dat`, and no binary release on GitHub, so the review/guide/movie
pages stay blocked - the layout, text and scroll behaviour cannot be recovered
from it. Its "guide" and "movie" buttons are decorative images that open
`www.google.com` and `www.youtube.com` (MainWindow.xaml), i.e. placeholders, not
the native in-launcher pages.

**What it confirms (independent reimplementation, same wire protocol):**

- Opcode table identical to ours: `0x6100`/`0xA100` patch, `0x6104`/`0xA104` web
  notice, `0x6004` file request, `0x6005` ready, `0x1001` chunk, `0xA004` file
  completed, `0x2001` identification, `0x5000`/`0x9000` handshake.
- `0xA100 result = 2` layout matches `OnMsgPatchInfo`: `u8 errorCode`, ASCII ip,
  `u16` port, `u32` target version, then per file `u8 1` + `u32 id`, ASCII name,
  ASCII path, `u32 size`, `u8 importToPk2`.
- `0x6004` request body is `u32 fileId` + `u32 offset`, and the reference also
  always sends `offset = 0` (`RequestFileDownload`). So no third-party launcher
  uses the resume path either; our unproven `seekOffset` branch is a fidelity
  feature, not a server requirement.
- The version file is written as a **root-level `SV.T` entry inside `Media.pk2`**
  with Blowfish key `SILKROAD` over the decimal text and a `u32` byte-length
  header. That is exactly the path our packed record produces
  (`szPath = Media`, `szFilename = SV.T`), which is why the loop closed. The
  reference pads the blob to 1024 bytes (`UpdateSilkroadVersion`) while the
  shipped file uses an 8-byte block; our 12-byte blob decodes fine because the
  reader honours the length header, so no padding change is needed.
- Packed import path joins `szPath` and `szFilename` the same way we do
  (`SplitMountAndInnerPath`): container = first path element + `.pk2`, inner path
  = the rest.

**One fidelity difference found.** The native launcher relaunches itself through
`Replacer.exe` when the user answers "Yes" at the gateway-select retry prompt:
`sub_437AB0` sets `this+1356 = 1` and copies `this+1388` into `this+1360`, and
`sub_4375F0` (shutdown) calls `sub_435380`, which builds
`<clientRoot>\Replacer.exe` and starts it with
`"%s %s %d %ld %s"` = `Silkroad.exe`, `GetModuleHandleA(0)`, the client version
and the client directory; a missing `Replacer.exe` raises `UILM_MSG_NOTEXITS_REPLACERFILE`,
a failed `CreateProcessA` raises `UILM_MSG_DETECTED_ABNORMAL_REPLACERFILE`. Our
`OnGatewaySelect` shows both messages but leaves the launcher running, so a retry
happens in-process instead of via a relaunch. Recorded in `.todo.md` as a
fidelity gap; the retry itself works.

## Phase 15: the launcher restart on the gateway-select prompt

`sub_437AB0` answers a dropped gateway session with two boxes: the connect
message (`UILM_MSG_SERVICE_GATEWAY_CONNECT`) and "Connection to the server has
ended. Launcher will be restarted" (`UILM_MSG_SERVICE_GATEWAY_SELECT`, no
placeholder, so the earlier `snprintf` with the error code was both wrong and
unnecessary). A yes answer stores the client version from `SV.T` (`this+1388` ->
`this+1360`), and `sub_4375F0` calls `sub_435380` on shutdown, which starts
`<clientRoot>\Replacer.exe` with `"%s %s %d %ld %s"`: the launcher file name,
`GetModuleHandleA(0)`, the client version and the client directory. A missing
helper raises `UILM_MSG_NOTEXITS_REPLACERFILE`; a failed `CreateProcessA` raises
`UILM_MSG_DETECTED_ABNORMAL_REPLACERFILE` with `GetLastError()`.

The rebuild now does the same (`Replacer.h/.cpp`, `CBSClientDlg::OnGatewaySelect`
and `OnDestroy`). Two details came out of making it provable:

- The notify that triggers the prompt (`0x13FB`) only fires when an *established*
  session drops. Killing the gateway before the launcher connects yields
  `0x13F1 wParam = 3` instead, i.e. the "server is undergoing inspection" box,
  so a live check has to connect first and only then drop the session.
- Message boxes created by this launcher expose their OK button with control id
  `2` (a yes/no box shows `Yes`=6, `No`=7). Posted `WM_COMMAND IDOK` is ignored,
  which is why the first automation attempts never dismissed a box; pressing the
  button itself (`BM_CLICK` on the labelled child) works.

The native helper is the actual self-updater, not a plain relauncher: its strings
mention `Replace.pk`, `Media.pk2 file is damaged. Can't save version.` and
`Failed to replace %s file`. Nothing in the patch pipeline produces `Replace.pk`,
so the rebuild only reproduces the restart leg; adding a self-update package is a
separate feature.

Proof: `launcher_selftest` builds the command line, exercises the missing-helper
branch, and starts this test binary standing in for the helper to compare the
received argv (`Silkroad.exe|324337664|15779|C:\Users\ImPro\Downloads\Client`).
`tools/re/verify_replacer.py` does the same through the real dialog: it waits for
a clean connect, kills the gateway, answers both prompts and confirms the launcher
exits and the helper starts with that argument list.

## The second 0x6004 dword is reserved, not a resume offset

The transfer request was documented as `u32 fileIndex` + `u32 seekOffset`, with
the resume branch left unproven because no run ever produced a partial file. The
source says there is nothing to prove:

- Native `sub_40CA6C` (transfer dispatch) builds the request from the queue node:
  `v9 = v6 + 2` points at the request struct, then two 4-byte writes follow -
  `sub_406610(msg, 4, v9)` and `sub_406610(msg, 4, v9 + 4)`. The second dword is
  read from the struct, never computed from a staged file.
- Nothing in `Silkroad.exe.c` assigns that field. Every `FileTransferRequest` is
  zero-initialised and only `fileIndex`, `destPath`, `expectedSize`, `flags` and
  `userEntry` are filled (`ClientProcess.cpp`, `OnMsgPatchInfo`), so the wire
  value is constant 0.
- The `0xA100` file record carries `id`, name, path, size and `importToPk2` - no
  offset - so a client could only invent one locally, and no implementation does.
- The independent C# launcher sends a literal 0 as well (`RequestFileDownload`:
  `WriteUInt32(file.ID); WriteUInt32(0);`).

Conclusion: the field is reserved. `seekOffset` stays in `FileTransferRequest` to
keep the record layout faithful, and the todo item about "exercising the resume
path" is closed as a non-feature rather than an untested branch.

## Phase 16: the mid-patch precondition as a tested predicate

Both UI verifiers carried the same inline guard (`no controls && TempPath exists`),
which meant the condition could only be exercised by catching a live patch. It now
lives in `tools/re/verify_support.py` (`mid_patch`, `skip_if_mid_patch`) and that
module runs a four-case truth table when executed directly:

```
ok: patching client, no pages -> True
ok: patching client, pages visible -> False
ok: clean client, no pages -> False
ok: clean client, pages visible -> False
```

`verify_pages.py` and `verify_article.py` import the predicate, so the live
patch-time behaviour and the proven condition cannot drift apart.

## Phase 17: the review page is dead code, not a missing feature

`sub_434330` only builds the third launcher page when
`Launcher\\LauncherReview.dat` exists inside a mounted archive, and the guard is
the flag at `this+1416`. The asset is not shipped: `verify_review_asset.py` probes
the entry through `IFileManager::Open` in all ten archives available here - the
live client (`Data`, `Map`, `Media`, `Music`, `Particles`) and the pristine
32-bit copy under `original 32x` - and every one reports `absent`.

That means the native review page could never open in any shipped client, so
there is no layout, text or scroll behaviour to recover: the branch is dead code.
The rebuild keeps the article page path (`sub_434AD0`) without the review guard,
and the omission is now documented at that call site. The verifier exits 0 while
the asset is absent and 1 if a future client carries it, which is the signal to
reconstruct the page for real.

## Phase 18: notification paths closed against the native handler set

The launcher's message map (`native_map/message_maps.json`, `.?AVCBSClientDlg@@`,
28 entries) carries exactly ten `0x13F0`-`0x13FB` handlers: `0x13F0`, `0x13F1`,
`0x13F4`-`0x13F9`, `0x13FA`, `0x13FB`. Codes `0x13F2`, `0x13F3` and `0x13FC`-`0x13FF`
are posted by the network library but handled elsewhere, so their absence from the
dialog is faithful rather than missing. Three real defects surfaced when the
handlers were compared statement by statement:

- `0x13F9` (`sub_437B30`) formats `UILM_MSG_FAILED_PATCH` with its **first**
  argument, i.e. the posted code (`sub_40BE30(0x13F9, this, 3u, 0)`). The rebuild
  used `lParam`, which is always 0, so every failure reported `[Error Code(0)]`.
- `sub_439AD0` reports a `divisioninfo.txt` failure with
  `UILM_MSG_FAILED_LOAD_CONNECT_IP` ("Failed to check connection IP."), not the
  generic client-information text; `sub_439E50` then adds
  `UILM_MSG_FAILED_LOAD_CLIENT` after `LoadServerConfig` fails. Both were missing
  or attached to the wrong branch.
- `sub_4351D0` reports a failed client start as `UILM_MSG_FAILED_EXECUTE_CLIENT`
  with `GetLastError()` (`%ld`). The rebuild printed a hardcoded English string
  and never captured the error code.

`verify_launcher_texts.py` now cross-checks the text table: every `UILM_MSG_*` key
the native launcher references must resolve in
`server_dep\\Silkroad\\TextData\\textuisystem.txt`, must be used by the rebuild, and
no key may be used that the native never references. Eighteen keys are reachable;
seventeen are wired. The eighteenth, `UILM_MSG_SILKROAD_STARTING_HOME`, lives in
`sub_4554C0`, which has no call site anywhere in the dump (only its declaration),
so nothing can display it.

The failure branch is exercised live by `verify_patch_failure.py`: it waits for the
patcher to open `TempPath`, freezes the download server mid-file (localhost is too
fast to catch by polling), kills it and asserts the launcher shows
`Failed to patch. Please try again. [Error Code(4)]` - code 4 is the
"session dropped during a patch" post - and then exits.

## Phase 19: the restart flow with the shipped helper

`verify_restart.py` runs the production path with no stub: connect, drop the
gateway, answer both prompts, and require a new `Silkroad.exe` process started by
the vendor `Replacer.exe`. That works, and it exposed something the stub could
not: **the helper rewrites `SV.T` on the way through**. `Media.pk2` grew from
887,124,016 to 887,128,064 bytes and the entry became a 1024-byte blob
(`[u32 8][encrypted text][padding]`), which is the same layout the C# reference
produces in `UpdateSilkroadVersion`. The version it writes matches the client, so
the relaunched launcher still gets `0xA100 result = 1` - proven by launching once
more and observing no staging at all.

Consequences recorded here:

- A relaunch is not archive-neutral. Do not add "Media.pk2 must not change" to
  any check; the meaningful invariant is "the relaunched client reports a version
  the gateway accepts".
- `Replace.pk` (`%s\\%s\\Replace.pk`, "Failed to replace %s file") belongs to the
  helper's replacement mode. Nothing in the patch pipeline produces that package,
  and the native launcher never promotes a patched `Silkroad.exe` out of
  `TempPath`, so the rebuild does not either. The launcher's job is the restart;
  packaging stays with the distribution.

## Phase 20: two open defects in the local verification rig

Both were found the hard way - by running the live verifiers until they failed - and both are
recorded here with the exact evidence so the next session starts from facts instead of guesses.

**1. The gateway answers errCode 4 ("not in service") for a version 5 client.**
`probe` + window enumeration shows a single box,
`The server is undergoing inspection or updates...`, at 0.5 s, which is
`UILM_MSG_GATEWAY_NOT_IN_SERVICE` posted by `OnMsgServerIdentify` with `notifyCode = 3`
(`ClientProcess.cpp:551`, `errCode == 4` -> 3). The gateway itself logs
`[GatewaySvr] Official IP Detected, Official IP Pass the 'In Service' Check` for the same
connection, so the rejection is an application-level check, not the IP gate.
The client reports version 5 (Media.pk2 SV.T after the Replacer rewrite and the last patch);
`LastFullVersion_SR_Client` was 4, which instead produces
`You have to install the full client.` (`notifyCode = 5`). Raising it to 5 removes that
complaint but the session still ends with errCode 4, with Gateway + DownloadServer, and with
GlobalManager + SR_ShardManager + SR_GameServer also running. Neither combination serves the
launcher, so no 0x13FB can fire and `verify_restart.py` / `verify_patch_failure.py` cannot
run until the server side is restored. `Server.cfg` is left at 5 (matching the client);
`Server.cfg.before_version5` holds the copy taken during the experiment.

**2. The patch payload decoder reads freed memory when a transfer is torn down.**
WER for `Silkroad_probe.exe` reports `0xc0000005` at RVA `0x38180` twice
(2026-11-29 23:16 and 23:18). A link map built with `/MAP` resolves that RVA to
`DecodeDeflateStream(BitReader&, uint8_t*, size_t, size_t&)` in
`third_party/zlib-1.1.4/zlib.c`, and the faulting instruction is the bounds-checked byte read
`movzx edx, byte ptr [rdi + rax]` - the position/size check passes, so the BitReader's `data`
pointer itself is stale. The only caller is `CUncompZlib::DecompressFile`
(`FileTransMgr.cpp:43`), invoked from `OnFileTransferEvent` status 1 when the download session
has already been destroyed. Until this is fixed the launcher can die with an access violation
after a failed patch instead of exiting cleanly; the user-visible box is still correct, which
is why the first `verify_patch_failure.py` run passed.

## Phase 21: what the regression pass covers today

Offline suite (all green): `ctest` 2/2 (`GFXFileManager_UnitTest`, `Launcher_UnitTest`),
`verify_launcher_texts.py` (18 native keys, 17 wired, 1 documented dead),
`verify_res.py` (65/65), `verify_pages.py`, `verify_dialogs.py` (70 anchors),
`verify_article.py`, `verify_article_wire.py`, `verify_docs.py`.
`verify_deploy.py` fails only because the local build has been relinked with `/MAP` since the
last deployment; it will pass after the next deploy.

## Phase 22: the relaunch helper was handed the gate port instead of the client version

The refusal that looked like a server-metadata gate was partly a launcher defect
that the version experiments kept masking. `sub_437AB0` copies field +1388 into
+1360 only when the gateway-select prompt is answered "yes". +1388 is the client
version parsed by `atol` out of `SV.T` and is the same value passed to the
`"SR_Client"` identify call. `sub_435380` formats `"%s %s %d %ld %s"` with
`this[340]` (+1360) in the `%ld` slot, and the shipped `Replacer.exe` writes that
number back into `SV.T`.

The rebuild stored `m_gatePort` in that slot. The helper therefore replaced the
version with 15779: `Media.pk2` held a 1024-byte `SV.T` entry decoding to
`15779` instead of a 12-byte entry holding a version number, and every later
start reported 15779 to the gateway.

The fix hands the version over: `m_restartVersion` is set from `m_clientVersion`
in `OnGatewaySelect`, `BuildReplacerCommand`/`LaunchReplacer` take
`uint32_t version` and print it with `%lu`, `launcher_selftest` checks the
command with version 5, and `verify_replacer.py` rejects any value outside
1..999 instead of accepting the whole 16-bit range.

Evidence:

- `launcher_selftest.exe` ->
  `replacer stub argv=Silkroad.exe|558497792|5|C:\Users\ImPro\AppData\Local\Temp\sro_replacer_selftest`
  (third field is the version).
- `verify_restart.py` PASS twice while the stack briefly served: both prompts
  shown, Replacer relaunched the launcher, `staged after the relaunch=0`,
  `Media.pk2` rewritten by the helper.
- `verify_patch_failure.py` PASS: `Failed to patch. Please try again.
  [Error Code(4)]`, launcher exits.
- `verify_pages.py`, `verify_article.py`, `verify_download.py`,
  `verify_replacer.py` all pass in the same window.

The earlier note that "the module table blocks everything" described the symptom,
not the cause: a client version that disagrees with `_ModuleVersion` /
`LastFullVersion_SR_Client` still yields errCode 4/5, but the launcher was also
corrupting `SV.T` on every relaunch, which made the values disagree by itself.

Server state after the revert (the database and `Server.cfg` were left alone
after that point, per the operator): `_ModuleVersion` nID 9 = version 1
(`nValid 0`), nID 307 = version 2 (`nValid 1`), `Server.cfg`
`LastFullVersion_SR_Client 5`, and `Media.pk2` `SV.T` back to a 12-byte entry
decoding to `1`. A full stack restart needs two to three minutes before the
service check passes; until then the gateway still answers errCode 4.

Live verifiers still need a serving gateway, so they cannot be re-run while the
three values disagree: `verify_restart.py`, `verify_patch_failure.py`,
`verify_patch_transfer.py --run`, `verify_replacer.py`, `verify_pages.py`,
`verify_article.py`, `verify_download.py`.

## Phase 23: patch payload decoding survives a torn transfer

The two access violations Windows Error Reporting recorded at RVA `0x38180`
(`DecodeDeflateStream`) came from a completion message that outlived its sink:
the buffer behind `IFile::GetBackingPointer()` is freed when the session closes
`CFileMem`, while the queued `0x6007` still hands the same object to the
decompressor. The bounds check inside the bit reader passes because the size
field outlives the pointer, so the first byte read faults.

Two changes close that window:

- `IFile::CopyBacking()` copies the received bytes while holding the file's own
  critical section, and `CUncompZlib::DecompressFile` now decodes that snapshot.
  The inflater never walks a pointer owned by another thread again.
- `CFileTransMgr::OnFileTransferEvent` rejects a completion whose sink is no
  longer the session's active file, so a dropped download server surfaces as a
  normal transfer failure (`0x13F9`, error code 4) instead of a decode of stale
  memory. A declared uncompressed size above 256 MB is rejected as corrupt data
  before `malloc` is asked for it.

`launcher_selftest.cpp` covers the new branches: a bare size header, a truncated
zlib stream, and an impossible `0xFFFFFFFF` size must all return an error, while
the valid packed fixture still expands byte-identically. The live repro also ran:
`verify_patch_failure.py` suspends `DownloadServer` mid-file and then kills it,
and the launcher now reports `Failed to patch. Please try again. [Error Code(4)]`
and exits instead of faulting. `ctest --preset x64-release` is green (2/2), and
the deployed launcher is
`F764E5962A6E9CA2A5C7BC110C897D4EBA860D246FB5AB4A124F6A735C0746B8`
(514048 bytes) with `GFXFileManager.dll` still at `E5943B31...` and
`silkcfg.dat` still at `B0D83206...`.

## Phase 24: PK2 launcher-entry editor

The editor writes only `SV.T`, `GATEPORT.TXT` and `DIVISIONINFO.TXT`. It opens
the archive through the shipped `GFXFileManager.dll` (interface 0x1007,
password 169841), so no pk2 format is re-implemented in Python.

- `SV.T` is a u32 plaintext length followed by the decimal version encrypted
  with Blowfish, key `SILKROAD`, in ECB mode.
- `GATEPORT.TXT` is the decimal gateway port, NUL padded to 8 bytes as shipped.
- `DIVISIONINFO.TXT` is one byte for the content id (`_ModuleVersion.nContentID`
  is 22 in this setup), one byte for the division count, then per division a
  u32-length + name + NUL, a channel count byte, and one u32-length + address +
  NUL per channel. `type.txt` selects the registry application name, not the
  content id; it still reads `Silkroad_TestIn` in the shipped archive.

The window has PK2 path, division list, address list, Content ID, Version and
Port, with Add/Del for both lists and Save/Reload/Cancel. Every save first
writes the three old entries to `<archive>.launcher_entries.json`, then writes
through a read/write container and reads the values back through a fresh
handle. `--restore` puts the backed-up bytes back.

`verify_pk2_editor.py` decodes the shipped entries, writes their exact bytes
into a throwaway container, rejects malformed blobs, and checks the window's
save/backup/restore path. `verify_pk2_real_copy.py` repeats save/restore on a
full-size `Media.pk2` copy: version 321 and a changed division list survive the
write, then all three entries return byte-for-byte to the shipped values. The
copy is deleted in a `finally` block, so the deployed archive was never
written; the proof needs about 850 MB of free disk space.

## Phase 25: live no-patch acceptance after restoring client version 2

The client was found at version 5 while the authoritative
`_ModuleVersion` valid row was version 2 and `Server.cfg`
`LastFullVersion_SR_Client` was 1. The PK2 editor set `SV.T` back to 2 without
touching the database, `Server.cfg`, `GFXFileManager.dll` or `silkcfg.dat`.
A backup (`Media.pk2.launcher_entries.json`) was left beside the archive.

The consolidated live sweep passed all ten commands: gateway anchors, pages,
headline/article page, download strip, stub replacer (argv version 2), shipped
`Replacer.exe` restart (helper rewrote `SV.T`, relaunch staged no patch),
deploy, docs, PK2 editor and the client-version proof. `Silkroad_probe.exe`
and `TempPath` were absent after the sweep. `plan.py verify` is 65/65 with no
unproven tasks; `.todo.md` has 14 done and 0 open items.

Patch-flow verifiers (`verify_patch_failure.py`, `verify_patch_transfer.py
--run`) still need a deliberate server/client version mismatch. Their earlier
passing evidence is kept, and the authoritative server files were left alone.

## Phase 22: the vendor Replacer helper, mapped for a C++20 x64 port

`Replacer.exe` is a 466,944-byte MFC 8.0 GUI helper (PE32 x86, base
`0x00400000`, 1,881 functions) with SHA-256
`B568F2058E8F317E96514FBFC58EE33618C9245B89C350065FF2961D3E52E9BF`. Its
application classes are `CReplacerDlg` (dialog 102, title `Silkroad Online
Updater`, progress control 1000) and `CAboutDlg` (dialog 100, string 101). The
MFC `CWinApp` field `m_lpCmdLine` (`CWinApp+0x48`) is handed to `sub_404680`
from the `WM_TIMER` handler `sub_405070`; `sub_402F70` sets the 100 ms timer.

The command line is `Silkroad.exe <moduleBase> <version> <clientDir>`. The
first space ends the relaunch name, the second ends `moduleBase`, the third ends
`version`, and the rest is the client directory. Both numeric fields go through
`atol`; `moduleBase` must be nonzero and the client directory nonempty.
`version` is passed to `sub_403980` as `unsigned __int16`, so the helper writes
the low 16 bits of the 32-bit launcher value.

`sub_403980` builds `<clientDir>\Media.pk2` and
`<clientDir>\GFXFileManager.dll`, loads the DLL with `LoadLibraryA`, calls
`GFXDllCreateObject(1, &fm, 0x1007)`, opens the archive with password `169841`
and flags `1` (read/write), then calls vtable slot 15 `Create("SV.T", 1024)`,
slot 19 `Write(handle, blob, 1024)`, and slot 17 `Close(handle)`. The blob is a
1024-byte zeroed buffer with `u32 cipherLength = GetOutputLength(textLength)`
at offset 0 and the Blowfish ciphertext at offset 4, keyed with the first 8
bytes of `SILKROADVERSION` (`SILKROAD`). For a one-digit version the header is
8 and the entry stays 1024 bytes.

The helper's replacement mode reads `<clientDir>\TempPath\Replace.pk` with a
`CFStream`. It skips two bytes, then loops while the last flag byte is not 3:
read `[u32 pathLen][path + NUL]`, read `[u32 fileLen][file + NUL]`, read the
next byte into the flag. The flag is the next record's marker, so a record
terminated by the `[3]` end marker is still applied: the native loop stages the
record after reading the marker and only then tests the loop condition. The
port's first parser broke on `3` before staging, which dropped the final file
of every package (and every file of a one-record package), leaving it in
`TempPath`. That was fixed and the parser tests now expect the final record. A
zero path length leaves the previous path string unchanged. File names equal to
`Replacer.exe` (case-insensitive) are skipped. Sources are
`<clientDir>\TempPath\<file>`, destinations are
`<clientDir>\<path>\<file>` (or the client root when the path is empty). The
launcher's own writer `sub_43F9A0` confirms the layout: it writes `[u8 1]`,
`[u8 2]`, then per record `[2][u32 strlen(path)][path+NUL][u32
strlen(file)][file+NUL]`, and finally `[u8 3]`. The NUL is only written when the
string is non-empty (`if (v14 >= 1) write(path, v14 + 1)`), and the reader
`sub_403910` likewise consumes just the u32 when the length is zero. An empty
path therefore stays a bare zero dword; the port's parser and the sandbox
verifier both use that rule (an earlier verifier draft always appended the NUL
and produced a package the native reader would reject).

The other half of the bug was on the launcher side. The port's 0x13F8 handler
advanced the gauges and closed the session, but native `sub_4388A0` begins by
loading `this+0x4f8` and calling `sub_43F9A0` (`0x4388A3` / `0x4388A9` in the
capstone read; Hex-Rays prints the write loop at `0x52294` without its caller,
so the tree map missed the dependency). `sub_43F9A0` walks the patch-file list
at `this+28`, skips entries with `packedFlag != 0` or a non-empty `dirPath`, and
writes `[1]`, one `[2][u32 pathLen=0][u32 fileLen][file + NUL]` per loose
root-level record, then `[3]`. With no `TempPath\Replace.pk` the helper has
nothing to open, so every root-level payload stays in `TempPath` even after the
parser fix. `launcher::WriteReplacePackage` mirrors the writer and
`CBSClientDlg::OnPatchComplete` calls it before `CDownloadWindow::Complete()`,
matching the native call order (`sub_4388A0` writes the manifest, then sets
`+0x54c`/`+0x550` and calls `sub_437C00`). `launcher_selftest` pins the
byte-exact mixed-list output and the `[1][3]` empty manifest;
`verify_replacer_port.py` additionally drives
`launcher_selftest --make-replace-pk` on a staged client tree and feeds those
bytes to the helper, so writer -> reader is proven end to end rather than only
against a hand-built fixture.

Replacement first deletes an existing destination; on failure it retries 20
times, each time calling `SetFileAttributesA(dest, FILE_ATTRIBUTE_ARCHIVE)`,
then `DeleteFileA`, then `Sleep(500)`. `MoveFileA` gets the same 20 x 500 ms
retry. The helper then deletes `<clientDir>\client.exe`, rewrites `SV.T`,
checks `<clientDir>\<first token>` exists, and starts it with `CreateProcessA`
before `PostQuitMessage(0)`. It serialises instances with the named mutex
`Silkroad Online Launcher`. The relaunch passes the launcher path with no
arguments.

The port lives under `Silkroad/Replacer/` and reuses the audited
`GFXFileManager_x64` boundary. The vendor MFC progress dialog becomes a small
Win32 window with the same title and progress semantics; all file formats,
retry counts, message texts and error-code paths stay native.
`verify_replacer_port.py` runs the built helper against a throwaway client tree
(a 16-byte SV.T seeded through `GFXDllCreateObject`, a four-record `Replace.pk`,
loose replacement files, `client.exe` and a relaunch stub) and checks the three
applied records, the final record before the `[3]` marker, the `Replacer.exe`
filter, `Replace.pk` and `client.exe` removal, the 1024-byte SV.T rewrite and the
relaunch command line.

Deployment and live restart (2026-11-30): the x64 helper replaced the client's
vendor binary. The original is kept as `Replacer.exe.vendor`
(`B568F2058E8F317E96514FBFC58EE33618C9245B89C350065FF2961D3E52E9BF`); the
installed helper is the build output
(`D3079FE28F5E982168AA531D7D28ADD6DE31753E13E2332E40A416FA0226B74B`), and
`GFXFileManager.dll` is still
`E5943B31543BA496D21B3093BFC838DCFB665AE5DCF82BAEFACA64AD6EE133DC`. The client
had drifted to SV.T version 5, which the serving gateway refused as an invalid
client before any restart prompt; restoring version 2 with the same port 15779,
content 22 and `DIV01` reproduced the Phase 21 known-good configuration (the
version-5 entries remain in `Media.pk2.launcher_entries.json` for `--restore`).
Against that gateway `verify_restart.py` passes with the deployed helper: both
retry prompts appear, the launcher exits, the helper starts a new launcher
process and `staged after the relaunch=0`, so the helper's SV.T rewrite keeps
the version the gateway accepts. `Media.pk2` moved from `B0CD6583128A5161` to
`B64624B522DB9CF9` because the helper re-created the 1024-byte SV.T entry, the
intended native behaviour.

Patch store alignment and final gate (2026-11-30): the DownloadServer serves the
compiled patch set from `<server>\download_files\9_22`, not from
`Patch_Internal_Comp\patch_upload_temp`. Its `media\sv.t` still carried the
version-5 blob as `[u32 12][zlib level 9]`, while `Patch_Internal\Media\SV.T`
was version 2; editing the source, the upload temp or restarting
SMC/GatewayServer/DownloadServer did not change the served bytes, and a control
test with both sources at version 3 still delivered 5. Rebuilding
`download_files\9_22\media\sv.t` from the version-2 source (`[u32 12][zlib(2)]`,
old blob kept as `media\sv.t.v5`) fixed it: a real 1→2
`verify_patch_transfer.py --run` stages/checks 55/55 payloads and the client
archive ends at version 2. `Server.cfg` now has `LastFullVersion_SR_Client = 2`
(previous file kept as `Server.cfg.before_lfv2_restore`,
`2CBDCD80C87D3AA4491F5330BB0FD669A7402384130359C29749C91C40F7F263`). Final
gates at that state: `verify_pages`, `verify_article`, `verify_download`,
`verify_replacer`, `verify_restart`, `verify_deploy` and `verify_docs` all pass;
`plan.py verify` is clean.


Replacer UI and resource parity (2026-11-30): the vendor helper turned out to be
a Korean MFC build whose update window is dialog 102. Its resource is an
extended `DLGTEMPLATEEX` of 126 bytes: style `0x900000C0` (popup, visible, modal
frame, `DS_SETFONT`), 206x26 units, no caption, no menu, 9 pt Gulim, and a
single `msctls_progress32` control ID 1000 at 16,9,176,9. `OnInitDialog`
(`sub_402F70`) sets the window text `Silkroad Online Updater`, sends
`WM_SETICON` big and small from `LoadIconA(hInstance, (LPCSTR)0x80)`, appends
`MF_SEPARATOR` plus command `0x10` labelled from string ID 101
(`Replacer 정보(&A)...`, block 7 index 5) and calls `SetTimer(hDlg, 0, 100)`.
`OnTimer` (`sub_405070`) acts only on timer ID 0: `KillTimer`, then
`sub_404680`, then `WM_CLOSE` when the result is 0.

Correcting an earlier note: the binary ships `RT_GROUP_ICON` 129 with six 32-bit
images (RT_ICON 1..6) and has no group 128. `LoadIconA(..., 0x80)` therefore
returns null, and the About dialog icon control (ordinal 128) is empty. The port
keeps that exact behaviour rather than inventing an icon.

`tools/re/extract_replacer_resources.py` rebuilds `Silkroad/Replacer/app/Replacer.res`
from `Replacer.exe.vendor`: dialogs 100 and 102, string block 7, icon images
1..6, group icon 129 and the 86-byte empty manifest, written as a raw
`RESOURCEHEADER` stream like `tools/re/make_res.py`. The generator re-reads its
own output and proves all 11 entries (138,508 payload bytes) match the vendor.
`tools/re/pe.py` now also parses PE32+ headers, x64 import thunks and resources
so `tools/re/verify_replacer_resources.py` can compare the linked x64 executable
against the vendor; it reports 11/11 identical. CMake runs `cvtres` on
`Replacer.res` and links the object, with `/MANIFEST:NO` because the manifest
slot is already in the .res (this removed the LNK4078 duplicate `.rsrc` warning).

`CReplacerUi` is now the native modeless dialog: `CreateDialogParamA(102)`,
`WM_INITDIALOG` performs the native title/icon/system-menu/timer sequence,
`WM_TIMER` for ID 0 kills the timer, runs the update and posts `WM_CLOSE`, the
About command opens dialog 100 with `DialogBoxParamA`, and errors keep the
native ownerless `MessageBoxA` plus `ShowWindow(SW_HIDE)`. `WinMain` just calls
`ui.Run(...)`. The run table shows the dialog as class `#32770` titled
`Silkroad Online Updater`, 367x45 px at 0,0, with child 1000 `msctls_progress32`,
and the argument-error box `Please execute launcher program.` owned by no window,
matching the vendor layout.

Gates after the change: `x64-release` build has zero warnings, `ctest` is 3/3,
`verify_replacer_port.py` passes (55-style sandbox pipeline, `SV.T` 42, relaunch
marker), `verify_replacer.py` PASS, `verify_restart.py` PASS with the deployed
helper (both prompts, `staged after the relaunch=0`), and
`verify_replacer_resources.py` is 11/11. The deployed
`C:\Users\ImPro\Downloads\Client\Replacer.exe` is
`2F06109108D9969E7626028ECB6A6DAD91FE4BA3CBA9783AA9B1953CA853D95E`; the vendor
backup is still `B568F2058E8F317E96514FBFC58EE33618C9245B89C350065FF2961D3E52E9BF`
and `GFXFileManager.dll` is unchanged.

Full-size pk2 save/restore proof (2026-11-30): `verify_pk2_real_copy.py` ran on
a copy of the live `Media.pk2` (887,143,576 bytes). The copy decoded exactly
like the source, `save_all` wrote version 321 with `DIVCOPY` and the original
port 15779 / content 22, then `restore_entries` returned all three entries to
the shipped bytes with version 2, port 15779, content 22 and `DIV01`. The
archive grew to 887,143,694 bytes because the pk2 `Create` path appends the new
entry bytes; the values are restored, not the file size. Cleanup removed the
copy and its JSON backup. Free space on C: was 1.04 GB before the run, enough
because the backup is a small JSON blob rather than a second archive.

Replace manifest writer and final deployment (2026-11-30): the rebuilt launcher
is `7E2A76932ADA9EC3B7FB479B5811FD9C67BA886EF4B5F3BEE27D2ADAFA37ED78`
(528,384 bytes) and the rebuilt helper is
`FFD7B602729ED7E015676460773D61EF4B3ADD11A8DAEA10A0480194B5AB1FA6`
(213,504 bytes); both are deployed to `C:\Users\ImPro\Downloads\Client`.
`GFXFileManager.dll` is still
`E5943B31543BA496D21B3093BFC838DCFB665AE5DCF82BAEFACA64AD6EE133DC` and the
vendor backup is still
`B568F2058E8F317E96514FBFC58EE33618C9245B89C350065FF2961D3E52E9BF`. Gates at
that state: zero-warning `x64-release` build, `ctest` 3/3, `verify_deploy`,
`verify_pages`, `verify_article`, `verify_download`, `verify_replacer_port`,
`verify_article_wire`, `verify_divisioninfo`, `verify_docs`, `verify_gateway`,
`verify_launcher_texts`, `verify_pk2_editor`, `verify_replacer_resources`,
`verify_res`, `verify_review_asset`, `verify_support` and `verify_dialogs` all
pass.

Article scrollbar, checkbox routing and the 0x13F8 handoff (2026-11-30): the
reported defects had four separate causes. `CBitmapCheckButton` answered
`WM_LBUTTONDOWN` but never reflected `BN_CLICKED`, so the owner never learned
about a toggle; the port now uses `ON_CONTROL_REFLECT(BN_CLICKED, ...)`, keeps
the native pairs 1/2 and 7/8 mutually exclusive, and never unchecks a button by
itself. `CConfigWindow` is a template child, so the OK button had to be
subclassed the way the native dialog subclasses template 1009; without that the
commit path never reached `IDOK`. The headline rows are `SS_NOTIFY` statics
(native `sub_433750` returns `HTCAPTION`, which is `2` in Win32, not the
`0xFFFFFFF1` value in the dump). The article page builds its scroll column from
spec 3/4/3004: `kIdArticleScroll = 1005` at `{313, 23, 18, 194}`
(`Dialogs.cpp`), created with `WS_CHILD` and hidden, and `SyncScrollBar()` shows
it only when the laid-out text height exceeds the view, with one line per
`new_scroll_down.dat` step.

The scrollbar proof ran against the live gateway with one `_Notice` body
temporarily lengthened. On article index 0 `GetDlgItem(1005)` was a visible
child at 18x194, and six `SB_LINEDOWN` posts changed the body bitmap; indexes
1–3 left the bar hidden. `_Notice` was restored with 0 mismatches, the gateway
restarted, and the temporary backup deleted. The geometry lives in
`Dialogs.cpp` as `kIdArticleScroll`/`kSpecArticleScroll`.

The patch handoff is the native `0x13F8` path, disassembled from
`original 32x\Silkroad.exe`:

```
004388a0  push esi
004388a1  mov  esi, ecx
004388a3  lea  ecx, [esi+0x4f8]      ; Replace.pk writer state
004388a9  call 0x43f9a0              ; writes TempPath\Replace.pk
004388ae  mov  eax, [esp+0xc]        ; lParam = target version
004388b2  mov  ecx, esi
004388b4  mov  dword ptr [esi+0x54c], 1
004388be  mov  dword ptr [esi+0x550], eax
004388c4  call 0x437c00
004388c9  xor  eax, eax
004388cc  ret  8

00437c00  mov  ecx, [0x4cd9f8]       ; client session object
00437c09  mov  eax, [ecx]
00437c0b  mov  edx, [eax+0x70]       ; GetConnectingFlag
00437c0e  call edx
00437c10  cmp  eax, 1
00437c13  jne  0x437c26              ; not connected -> tear down
00437c1b  mov  eax, [ecx]
00437c1d  mov  edx, [eax+0x20]       ; RequestCharacterList
00437c20  call edx
00437c22  cmp  al, 1
00437c24  je   0x437c3b              ; active session keeps the launcher
00437c26  call 0x4375f0              ; teardown
00437c35  jmp  [eax+4]               ; EndDialog / process exit

00437610  cmp  dword ptr [ebp+0x54c], 1
00437617  jne  0x43762a
0043761b  call 0x435380              ; LaunchReplacer
```

The port matches that order: `OnPatchComplete` writes the manifest first
(`WriteReplacePackage(m_clientRoot, *files)`, the `sub_43F9A0` equivalent),
stores `m_restartOnExit`/`m_restartVersion`, returns for an active session, and
otherwise calls `CloseLauncher()` (teardown plus `EndDialog(IDABORT)`), never
`CloseClient()` alone. `OnDestroy` starts `Replacer.exe` only after the launcher
mutex is released.

The rebuilt and deployed launcher is `E1E18EA2...BBE94A7` (528,384 bytes); the
helper is `FFD7B602...B1FA6` (213,504 bytes); `GFXFileManager.dll` is still
`E5943B31...33DC` and the vendor helper backup still `B568F205...E9BF`.

Live run (evidence `evidence/live-patch-20261130/report.json`, SHA-256
`6CC7D94D72D20043911CBD02EC7E0D49CD0DBD6A4FFF189634406222D609A502`): `SV.T`
2 → 1 at 0.50 s, `sro_client.exe` (11,489,280 bytes) staged in `TempPath` at
5.15 s, `Replace.pk` captured at 7.56 s, `SV.T` back to 2 at 8.66 s, relaunched
launcher pid 4132 at 9.03 s and an empty `TempPath` at 9.05 s.
`verify_patch_transfer.py --final` reports 55 patched files, 55 checked, 0
missing, 0 mismatch. The captured manifest is 26 bytes
(`5865BE09BCFAFA1DF553B58F73ECD32E35C7A3E0357ADDAF358B20321CAD86DE`), one record
`{'path': '', 'name': 'sro_client.exe'}`, matching the `[1][2][u32 0][u32 14]
"sro_client.exe\0"[3]` layout.

Between runs something outside the launcher deleted the freshly written loose
directories (`Music/`, `Particles/`, `Map/`, `Media/server_dep/`) and, twice,
the whole `%TEMP%\opencode` directory including the probe script; only ~26 MB
was free on C:. The launcher itself held `Data/` untouched through a 90 s run,
so the cleanup is external. The 20 missing files were restored from
`Patch_Internal` and the final 55/55 check passed; the anomaly report is kept
beside the passing one as `report-external-cleanup.json`, and the probe now
lives at `tools/re/probe_live_patch.py` so a temp wipe cannot remove it. The
client ends at `SV.T` version 2 with `Media.pk2` at 887,149,864 bytes
(`95830CE57D9696AB6886CE135CC4C4FF69996E7C18A01B8C0F9FB6BAF4850A00` after the
restart proof rewrote the packed version entry) and `sro_client.exe` at
`EBD1B731121A091B16AF166F7811ABF8FD36A34375334828E84F7350831215A2`.

## Phase 26: headline-row exit, START lifecycle, pk2 import, full Replacer listing (2026-12-01)

### Headline rows ended the dialog (root cause proven)
The four headline rows were created with control ids 0..3. MFC routes
`WM_COMMAND` from id 1/2 to `OnOK`/`OnCancel`, so clicking the two middle rows
ended the launcher: row 1 exited with code 0, row 2 with code 1 (captured in
the pre-fix probe runs). The fix gives every row an id from
`kHeadlineRowIdBase = 0xE900`, far above the dialog reserved range.
`tools/re/probe_article_click.py` clicks all four rows in a live launcher and
fails if any click ends the process; `evidence/article-click/report.json`
(SHA-256 `E236D4EC736F3CABFBD00ED069A4029075E88272B9EB4A60438C1B20D6738ABE`)
shows `exit_after: null` for rows 4/3/2/1. The repeated-middle-click sequence
(`build/probe_seq.py`) also keeps the launcher alive.

### START button lifecycle (native parity)
Native anchors: `sub_4346C0` creates the start button (`this+468`, spec 1005,
`start.dat`) hidden; `sub_437730` shows it only after the DirectX gate and
posts 0x13F1/1; `sub_4351D0` (OnStart) hides it again; the 0x13F1 case 2
(download init) keeps it hidden during a patch. The port now mirrors that:
hidden at creation, shown only by the 0x13F1 case-1 DirectX gate, hidden by
`OnStart` and left hidden while a patch runs. The live probe records
`start_during_patch` (start-button id 1000 visibility while payloads stage)
and `start_after_relaunch`; the passing run reports `False`/`True`.

### Native notification rule (sub_40BB50, Silkroad.exe.c:11850)
After the article list (0x13F4) the native client posts 0x13F1/2 with the
target version when the patch session is prepared (+345), otherwise 0x13F1/1
so the launcher runs the DirectX gate. The port mirrors this in
`OnMsgArticleList`, and the `locale == 2` gates in `OnMsgPatchInfo` were
removed - they were port artifacts, not native behaviour.

### DirectX gate
`sub_4331C0` asks the DxDiag COM provider; `sub_4338F0` parses the registry
`Version` string as its fallback. The port reads
`HKLM\SOFTWARE\Microsoft\DirectX` `Version` (WOW6432Node fallback) and accepts
9.0b or newer (`4.09.00.0902`+) or any 4.10+; this machine reports
`4.09.00.0904` (9.0c) and shows START.

### RequestShardList aborts a patch (Error Code(4))
`CClientNet::RequestShardList()` (0x004C93A0) queues internal 0x2F01, whose
handler `OnMsgCertStepA` destroys the gateway session and reconnects to the
agent. Calling it from the download-init path killed the patch mid-run with
`Failed to patch. Please try again. [Error Code(4)]`. The call is removed from
case 2; nothing in the patch flow may switch to the Agent server.

### pk2 import (user-directed extension over the vendor helper)
The vendor Replacer never imports into pk2: its decompilation shows only
`MoveFileA` replacements plus the SV.T writer `sub_403980`. The port now:
1. the launcher stages every non-packed payload under `TempPath\<relative
   path>` (nested paths included, separator fixed after the first live run
   produced `TempPath\Data\Dungeon<name>`) and writes each record's `szPath`
   into Replace.pk ("." normalized to empty);
2. the helper imports a record whose first path component matches an existing
   `<Component>.pk2` (Data/Media/Music/Particles/Map) through
   `GFXFileManager.dll` (mode 1, 0x1007, password `169841`) and moves the rest
   loose;
3. after the run the helper prunes the empty staging tree
   (`PruneStagingTree`), so `TempPath` ends empty like the native flow.
`sro_client.exe` stays loose and the packed `SV.T` entry is written into
`Media.pk2` as before. `Replacer.exe.vendor` decompile confirms the vendor
never does this; this is an intentional extension.

### Live proof (evidence/live-patch-20261201)
Final passing run: elapsed 4.01 s, `SV.T` 2 -> 1 -> 2, `Replace.pk` captured
at 2740 bytes (SHA-256 `CB4B2CF853E0AAF90D80F81890EDEEDB584F7182B8238FB6A712B
47C46AC8D6B`, 55 records with paths), helper pid seen, 55/55 targets `ok`,
`targets_bad=0`, `temp_left=[]`, `start_during_patch=False`,
`start_after_relaunch=True`, final `SV.T` 2. report.json SHA-256
`585BABD243E376AA8990FAEDC01E1AFE1A8B2A94FEF3B5877E3F483A3E2938EF`.
`verify_patch_transfer.py --final` reads archive entries: 55 checked, 0
missing, 0 mismatch; the loose `Data/Music/Particles/Map/Media\server_dep`
trees are gone and the client root holds only `original 32x`, `Setting`,
`TempPath`.

### Deployed hashes
Launcher `9216887EFDE3DD0CC962ACEC9CFC182FB4E8454BD46A28A3FAE2C4F02E0B27B7`
(544,768 bytes, the PNG alpha skin build), helper `D1ABE2D1FC530D315757005484F7B7EF386CE1D80372DC0FB521B4
FCC24C540C` (258,048 bytes); protected hashes unchanged: `GFXFileManager.dll`
`E5943B31...33DC`, `silkcfg.dat` `B0D83206...121D08`, `Replacer.exe.vendor`
`B568F205...E9BF`. The phase-31 clean rebuild again changed only the PE link
timestamp on the helper (4 bytes at the COFF `TimeDateStamp` and its debug
copy), so the previous `19A55889...` / `E1E5B7A4...` pair is superseded. The
earlier run quoted
above used `DB908971...` / `89FB5A4D...`; that pair is superseded too.

### Probe reliability lessons
Closing the launcher hands off to the helper which relaunches it, so the probe
settles until no Silkroad/Replacer process remains before touching
`Media.pk2`; an interrupted run leaves `SV.T` at 1 and the launcher holds
`Media.pk2` locked. Replace.pk is captured by a 2 ms watcher thread because
the helper deletes it within a few hundred milliseconds.

### Full vendor Replacer listing
`Replacer.full.c` (repo root, 1.54 MB, 53,877 lines) is a complete Hex-Rays
9.1 headless dump of `Replacer.exe.i64`: 1880 of 1881 functions in address
order. The only exception is `ExFilterRethrow` @ 0x428735, an assembly-only
MSVC CRT helper with no decompilable body. It complements the annotated
`Replacer.exe.c` (406 functions) used for the port.

### Main-window version line and patch plate (sub_4359B0)
`sub_437C70` caches the main-window background (variant from `byte_4BAF66`)
and blits `launcher\patch.dat` into the `this+1232` buffer; `sub_4359B0`
re-blits that cache on every paint, so the version line is formatted each
time. Font: `CreateFontA(11, 6, 0, 0, 400, 0, 0, 0, 1, 0, 0, 0, 2,
UIC_STT_FONTNAME)`; background mode 1 (transparent); text colour `0xFFFFFF`;
text `"ver %.3f"` from `(m_clientVersion + 1000) / 1000.0`, drawn right
aligned (format 2) into spec 2006 `{ 590, 49, 80, 12 }`.

The shipped `launcher\refresources.txt` comments that spec out
(`//{ 2006, 590, 49, 80, 12 }`), so stock native paints the text into an
empty rectangle and no version is visible. The port keeps the recorded
geometry, which matches the "client version displayed" requirement.

Patch state lives at `+1392`: the constructor sets 0; 0x13F1 case 2 sets 1
and invalidates; `sub_4344D0` (0x13F5) calls `sub_43E740`, sets 2 and
invalidates; 0x13F8 never resets it. State 2 blits the `patch.dat` plate at
spec 3003 `{ 526, 345, 168, 31 }`, which covers the START button region.
Port: `CBSClientDlg::m_patchState` / `m_patchOverlay` painted from
`OnEraseBkgnd`; `tools/re/verify_download.py` samples the client pixels,
reads `"ver 1.002"` as 141 background-differing pixels in spec 2006, and
matches spec 3003 exactly against a GDI-rendered `patch.dat` reference
(0 mismatched pixels at tolerance 12).

### Root-level pk2 import needed a directory pre-grow (frozen DLL)
`CreateContainer` in the shipped `GFXFileManager.dll` appends the overflow
directory block only when the archive grows past the header/root area.
`CPFileManager::Create()` takes the new file's data offset from the container
length *before* `InsertEntryInFolder()` appends that block. When the target
folder block is full, the appended block lands on the reserved offset and the
payload overwrites its first slot: a root-level import (`Media\TESTAT.txt`)
therefore gained one 88-byte non-ASCII entry (type 237, the payload's first byte)
next to the real entry in slot 1.

Rebuilding the DLL is off-limits, so `Pk2Import.cpp` works around it in the
caller: `CreatePk2File()` creates a zero-byte `__sro_grow__.tmp` and deletes it
before creating the real file. The throwaway create forces the chain block to be
appended, and the real entry lands in the next slot. `CreatePk2File` is used for
archive mounts only; the `WINDOWS_FILE_SYSTEM` path keeps the plain `Create`.

### Media.pk2 root directory layout
- header 256 bytes (`JoyMax File Manager!\n`, version `0x01000002`, encryption 1);
- root block at `256..2815` = 20 x 128-byte entries, chained through entry 19
  `nextChain` at `256 + 19*128 + 0x76`;
- entry fields: type `+0`, name `+1..+89`, position `+0x6a`, size `+0x72`,
  `nextChain` +0x76;
- every block is Blowfish ECB, key = `169841` XOR base key
  `03 F8 E4 44 88 99 3F 64 FE 35`; the header `verify` field is
  `Blowfish("Joymax Pak File\0")` under the same key, first 3 bytes checked.

The bogus entry sat in the chain block at `960837528` slot 0, with the valid
`TESTAT.txt` in slot 1. The shipped `delete` returns false for that name (the
type byte is 237, not `File`), so `tools/re/repair_media_root.py` decrypts the
block, drops slot 0, shifts slot 1 down, re-encrypts and writes it back. Both
blocks are backed up first (`Media.rootblock.bak` / `Media.chainblock.bak`).
After the repair the root has 21 clean entries (`.` ... `Type.txt`,
`TESTAT.txt`), `SV.T` is 2, and `TESTAT.txt` still matches its payload
(`341D10D6...5DBB81A`). The script is idempotent and reports "chain block
already clean" on a second run.

`ctypes` note: keep a single `Pk2` handle and retain its `_dll`/`_fn` thunks in a
module-level list. Constructing a second `Pk2` after the first one starts
garbage collection crashes with an access violation inside the DLL.

### Live patch UI capture (latest run)
60/60 targets `ok`, `targets_bad=0`, elapsed 7.32 s, `SV.T` 2 -> 1 -> 2,
`TempPath` empty, helper started and exited, launcher relaunched. The 20 ms
child-window poll saw the 700x43 patch strip at `(0, 376)` and the two gauge
controls 145/146, and captured `ui-0.bmp` at 3.4 s: `ver 1.001` top-right,
`Updating...` plate over START, both gauges at 0%. START (id 1000) is absent
while patching and visible after the relaunch.

`verify_download.py` converts those observations into pixel assertions: it lifts
the probe with `SetWindowPos(HWND_TOPMOST)`, captures the 700x419 client area
with `GetDC`+`BitBlt`+`GetDIBits`, identifies the random `bg_1/2/3.dat` variant
by grid matching, requires 141 background-differing pixels in spec 2006
(`ver` text), and compares spec 3003 against a `StretchBlt` reference of
`patch.dat` — 3026 mismatches before state 2, 0 after, tolerance 12.

### Headline-row hover and the launcher asset inventory
The rows respond to `WM_MOUSEMOVE` even though IDA never defined the handler as a
function: `native_map/message_maps.json` lists `0x200 -> 0x444B70`, `WM_SETCURSOR
(0x20) -> 0x444A20`, the selection notify `0xBD11 -> 0x444D00`, `WM_PAINT ->
0x444E80`, `0xBC19 -> 0x444A40`, `WM_ERASEBKGND -> 0x444E20` and `0x464 ->
0x444D40`; the small handlers sit inside `sub_444B40`'s claimed 176-byte range,
which is why the Hex-Rays dump missed them. `sub_444E80` checks `+210 == 2`
first: a selected row gets white text, the semibold font and
`update_select.dat`; otherwise `+211 == 1` blits `update_focus.dat` at (0,0)
with the normal font and RGB(255,236,180); every other row blits the background
slice at `+184/+188`. The focus plate is a solid 332x17 RGB(124,54,27) image and
`update_select.dat` is green RGB(92,143,26). The selected row never shows the
hover plate, so `verify_row_hover.py` deselects through a real `0x471` post when
a single article leaves row 0 selected.

`verify_row_hover.py` moves the hardware cursor onto a populated row, lifts the
probe with `SetWindowPos(HWND_TOPMOST)`, captures the child through
`GetDC`+`BitBlt`+`GetDIBits`, and finds 5443/5644 plate pixels (96.4%) with 201
caption pixels; moving away restores the pre-hover capture exactly (0 differing
pixels), and an unselected neighbour row shows 0 plate pixels. Evidence is in
`evidence/row-hover/` (`row-before/hover/after/neighbour.bmp`, `report.json`).

Asset inventory conclusions: `gauge_back.dat` (700x43 8bpp) is preloaded by
`sub_438DB0` but never painted — the native progress background is the black
`PatBlt` in `sub_4457D0`, so its absence from the paint path is correct.
`LauncherReview.dat` is absent from every archive, so the review page stays dead
code; `update_focus.dat` is the real hover plate and is now part of the asset
preload list.

### Byte-exact native matching lane (MSVC 8.0)
The shipped `Silkroad.exe` is a 32-bit MSVC image: linker version 8.0, image
base `0x400000`, `DllCharacteristics` 0. VS2005 SP1 is installed
(`14.00.50727.762`), so the matching loop runs locally without WSL.

`native_match/context.h` describes the native layout from the instructions that
touch it: `CWnd::m_hWnd` at +0x20, `CImgStaticWnd::m_hCursor` at +0xa4 and the
selected byte at +0xd2. The imports are declared `__declspec(dllimport)` in the
header, which keeps the translation unit free of SDK headers and still emits the
IAT call the launcher makes.

Three handlers compile to the shipped bytes with `/O2 /GS-`:

| Address | Message map | Size | Body |
| --- | --- | --- | --- |
| `0x444D40` | `0x464` | 29 | store the selected byte, `InvalidateRect(hwnd, 0, TRUE)`, return 0 |
| `0x444A20` | `WM_SETCURSOR` | 21 | `SetCursor(m_hCursor)`, return TRUE |
| `0x444A40` | `0xBC19` | 11 | `GetStockObject(NULL_BRUSH)` |

`verify_match_handlers.py` compiles `native_match/launcher_handlers.cpp`, parses
the COFF object and compares each function with the image at its VA. The four
bytes of a `call dword ptr [__imp_...]` are the only allowed difference: the
object leaves them zero with a DIR32 relocation, while the image holds the
resolved IAT slot (`0x4945c0` InvalidateRect, `0x494590` SetCursor, `0x4940a8`
GetStockObject). Any other mismatch, or a relocation of a different shape,
fails the check.

Toolchain trap: VS2005 `cl.exe` exits `0xC0000135` (DLL not found) unless
`...\Microsoft Visual Studio 8\Common7\IDE` is on `PATH`; `mspdb80.dll` lives
there, not in `VC\bin`. The verifier prepends that directory.

The Horus-Decompiler / decomp.anything workbench was not installed: `C:` had
0.29 GB free, the WSL 2 Debian image plus uv/Python and the app need roughly
3 GB, and the installer has no space check, so it would fail mid-way. With the
user's approval the lane continued on the bundled `horusrea` guides and the
installed VS2005 toolset.


### Call-target validation and the full small-handler set
The first verifier accepted only DIR32 IAT slots, which is why a handler whose
body called another launcher function could not be matched at all. The check now
validates REL32 fields too: it reads the displacement from the image, requires
the object field to be zero with a REL32 relocation, and compares the resolved
target with the recorded callee. Three handlers joined the set:

| Address | Message map | Size | Body |
| --- | --- | --- | --- |
| `0x444B60` | `0x1` | 8 | `CWnd::Default()` |
| `0x444D00` | `0xBD11` | 60 | `FromHandle(GetParent())`, `SendMessageA(0x471, m_state, 0)`, `InvalidateRect(..., 1)` |
| `0x444B70` | `0x200` | 124 | default, hover test with `PtInRect(&m_rc, x, y)`, `ReleaseCapture` / `SetCapture`, `RedrawWindow(..., 0x105)` |

Callees resolved from the image: `0x458BBE` `?Default@CWnd@@QAEJXZ`, `0x458C62`
`?FromHandle@CWnd@@SGPAU1@PAX@Z`. IAT slots: `0x494560` PtInRect, `0x494568`
ReleaseCapture, `0x494574` SetCapture, `0x494580` RedrawWindow, `0x4945A0`
GetParent, `0x4945D4` SendMessageA, `0x4945C0` InvalidateRect.

`0x444E20` (message `0x10`, 67 bytes) is now byte-exact. The parked 8-byte
argument-setup difference came from how the two `CDC` handles were fetched, not
from the register allocator: writing each `DeleteDC` on the object it belongs to,
in the vendor's order, reproduces the shipped `mov eax, [esi+0x58]` /
`mov edx, [esi+0x68]` setup, including the duplicated `m_dc1.DeleteDC()` the
vendor left in. The duplicate is kept on purpose; it is a no-op the second time.

`0x444E80` (`WM_PAINT`, 512+ bytes, SEH and `CPaintDC`) is a documented
semantic match only. Reconstructed in `mfc_handlers.cpp`, it is 787 bytes
against the native 772 with identical instruction flow and call targets
(`PatBlt`, `SetBkMode`, `GetWindowText`, `DrawText`, the four `BitBlt`s,
`SelectObject`) and a 15-byte scheduler delta around the `CDC`/`CString`
temporaries. It is deliberately outside the verifier rather than forced with
inline asm.

### CToolBarButton, the second launcher class

`CToolBarButton` (0xac bytes) repeats the pattern: seven small handlers, all
byte-exact under the same toolchain. The layout was recovered from the
instructions, not the headers: `m_state` +0x54 (byte), `m_rc` +0x58,
`m_pressed` +0x6c, `m_tracking` +0x70, `m_hCursor` +0x74, `m_hFont` +0xa0,
`m_hFont2` +0xa4, with a static size assertion in `mfc_context.h`.

| Address | Message | Size | Body |
| --- | --- | --- | --- |
| `0x454CF0` | `WM_SETCURSOR` | 18 | `SetCursor(m_hCursor)`, return TRUE |
| `0x454F00` | `0xBD11` | 17 | `g_toolBarManager->OnClick(m_state)` |
| `0x454F20` | `WM_MOUSEMOVE` | 71 | one `TrackMouseEvent(TME_LEAVE\|TME_HOVER)` per entry, then `Default()` |
| `0x454F70` | `WM_MOUSELEAVE` | 26 | clear `m_tracking`/`m_pressed`, `InvalidateRect(..., TRUE)` |
| `0x454F90` | `WM_MOUSEHOVER` | 26 | set `m_pressed`, `InvalidateRect(..., TRUE)` |
| `0x454FB0` | `WM_CLOSE` | 24 | `DeleteObject(m_hFont)`, `Default()` |
| `0x455220` | `WM_CREATE` | 39 | `Default()`, then `0x454FD0` and `0x454E70` |

`0x454FD0` (font/bitmap setup, 0x250 bytes) and `0x454E70` (background blit) are
outside the slice; only their call targets are validated. `0x4CB03C` is the
`g_toolBarManager` pointer, the first DIR32 global the verifier had to check
rather than an IAT slot.

The last mismatch was `WM_MOUSEMOVE`, and it was not a logic error. A braced
`TRACKMOUSEEVENT` initializer is emitted in declaration order (`cbSize`,
`dwFlags`, `hwndTrack`, `dwHoverTime`); the vendor fills `hwndTrack` before
`dwFlags`. Member assignment in the vendor's order produces the native store
sequence. Nine bytes of relocation aside, that store order was the entire delta.

### Download progress: per-chunk generation

The reported bug was real and the cause was architectural, not cosmetic. The
rebuild waited for `0x6902` before updating the gauges, and this server never
sends it: `OnMsgDownloadProgress` was dead code. Progress now comes from the
transfer itself. `CSockStream` reports cumulative bytes per `0x1001` chunk
through a `FileProgressObserver`; `ClientProcess` turns that into a 64-bit
percentage, dedupes on the whole percent and posts one `0x13F6` per change.

Both gauge rows follow the native handler (`sub_441060`): the lower gauge is the
current file, the upper gauge is the overall percentage unless the patch has a
single file, in which case it tracks that file. The caption is the native
`dirPath\fileName` and is only reassigned when the entry changes. `Reset()` sets
0/0 with an empty caption; `Complete()` sets both gauges to 100 itself, because
the native protocol posts `0x13F8` without a final `0x13F6`.

`verify_download.py` injects synthetic `0x13F6` frames and measures pixels; the
latest run exits 0 (reset 8/6, multi 283/350, no-dir 240, single 627).
`probe_progress.py` is the standalone diagnostic for the same frames.

### Web links and the 66-row spec audit

`sub_4554C0` writes the IE Start Page registry key and launches `IEXPLORE.EXE`.
Both rebuild sites (`OpenLink`, the patch-disable prompt) now hand the URL to
`ShellExecuteA(nullptr, "open", ...)`, so the system default browser opens it.
Spec 12, the toolbar banner that triggers that handler, is retired with it;
`verify_launcher_specs.py` fails if any launcher source still says `IEXPLORE`.

`launcher\refresources.txt` inside `Media.pk2` is the launcher's only geometry
table, and it is now a committed fixture (`tools/re/fixtures/refresources.txt`,
CP949). The verifier gives every one of the 66 live rows a disposition and a
mechanical check:

- **42 applied** — the source carries the fixture numbers. Row 1 compares only
  the size because the origin comes from the 0,0 dialog template. Row 4 is
  applied with a documented override: the native origin is `313,23`, but the
  extent comes from `scroll_back.dat` via `GetObjectA` in `sub_444600` (18x194),
  so the spec-4 height 226 is only the slot.
- **20 superseded** — the shipped image never calls `sub_448A00` for the row, so
  it cannot paint. The note names the replacement row (`1007` -> `1100`, `1012`
  -> `1109`, `2015` -> `2104`, ...).
- **3 inert** — resolved but never visible. `10` is created then hidden (five
  rows fit, no scroll); `1006` is resolved and discarded while `sub_44CD00`
  builds the article bar at id 1005; `2010` draws at y=256 inside a 121 px
  window.
- **1 retired** — `12`, the IE banner above.

Each inert and retired row carries a native anchor (`sub_452770`,
`sub_44D200`, `sub_452C50`, `sub_455900`) that the check re-reads, so a stale
disposition fails instead of silently drifting. A negative test (changing
`kSpecGaugePercent` from `6,6` to `6,7`) proved the gate catches drift.
`evidence/launcher-specs/report.json` is the generated report.

### Live state after the phase-31 sweep

The server still advertises three module-9 versions: `_ModuleVersion` rows 1,
2 and 3, `_ModuleVersionFile` 60 rows for version 2 and two for version 3
(`refresources.txt`, `reflinkurl.txt`), with `LastFullVersion_SR_Client` at 1.
Starting the launcher while the client reports version 2 therefore triggers the
version-3 patch: the two decoded payloads land in `Media.pk2`, the helper
rewrites `SV.T`, and the relaunched launcher reports 3. That is what happened
during the first gauge run; the affected files are byte-identical between the
two versions, so no content changed.

The client was put back to version 2 by writing `encode_svt(2)` padded to the
native 1024-byte entry through `tools/pk2/pk2io.py` (`reopen(True)`, `write`,
`Update`); `Launcher\refresources.txt` still reads 3626 bytes and
`Launcher\reflinkurl.txt` 306. All 62 version-2 transfer payloads were then
decoded from `download_files\9_22` in memory and matched the deployed client
byte for byte, including `media\sv.t` against the 12-byte prefix of the
1024-byte `SV.T` entry (`rows=63 checked=63 missing=0 mismatch=0 decoded=34.4MB
svt=2`; `media\sv.t.v5` is not a version-2 payload). The real
`verify_patch_transfer.py --final` was not re-run: the gateway advertises
version 3 and `Patch_Internal` holds only the two version-3 files, so a
controlled version-2 transfer needs the version-3 rows removed and the services
restarted. Disk space is no longer the limit (about 1.1 GB free).

One start of the launcher at client version 2 also exposed two side effects that
were repaired by hand. The transfer path deleted `sro_client.exe`: the helper
deletes a destination before it moves the staged source, so a missing or partial
source leaves the client file gone. It was restored from
`download_files\9_22\sro_client.exe`, decoded to 11,489,280 bytes. The same run
rewrote `silkcfg.dat` to `... 02 02 01 ...`; the protected 23-byte blob is
`03 00 00 00 01 00 00 00 00 05 00 00 00 04 00 00 02 02 00 01 00 02 01`
(sha256 `B0D83206...121D08`) and was restored. Do not start the launcher against
this server state until the version-3 rows are reconciled.

### Homepage button and the black patch strip (phase 31 follow-up)

The missing HOME button was a reconstruction bug, not a missing asset. Native
`sub_4346C0` hides only the START button (`this+468`), loads
`homepage_1/2/3.dat` into `this+820` and never hides HOME. The reconstructed
`ConfigureButtons()` added `spec.id == ID_LAUNCHER_HOME ? SW_HIDE : SW_SHOW`; it
now shows every configured button. The constructor `sub_439670` stores
`byte_4BAF66 = rand() % 3`, and `sub_4346C0` maps `0/1/else` to
`homepage_1/2/3.dat`; the reconstruction reuses the same random byte as the
scene background, so `bg_2.dat` pairs with `homepage_2.dat` exactly as native
does.

The black gauges had a concrete trigger. Patch start calls the container hook
(`CBSClientDlg::ConnectGateway` -> `m_files->CloseContainer()`), and
`CDownloadWindow` was created afterwards with direct `IFileManager` reads for
`bitmap_g.dat` and both `gauge.dat` copies. With Media.pk2 closed, those reads
fail and the strip paints its black fallback while the captions still render.
Native never reopens the pack: `sub_438DB0` preloads `bitmap_g.dat`,
`homepage_1/2/3.dat` and `gauge.dat`, and `sub_437030` serves every loader from
that path-keyed cache. `kLauncherAssets` now preloads those four names, and
`CDownloadWindow` resolves the strip plate and both gauges through
`CBSClientDlg::CachedAsset` before falling back to a direct read.

`verify_download.py` grew two gates for this: it finds control 1001, requires it
visible at `(540, 13, 148, 33)`, captures it and demands frame 0 of the
background-matched `homepage_N.dat` (0 mismatched pixels), and it statically
rejects direct `LoadAsset` calls for `bitmap_g.dat`/`gauge.dat` or a launcher
cache without those assets. The run used `bg_2.dat` / `homepage_2.dat` and still
reported the strip frames `8/6`, `283/350`, `240` and `627`.

Live proof (evidence/live-gauge-20261202): a real client start at version 1
fetched the served payloads and the strip was sampled every 6 ms. The helper
rewrote `SV.T` to 3 and the probe restored 2. Of 37 frames, the selected frame
at 0.958 s shows the overall gauge at `12%` with the black remainder on the
right, and the file gauge almost full for `Music\EasternEurope_Field.ogg`, with
both captions drawn (`strip.bmp` / `strip.png`, report.json). Both gauges paint
the `gauge.dat` gradient over the black cell, so the strip no longer falls back
to black. The first frames after the `#32770` strip window appears still show
the parent scene before the strip paints; an early capture read 497/483 from
that unpainted surface and was not a gauge measurement.



### Native pk2 editor (phase 32)

`tools/pk2/pk2_editor.py` stayed the reference; `Silkroad/Pk2Tool` is the same
editor in C++20: a static core (`sro_pk2tool_core`), `PK2ipinput.exe` and the
`pk2tool_selftest` unit test wired after `Silkroad/Replacer` in the top-level
CMake. The window is built from Win32 calls (no `.rc`) and the executable keeps
the console subsystem so `--dump` and `--restore` print directly.

Archive access goes through the shipped `GFXFileManager.dll` (interface
`0x1007`, password `169841`), loaded at run time instead of linked: beside the
archive first, then beside the executable. The post-build copy keeps the
interface next to `PK2ipinput.exe`, which is what the throwaway-archive
verifiers rely on. `CBlowFish` comes from `sro_launcher_clientnet`; the GFX
import library is not linked. One convention cost a build cycle:
`GFXDllCreateObject` returns **0** on success and sets the out pointer, so the
loader treats `!= 0 || !object` as failure.

The codecs are byte-for-byte ports of `pk2io.py`, with one deliberate
difference: `encode_svt` in Python emits only the 12 bytes it needs, while the
shipped `SV.T` entry is 1024 bytes and the client ships it zero padded, so the
C++ writer pads to `kSvtEntryBytes = 1024`. `GATEPORT.TXT` stays 8 bytes (digits,
NUL padded) and `DIVISIONINFO.TXT` is written at its exact length. The `SV.T`
header remains the decimal digit count, matching the live archive.

Save backs the previous bytes up to `<archive>.launcher_entries.json` in the
Python document (`archive` plus base64 `entries`, missing entries as `null`),
writes the three entries, then reads everything back through a fresh handle and
compares the values before reporting success. The backup reader accepts only the
three known entry names, so a backup written by the Python tool restores in
C++, and vice versa. Port 0, more than 255 divisions, and a division without an
address are rejected with the Python message text; the window keeps the same
prompts, ASCII limits, duplicate division check and confirmation text.

Evidence: `pk2tool_selftest` proves the golden vectors and the
create/save/backup/restore round-trip on a 4 KB container; `verify_pk2_gui.py`
reads the live window's status line, numeric fields, division and address lists;
`verify_pk2_editor.py` requires `PK2ipinput --dump` to equal the Python state and
`--restore` to consume a Python backup; `verify_pk2_real_copy.py` repeats the
proof on a full-size 1.08 GB copy and cleans it up. `--dump` on the shipped
`Media.pk2` reports version 2, port 15779, content 22 and `DIV01` at
`192.168.1.120`, identical to the Python output.

The executable is `PK2ipinput.exe` and is linked as `/SUBSYSTEM:WINDOWS` with
`/ENTRY:mainCRTStartup`, so double-clicking it opens only the editor window.
`main` still parses the command line: when a shell launched it there is no
console handle, so the process attaches to the parent console and reopens
`CONOUT$`; when a script passes a pipe, that handle is already valid and is used
as is. With neither (launched from Explorer with arguments) the report appears in
a message box instead of being lost. `verify_pk2_gui.py` reads the PE subsystem
field and requires 2, which is the mechanical proof that no console window is
created.

### Live client at version 3 (observed after the rename)

Between the phase-32 publish and this rename the live client changed outside this
session: `C:\Users\ImPro\Downloads\Client\Media.pk2` was rewritten at 21:10:36,
the other archives and `sro_client.exe` at 21:10:33-36, and a
`Media.pk2.launcher_entries.json` backup dated 21:10:28 sits beside it. The
archive now holds a 1024-byte `SV.T` decoding to version 3, port 15779, content
22 and `DIV01` at `192.168.1.120`; the backup holds the same 1024-byte v3 entry
as its pre-save state, so the padding came from the C++ writer or the patch
importer, not from the Python tool. Every editor and verifier command in this
session only read the archive (`--dump`, `verify_pk2_gui.py`,
`verify_pk2_editor.py`, and the real-copy proof works on its own copy), so the
change was not made here. T31.5 should be re-read against this state before any
further transfer is attempted.


### Launcher Studio M1 (phase 34)

`Silkroad/LauncherStudio` starts the C# side of the repo: a .NET 8 WPF skin
studio specified by `PRD.md`, with the project conventions in
`Silkroad/LauncherStudio/AGENTS.md` (zero external NuGet packages, hand-rolled
MVVM, `dotnet build Silkroad\LauncherStudio -c Release -warnaserror` as the
gate). M1 delivers the asset pipeline:

- `Models/BmpImage` decodes and encodes the launcher's `.dat` BMPs. The shipped
  payloads are 8bpp palettised or 24bpp, bottom-up, BI_RGB, and every one of
  them carries a 2-byte trailer behind the pixels that the launcher ignores but
  byte-exact round-trips must keep; the codec preserves it and emits a 2-byte
  zero trailer for synthesized images. Four golden vectors extracted from the
  shipped archive (`division_select`, `scroll_move`, `soundbox`, `window_close`)
  are embedded in `StudioSelftest/GoldenAssets.cs` and must decode/encode
  byte-exactly.
- `Models/FrameStrip.Slice` mirrors `CDIB::LoadFrameFromMemory` /
  `LoadVerticalFrameFromMemory`; `AssetTable` records the frame layout the C++
  launcher uses per asset (3-frame horizontal button strips, 3-frame vertical
  `new_scroll_down`, 2-frame `soundbox`, single images otherwise). Crop got the
  bottom-up memory order right on the second attempt: the source row for a
  bottom-up crop is `Height - y - height + row`, and the destination must use
  the crop's own stride.
- `Interop/GfxFileManager` loads the shipped DLL and calls the vtable slots
  with the object pointer as the explicit first argument - the C# delegate
  marshaling does not add `this`, and missing it corrupted memory (the Python
  ctypes lane passes the object explicitly for the same reason). Enumeration
  uses `SetDirectory("Launcher")` (slot 27) because the DLL glob is relative to
  the current container directory, then restores the root (slot 26).
- `LauncherStudio --check <archive>` prints the JSON inventory the verifiers
  parse: the shipped `Media.pk2` holds 61 `Launcher\*.dat` entries, 36 known to
  the studio and 25 extras (the `sf_language_*` set, `gauge_back.dat`,
  `com_mid_button_*`, `ok/left/right`, `config_box_02`, `scroll_back_02/03`)
  listed as not-editable.
- The WPF browser opens the archive read-only and shows thumbnail cards. One
  XAML lesson is now pinned: `Run.Text` and read-only source properties default
  to TwoWay bindings and kill the process with a fail-fast
  (0xC000013D/0xE0434352 in the event log); every one-way binding carries an
  explicit `Mode=OneWay`.

`tools/re/verify_launcher_studio.py` proves all of it: the zero-warning build,
the selftest, the inventory against pinned asset facts (sizes, dimensions, bpp,
frame layouts) and the browser window smoke test.


### Launcher Studio M2 editor (phase 35)

The editor slice lands on top of M1's pipeline:

- `Models/ImageConversion` converts any imported image to the asset's native
  strip size with three explicit fits - nearest-neighbor scale (pixel art stays
  crisp), center crop, and letterbox with black padding - and reports alpha
  loss because BMP assets have no alpha channel.
- `Imaging/ImageDecoder` bridges WIC to the Models layer: PNG/BMP/JPEG in,
  top-down BGRA out, with an explicit alpha-format table. `Imaging/AssetEditor`
  packs the converted pixels with the asset's own bpp and palette, so an 8bpp
  edit keeps the shipped 255-entry palette and the 2-byte trailer convention.
- `Models/StudioProject` saves `.lstudio.json` beside an adopted `<name>.assets`
  image folder; loading a project re-applies every recorded edit through the
  same pipeline.
- The window grew an editor pane: selection, large preview with frame
  navigation for strips, fit-mode combo (re-converts from the adopted source on
  change), replace/revert, and drag-and-drop onto the selected slot. Every
  read-only binding carries `Mode=OneWay` after the M1 fail-fast lesson.
- `LauncherStudio --selfcheck <archive>` proves the pipeline headlessly: a
  synthetic edit to `start.dat` (501x30, 8bpp, 255-entry palette, 3-frame
  strip) repacks to exactly 16196 bytes with the layout kept and frame 1
  slicing to 167x30.

Evidence: `evidence/launcher-studio-m2/editor.png` captures the browser and
editor pane on the shipped archive; `verify_launcher_studio.py` gained a
`--selfcheck` section.


### Launcher Studio M3 preview (phase 36)

The Preview pane renders the 700x419 launcher window from the current asset
set (edits included) as a pure function `LauncherRenderer.Render(assets,
variant, page, percent) -> BGRA`, painted in the launcher's own order:

- main page: `bg_N` plus the six button strips at the `ButtonRect` rects
  (frame 0), with the `homepage_N` variant paired to the background variant
  exactly like `byte_4BAF66` does natively;
- download page: same but START hidden (`sub_4351D0`), `bitmap_g.dat` over the
  spec-2 strip, two black gauge cells at spec 7/8 relative to the page with
  `gauge.dat` nearest-stretched to the filled percentage (`sub_445A00`), and
  `patch.dat` over the start button at spec 3003;
- division page: `bg_division_N` at spec 9, three rows borrowing the
  background slices (list x 3, y 50, stride 24, source step 21) and
  `division_select.dat` at (15,5).

Geometry comes from an embedded copy of `tools/re/fixtures/refresources.txt`
(`SpecTable`, including the native `274-22` row expression). Native captions
are text draws and stay out of the v1 render - the pane says so.

Proofs: the selftest render section paints synthetic assets and pins pixels
(background corner, button frames, gauge fill boundary at 50%, patch plate,
division rows). `LauncherStudio --render <archive> out.bmp [page] [variant]
[percent]` writes the mock as a BMP, and `verify_launcher_studio.py` compares
it pixel-against-archive: `bg_1` at (5,5), `homepage_1` frame 0 at the HOME
rect, `option` frame 0, `patch` over the start rect and the stretched `gauge`
sample inside the spec-7 cell. Evidence renders:
`evidence/launcher-studio-m3/{main,download,division}.bmp`.


### Launcher Studio M4 pack (phase 37)

`Models/Pk2Pack` is the write path, mirroring `PK2ipinput`'s discipline:

- Pack backs the pre-write bytes up to `<archive>.launcher_assets.json` (the
  same `archive` + base64 `entries` document shape, keyed by full entry path,
  missing entries as `null`), writes only edited entries through the shipped
  DLL, then reads every written entry back through a fresh handle and compares
  before reporting `verified`. A failed verify names the entry and points at
  the backup.
- Restore validates every backup key against the `Launcher\*.dat` allow-list
  *before* the archive is opened for writing, so a malformed backup cannot
  half-apply, and skips `null` entries like `PK2ipinput` does.
- Export writes the current bytes of every loaded asset as plain files.

One operational rule surfaced in testing: an open read-only container blocks
the writable open (the DLL holds the archive file without share-write), so the
studio packs from its in-memory catalog and the selftest closes its session
before packing - the same reason `PK2ipinput` opens, writes and closes.

`--packselfcheck` runs the whole loop headlessly on a throwaway archive: seed,
edit through `AssetEditor`, pack, second pack (which overwrites the backup
with the first edit), restore, and a byte-exact comparison against the backed-up
edit. The window grew Pack / Restore backup / Export folder buttons with
confirmation dialogs; `verify_launcher_studio.py` gained the packselfcheck
section.


### Launcher Studio M5 publish (phase 38)

`--apply <project> <archive>` closes the loop for headless use: it loads a
saved `.lstudio.json`, converts every recorded edit through `AssetEditor`, and
packs into the given archive with the backup/verify path; `--restore
<archive>` puts the backup back. Both print JSON reports. The read-only
catalog handle is closed before the writable open - the same share rule the
selftest hit in M4.

The full-size proof lives in `verify_launcher_studio.py` (`check_real_pack`,
skipped below 1.6 GB free): it copies the shipped 1.1 GB `Media.pk2`, writes a
gradient-BMP project for `start.dat`, runs `--apply` (report `verified`),
requires the packed entry to differ from the shipped bytes and the backup to
exist, then runs `--restore` and requires `Launcher\start.dat` to be
byte-identical to the shipped entry. The proof copy is always removed.

That completes the v1 milestones from `PRD.md`: M1 asset pipeline, M2 editor,
M3 pixel-true preview, M4 pack, M5 publish. Remaining known deviations, all
documented: captions are native text draws and not part of the preview render,
and the preview does not model per-division row data.


### Launcher Studio layout editor (phases 39-41)

The studio grew from a fixed-preview into an interactive layout editor:

- `Models/LayoutModel.cs`: `LayoutObject` (Id, Name, Asset with a `{v}`
  variant placeholder, rect, Kind Background/Button/Image/Gauge, Frames,
  Direction, Visible, optional source-rect crop) and `LayoutDocument`
  (canvas size + named Main/Download/Division pages). `Native()` builds the
  launcher's own arrangement from the ButtonRect rects and the spec rows.
- `Models/LauncherRender.cs` is now data-driven: objects paint in page order,
  backgrounds/images/buttons stretch their asset into the rect (identity when
  sizes match, which keeps the native template pixel-exact), gauges paint the
  black cell plus the percent fill, and source-rect crops reproduce the
  division-row background borrowing. The legacy `Render(assets, variant, page,
  percent)` API is a wrapper over the native template, so `--render` and the
  pixel verifier keep working unchanged except the patch-plate sample, which
  now accounts for the 167x30 -> 168x31 stretch.
- `Models/SpecDocument.cs`: reads and writes `refresources.txt` row files
  (`{ id, x, y, w, h },\t\t//name`), imports rows into pages by keyword rules
  over the row comments (download gauges offset by the Download Page row,
  division rows by the Division Select Window row), and exports back with the
  inverse offsets. This surfaced a real parser bug: the regex could not
  capture the native `274-22` width expression, so spec row 11 was silently
  dropped - the selftest round-trip now pins all 66 rows.
- Project schema v2: canvas size + pages of objects; v1 projects load with the
  native layout.
- UI: the Layout toggle swaps the browser for a zoomable canvas. Objects are
  selectable overlays with 8 drag handles (move by dragging, resize by
  handles), a property editor (name, asset, rect, kind, frames, visibility,
  source crop), an object list, 12 add-object templates plus "add selected
  asset", delete/reset, custom canvas W/H, and import/save spec buttons.
  App.xaml got a consistent dark ramp with real TextBox/ListBox styles.


### Layout editor interaction pass (undo/redo, cursors, aspect lock)

- Resize handles now carry directional cursors: SizeWE on the E/W edges,
  SizeNS on N/S, SizeNWSE on NW/SE and SizeNESW on NE/SW; the object body
  stays SizeAll for moving.
- Undo/redo lives in `Models/LayoutHistory` (selftest-covered): snapshot
  stack capped at 100, with gesture-scoped commits - a drag opens a pending
  snapshot on mouse-down and only commits it when a pixel actually moves, so
  plain clicks do not pollute the stack. Property-editor edits coalesce by
  `objectId:field` tag within 800 ms, so typing "145" in the X field is one
  undo entry. Ctrl+Z / Ctrl+Shift+Z / Ctrl+Y are window KeyBindings; undoing
  restores the page and re-selects the same object id when it still exists.
  Add, delete, reset, spec import and canvas-size changes all checkpoint.
- Corner (diagonal) resize now locks the aspect ratio the drag started with:
  the scale factor is the larger of the two axes' relative change, applied to
  the gesture-start rect, with the W/N handles compensating X/Y so the
  grabbed corner stays under the cursor. Edge handles stay free.


### Name cleanup (text audit)

The native fixture's typos leaked into the UI wherever spec rows or the
native template supplied object names. `SpecTable.CleanName` now fixes them
at parse time, so the object list, property editor, canvas labels and saved
spec files all show clean names while the fixture file itself stays
untouched: Hompage Button -> Home Button, DIvision Select List -> Division
Select List, MainDlgExit Button -> Exit Button, tool bar buttons -> Tool Bar
Buttons. The add-object template "Empty Image" is now just "Image", and the
import keyword rule for the home button matches the cleaned name. Pinned by
selftest checks on rows 1000, 11 and 1004.


### XAML text encoding fix

The button labels showed mojibake ("Open archiveâ€¦") because an earlier
PowerShell round-trip read the BOM-less UTF-8 XAML as ANSI and wrote the
ellipsis back as double-encoded bytes. MainWindow.xaml is now pure ASCII
("..." instead of the ellipsis glyph), rewritten as UTF-8 without BOM, and
verified through UI Automation on the running window: all button names read
back clean. Rule for the future: keep .xaml text ASCII-only.


### Gesture-scoped undo + article objects

Ctrl+Z during a drag used to revert a single mouse delta, not the movement,
because every property-setter call took a checkpoint while the pending gesture
snapshot also committed. BrowserViewModel now opens a gesture flag on mouse-down
and resize-start, suppresses BeginUndo while it is set, and closes it from the
object's MouseUp plus the thumbs' DragCompleted. One movement therefore commits
exactly one history entry, and a click that never moves drops its pending
snapshot. Undo/redo also ignore keys mid-gesture. Loading an archive or project
clears both stacks via LayoutHistory.Clear.

Two add-object templates now mirror the native article evidence:

- Article Viewer: bg_{v}.dat, 332x231 at (15,99), cropped to (15,99) - the page
  is its own slice of the launcher background (Dialogs.cpp SetBackground).
- Article Headline: update_focus.dat, 332x17 at (17,21) - the row hover plate
  over the four native headline rows (BSClientDlg.cpp kHeadline*).

SpecDocument now classifies the "article viewer" row as bg_{v}.dat and gives it
the self-crop on import, so imported refresources.txt files render the page and
the round-trip keeps the crop. Selftest pins both templates, the VM one-gesture
undo (drag + untouched click), and the imported article rows.


### Native launcher PNG alpha skins

`CDIB::LoadFromMemory` now dispatches on the PNG signature before the BMP
check. PNG payloads go through WIC (`CLSID_WICImagingFactory`) to
`GUID_WICPixelFormat32bppPBGRA` and are stored in a top-down 32bpp `BI_RGB`
DIB section; `m_hasAlpha` selects `AlphaBlend` with `AC_SRC_ALPHA` instead of
`StretchBlt`. COM is initialized lazily once per process and never
uninitialized. Opaque BMP behavior is untouched.

Frame strips and crops would lose alpha if sliced with `BitBlt`, so
`LoadFrameFromMemory`, `LoadVerticalFrameFromMemory` and `Crop` call
`ExtractRegion` for alpha images: tight top-down rows copied from the
premultiplied pixels. The embedded 4x2 fixture (opaque red, 50% green,
transparent blue, 25% white on row 0; blue, 50% red, white, transparent white
on row 1) pins the channel values, frame 1 slice, crop and an `AlphaBlend` over
opaque blue.

Resolution moved to `launcher::ReadAssetBytes` (`AssetBytes.h`) so the selftest
can drive it. Order: `<clientRoot>\Launcher\<stem>.png`, archived
`Launcher\<stem>.png`, then the native `Launcher\<name>`. The selftest seeds a
throwaway archive with both PNG and BMP entries, adds a loose file, and checks
all three steps plus the missing-name miss. `CBSClientDlg::ReadAssetBytes` and
`Dialogs.cpp::ReadAsset` delegate to it, so the cache, child pages and article
backgrounds share one policy.

Translucent skins exposed a repaint problem: a child window DC keeps the
control's previous frame, so `AlphaBlend` over it ghosted old text and plates.
`CImageBackdrop` (`LauncherControls.h`) stores the parent bitmap and origin;
`PaintBackdrop` clips the slice to the bitmap, fills the drawn area black and
blits the slice. Every alpha-capable child (start/toolbar buttons, config
checks and combos, OK button, article scrollbar, division rows) gets a backdrop,
and every parent surface composites over black first (`OnEraseBkgnd`,
`PaintPage`, division `PaintBackground`, headline rows). `CImgStaticWnd` paints
its row background before the hover/selection plate, and the selftest's
`CheckBackdropComposition` starts from a stale blue target and requires the
transparent pixel to read black, with half-alpha pixels blending.

Build: `cmake --build --preset x64-release` clean, `ctest --preset x64-release`
4/4. MSVC links `msimg32 ole32 windowscodecs` for the launcher UI.

## Phase 43: GFX port Tier 1

Evaluated the desktop `GFXFileManager` checkout at
`C:\Users\ImPro\Desktop\GFXFileManager` (single commit `b292a2c`, MIT, Win32
x86) against the x64 port before changing code. Verdict: the desktop repo is a
source of algorithms, not linkable code. Its `IFileManager` is a different
vtable (methods `Function_9`, `Function_12`, `GetDirectoryPosition`), its CP
mode mounts a multi-PK2 overlay, it has no DataSafe mode, and its entry struct
is `type + name[81] + access/create/modify times` in 128 bytes (`pk2/PK2.h`),
while the live client and our `PK2Format.hpp` use `type + name[89] +
create/modify times`. Copying the desktop structs would corrupt the live
archive. Our DLL still reads `divisioninfo.txt` (31 bytes) from the real
Media.pk2 through `test_gfx_fm`, so the shipped layout is the only authority.

Tier 1, accepted for this phase:

1. Whole-archive rebuild. Desktop `PK2Writer.cpp:1511 BuildFromFolder` splits
   into `BuildTree:201`, `RecalculateTreeTotals:107`,
   `ReserveDirectoryOffsets:295`, `WriteFilePayloads:316`,
   `WriteDirectoryEntries:393`. It reserves every directory block after the
   header, streams payloads, then writes and encrypts the directory blocks.
   Our tool can only edit three existing root entries and `AllocateBlock`
   appends a 2560-byte block every 20 entries, so Media.pk2 only grows. The
   rebuild gives compaction and deterministic layout. Port uses `SPackObj` and
   `CBlowFish`, not the desktop structs.
2. `CPFileManager::Create` ordering bug, found by comparison. `position` is
   captured at `CPFileManager.cpp:532` and `:543` before
   `InsertEntryInFolder:547`; when the chain is full, insert calls
   `AllocateBlock:401`, which appends at EOF (`:155-161`), and the first
   payload write overwrites the new directory block.
3. Folder-chain walks at `FindEntryInFolder:358`, `InsertEntryInFolder:380`,
   `FindFirstFile:907` and `IndexFolderRecursive:1164` follow `nextChain`
   without a visited set. A corrupt link loops forever under `m_mutex`.
4. Entry bounds. `Open:614-617` copies `position` and `size` from disk with no
   range check, and `Pk2Tool/app/Pk2Archive.cpp:151` does `out.assign(size)` on
   that 32-bit value. Desktop `PK2Reader::IsSafeOffset:115`,
   `ValidateEntry:192` and `ExtractToMemory:814` check the range first.

Tier 2, not scheduled: root `.`/`..` parity in `InsertEntryInFolder`, the
secondary-key fallback (`PK2Reader.cpp:321`), a configurable Blowfish key
(`PK2Writer.cpp:1446`), and the `PK2Tools_*` progress/error shape as design
reference.

Tier 3, rejected: desktop `PK2Entry`/`PK2EntryBlock`, the
`IFileManager`/`CPFileManager`/`CWFileManager`/`LoggingFileManager` classes,
`GFXInfo` (500-slot array, unchecked index), `PK2PayloadCrypto` (private
ChaCha20 with `GFXPK2PAYLOAD001` markers, unused by the live client), the
`EncryptedFiles.cpp`/`NonEncryptedFiles.cpp` allowlists (their init functions
have no call sites, so `PK2PayloadCrypto_ShouldDecrypt` always returns true),
the unchecked `GFXDllCreateObject`, and the message-box error path.

License is MIT (`Copyright (c) 2026 GFXFileManager contributors`); only
algorithms are adapted, with this note as attribution. Rebuild defaults to
writing `<archive>.rebuilt` so a bad run cannot destroy the source, and no
launcher run against the live server is part of this phase.

### Phase 43 implementation notes

The three fixes are in `CPFileManager.cpp`. `Create` now calls
`EnsureFolderHasFreeSlot` before capturing `GetContainerFileLength()`, so the
chain extension owns the last bytes and the payload no longer overwrites the new
directory block. `FolderChainWalk` rejects offsets below the header, offsets
past EOF and repeats; `FindEntryInFolder`, `InsertEntryInFolder`,
`EnsureFolderHasFreeSlot`, `FindFirstFile` and `IndexFolderRecursive` all use
it (the recursive index shares one visited set). `IsValidFileEntry` requires
`position >= sizeof(SPK2Header)` and `size <= fileLength - position`; `Open` and
`OpenByEntry` call it. `test_gfx_fm` fills 20 root entries, asserts the 21st
survives a reopen, patches slot 19 into a self-loop and finishes instead of
hanging, and patches a forged `0xFFFFFFFF` size to get `-1`. The pre-fix binary
reproduced both the corruption and the hang.

`Pk2Archive::List` walks folders depth-first and drops `.`/`..`;
`CopyTo` streams 256 KiB chunks so the rebuild never holds a whole payload in
memory. `Pk2Rebuild.cpp` mirrors the desktop layout: sort the tree
(folders first, case-insensitive), reserve `ceil((children + 2) / 20)` blocks
per directory in pre-order, stream payloads, then seek back and write the
encrypted directory blocks. Each block's slot 19 carries `nextChain` to the
following block, matching `InsertEntryInFolder`. Header and password are
verified against the source before anything is written; output goes to
`<output>.tmp` and is renamed only after a flush. Root entries carry `.` and
`..` like the desktop writer; the DLL accepts them, and `List` filters them.

A link-time trap surfaced here: `GFXFileManager_x64/src/CBlowFish.cpp` and the
launcher's `JMX_Library/clientframework/clientnet/BlowFish.cpp` both define a
class named `CBlowFish`, with different layouts (inline arrays versus heap
pointers) and identical member mangling. Compiling both into
`sro_pk2tool_core` COMDAT-folded them into one implementation and crashed
`pk2tool_selftest` with `0xC0000409` before its first test. The tool now uses
the launcher's `CBlowFish` and derives the PK2 key locally by XORing the
password into the 10-byte Joymax base key; the GFX source is not linked into
the tool. `TestRebuild` decrypts the rebuilt blocks through the shipped DLL, so
the two implementations are proven compatible.

`TestRebuild` seeds a 64 KiB payload, overwrites a second 64 KiB entry with one
byte to leave a hole, rebuilds, then asserts every payload reads back
byte-identical, the output is smaller than the source, the counts are 5 files
and 3 folders, rebuilding in place is rejected and does not touch the source,
and a second rebuild of the output keeps the same size. A throwaway CLI run
built the same shape through `ctypes` and `PK2ipinput --rebuild`: 141,583 bytes
became 76,047, the JSON report matched, `--out` without `--rebuild` exited 2,
and the rebuilt archive read back through the DLL. The default destination is
`<archive>.rebuilt`.

### Launcher Studio frame strip

The asset editor's `<` / `>` paging pair is gone. Selecting an asset now fills
a `ListBox` with one row per frame (`FrameTileViewModel`, a 72x40 thumbnail
plus `Frame N`); the list is capped at 180 px so it scrolls vertically when a
strip has more frames than fit, and picking a row drives the large preview
through `SelectedFrame`. `RebuildFrames` rebuilds the rows after a selection,
import or revert, so edits never leave stale thumbnails. The paging commands,
the `FrameIndex` setter and `MoveFrame` were removed with the buttons.
`StudioSelftest` pins the strip with the golden `soundbox.dat`: two rows, the
first row selected, picking the second changes the preview, and clearing the
selection empties both.

### Launcher Studio asset browser

The card grid used to run off the right edge because the `ListBox` sat inside
an outer `ScrollViewer`. The inner scroll viewer measured the `WrapPanel` at
infinite width, so `WrapPanel` never wrapped. The browser is now a plain
`Grid`: the `ListBox` owns the scroll (`HorizontalScrollBarVisibility=Disabled`,
`CanContentScroll=False`, pixel scrolling) and the panel wraps against the
real viewport. Cards are 190 px wide with a 102 px preview well, which lands
six across at 1280 px and four across when the 380 px editor pane is open.

The header is one row (mark, title, archive path, actions) and the footer is a
single status bar with Pack/Restore/Export on the right. The search box filters
`Assets` through an `ICollectionView` (`AssetsView`) over name and role; the
same row reports `N assets` or `N of M assets`, and an empty result shows
`No assets match this filter.` instead of a blank panel. Card thumbnails slice
frame 0 through `AssetEditor.FrameBytes`, so a multi-frame strip reads as its
first button rather than a squashed panorama; badges mark `EDITED`, `MISSING`
and `N frames`, and the metadata line carries `W × H` plus a short `KB`/`MB`
size.

Selecting a card opens the editor; clearing the selection (`×` or reselecting
nothing) collapses its column, and `EditorVisible` now requires a selection, so
the browser takes the full width again. `App.xaml` carries a dark
`ScrollBar` template and `Interop/WindowTheme.cs` sets DWM attribute 20 for the
dark title bar. `StudioSelftest` covers the filter: two seeded cards, `home`
narrows to one with `1 of 2 assets`, `zzz` reports the empty state, and
clearing restores both.

### Resizable studio side pane

The asset editor and layout editor share one side column. It is the third
column of the mode grid and its `Width` is two-way bound to
`BrowserViewModel.SidePaneWidth`; a `GridSplitter` sits in the gutter between
the canvas and the pane. Drag left to widen, right to narrow. The column floor
is 320 px and the cap 600 px, which keeps the 320 px canvas minimum intact at
the 980 px window minimum.

`SidePaneVisible` collapses the splitter and the column to zero when nothing is
selected and layout mode is off, and the stored width comes back when either
pane reopens. The setter only accepts pixel lengths, so an `Auto` or star pass
from the layout engine cannot corrupt the saved width. `StudioSelftest` covers
the closed, open and closed-again cycle plus the 320 px floor.


### Deployed launcher drift closed

The client copy of `Silkroad.exe` was still the pre-PNG build: deployed
`1797990C...786D72CE2` at 533,504 bytes against a built `9216887E...0B27B7` at
544,768 bytes, so `verify_deploy.py` failed on the launcher only. The README
also carried a third, older value (`B24BFD6B...38BE79D`) that no file matched.

`cmake --build --preset x64-release` rebuilt every target with no warnings,
`ctest --preset x64-release` stayed 4/4, the previous client binary was kept as
`Silkroad.exe.prev-1797990C`, and the new build was copied over
`C:\Users\ImPro\Downloads\Client\Silkroad.exe`. `verify_deploy.py` now reports
built == deployed at 544,768 bytes with the helper, vendor backup and
`GFXFileManager.dll` hashes unchanged; the README deployment table and status
line plus the findings hash block carry the new value. This closes the
deployment half of the 99% figure; only T31.5 (server-side patch metadata)
remains open.

### Phase 46: Client config editor

Two files sit beside `Silkroad.exe` and neither had a standalone tool.

`silkcfg.dat` is a 23-byte record. `sub_43B5C0` reads the `u32` format first,
then branches: format 1 re-reads 16 raw bytes into the struct (a second `u32`
that must also be 1, width, height, then `graphic`, `brightness`, `changed`,
`sound`), formats 2 and 3 read version/width/height plus five or seven tail
bytes. `+409` and `+410` keep their constructor defaults (`1`, `1`) unless the
format is 3. `sub_43B850` always writes all 23 bytes regardless of the format
value, so a format-1 save produces a format-3 image. The live client file is
`03 00 00 00 | 01 00 00 00 | 00 04 00 00 | 00 03 00 00 | 00 02 01 01 04 02 01`
(1024x768, graphic 0, brightness 2, sound on, language 4).

`SilkRoadGlobal.ini` is not text. The 404-byte live file splits as

| region | bytes | contents |
| --- | --- | --- |
| payload | 0..304 (305) | high-entropy blob, entropy 7.33 |
| embedded name | 305..323 (19) | `SilkRoadGlobal.ini` + NUL |
| trailer | 324..387 (64) | entropy 5.78, 4-byte-ish structure at the end |
| footer | 388..403 (16) | `u32 0x32812622`, `19`, `64`, `u32 0x32812621` |

The footer is self-describing, which the tool uses to locate every region. The
payload cipher is not recoverable from the shipped artifacts: `silkcfg.dat` is
the only config file the client binaries touch, `sro_client.exe` contains no
`.ini` or `SilkRoad` strings at all, and the vendor launcher's single
`WritePrivateProfileStringA` call site (`0x464D6A`, reached from `0x45DA09`)
writes its unrelated preview-pages setting. Blowfish with PK2-derived
`169841`-style keys, AES/RC4 with wordlist keys, zlib/bzip2/LZMA and a
SHA-512-comparison attempt all failed to produce anything structured. So the
tool exposes, renames and byte-swaps the container but never claims the payload
is decoded, and the README says so.

The first parser draft rejected the name region because the shipped file
terminates the name with a NUL, which would have classified the real client file
as `unknown`. The selftest caught it (`ini.nameLen == 19`); the parser now
accepts one trailing NUL, records `nameTerminated`, and keeps that exact style
on rebuild.

`--restore` is a one-step undo, matching `PK2ipinput`: each save replaces
`<file>.bak` with the bytes that were current at that moment. The verifier
originally asserted a whole-session undo and failed correctly; the test now
asserts the real contract.

One defect was found and fixed while writing the verifier: `--ini PATH` alone
did not count as a command, so the process fell through to the window and the
verifier hung for the full timeout. `--ini` is now a terminal command, every
verifier subprocess call is bounded, and `--ini` is rejected alongside
`--dump`/`--restore`/`--set`.

### Phase 47: adversarial audit of the launcher and Replacer scope

A read-only audit of committed HEAD (`Silkroad/Launcher` + `Silkroad/Replacer`)
found one verified High defect and one Medium coverage gap; both are fixed.

**High: the launcher ignored the Media.pk2 open result** (`BSClientApp.cpp`).
The native `LoadFileManager` checks the `OpenContainer` return and aborts with
the "Media.pk2 file is damaged" dialog; the port called it and returned true
regardless, so a corrupt or locked archive left the launcher running with an
empty container and no signal. Fixed: the port now aborts with the native
dialog on a zero (failure) return.

**Medium: the launcher's own silkcfg.dat codec had no test coverage.**
`ConfigModel.cpp` was linked into `launcher_selftest` but never called, so a
swapped field order or a dropped tail byte would have survived every gate (the
identical format is only covered by the separate ConfigTool module). Fixed:
`CheckLauncherConfig` asserts the save against a golden 23-byte image, loads it
back field for field, and decodes hand-built 20-byte format-1 and 21-byte
format-2 records, checking the five/seven-tail semantics and the
constructor-default fields the native readers never load. Mutation proof: an
off-by-one on the tail write (`tail.data() + 1`) fails the golden-image
assertion (exit 92) and was reverted.

**Documented, fidelity-matched risks accepted with the audit (no change).**
The non-atomic `CREATE_ALWAYS` silkcfg save (the vendor writes ten unchecked
`WriteFile`s the same way, `Silkroad.exe.c:49390-49410`); the unquoted
relaunch command line when the client directory contains spaces (vendor
format, `%s %s %d %ld %s`); the GATEPORT value truncation to `uint16_t`
(`*(_WORD*)(this+1386) = j__atol(...)` in the native); per-byte CP_ACP
conversion on non-BOM text tables; `CDownloadMgr::Start` as a success stub
while the real transfer leg lives in clientnet. The auditor's mojibake,
registry-index, reserved-message-band and resolution-parse claims were
refuted by reading (`ToAnsi` fold at `Dialogs.cpp:118`, bounds at
`Dialogs.cpp:589` and `BSClientDlg.cpp:896`, WM_APP-range ids, static table).

## Phase 48: the launch-frame picture was palette-averaged, not drawn (2026-12-07)

Picture mode painted rainbow noise where the image should be. The bytes were
fine: `resinfo\banner.dat` is byte-identical to `Launcher\bg_1.dat`, PIL decodes
it, and the same asset draws correctly as the dialog background.

The difference is scaling. `CDIB::DrawPart` calls `StretchBlt` without setting a
stretch mode, so it inherits `BLACKONWHITE` (mode 1, the DC default). That mode
averages the raw *palette indices* when it shrinks, so a 700x419 8-bit image
scaled to 332x198 mixed colours that share no relationship. The background
looked right only because it is blitted 1:1, which never enters the filter path.

Proof: replaying the real blit into a window DC reproduced the painted pixels
exactly (`mean_abs_diff = 0.00`) in `BLACKONWHITE`, `COLORONCOLOR` produced 255
colours and `HALFTONE` produced 37,324. After selecting `HALFTONE` for paletted
sources, the live window matches the source artwork at `mean_abs_diff = 4.24`
(down from 27.91), and no row or column differs by more than 25%.

Several plausible causes were falsified first: `CreateDIBSection` decoding,
missing `SelectPalette`/`RealizePalette`, and DIB-to-device blits in general.
Each renders correctly in isolation, which is why the bug needed the exact
`StretchBlt`-without-mode pairing to appear.

The fix is confined to `DrawPart`: it sets `HALFTONE`, resets the brush origin,
and restores the previous mode and origin so callers see no DC change. The guard
is `CheckPalettedScaling` in `launcher_selftest.cpp`, which halves a 1-px
black/white checkerboard and asserts a mid-grey mean. It fails on the old code
(`averaged 0.0`, exit 105) and passes now, so the regression cannot return
silently. Mode matrix on the final build: youtube `headlines=0 hosts=1`, picture
`headlines=0 hosts=0`, conflict/badurl/badpath/article `headlines=4`, all exits
`0x0`. Picture click proven against a local listener: a corner click sends
nothing, a picture click fetches `/news?launchframe=1`.


## Phase 49: the launch-frame config ships in the repo (2026-12-07)

`Media\resinfo\iflaunchframe.txt` now lives in the tree as a commented template
with both modes disabled, so a fresh checkout parses to article mode and the
launcher behaves exactly as before. Operators flip one flag instead of guessing
key names.

The launcher originally read this path only from `Media.pk2`, which made a repo
file inert. It now falls back to `<client>\Media\resinfo\iflaunchframe.txt` when
the archive has no such entry, so a server that does not repack the archive can
ship the file loose beside `Silkroad.exe`. Precedence is packed-then-loose: an
archive entry always wins, which keeps the server channel authoritative.

`ReadMediaFile` only touches disk for absolute paths, because a relative path
goes straight to `IFileManager`, which never consults the filesystem. The loose
branch therefore builds an absolute path from `m_clientRoot` before reading.

Proven live on a stage whose archive has no entry: loose youtube gives
`headlines=0 hosts=1`; with the archive entry written in as youtube and the
loose file flipped to picture the result stays youtube, so the archive wins;
with neither present the launcher returns to `headlines=4`. All three closed on
`0x0`. `verify_launchframe_config.py` guards the shipped file (UTF-8, article
default, every key present, a resinfo-relative picture path, and absent from the
live archive) and fails on a mutated default.
## Phase 50: P1 of the reference-launcher port (2026-12-07)

Six gaps from the Phase 3 comparison are ported. Each one is quoted with the
reference file:line it came from, and none of them copies a reference bug.

**G3 Escape swallow.** `PreTranslateDialogMessage` (DialogUtil.cpp:5) is the one
function behind `CBSClientDlg::PreTranslateMessage` and `CAgreement::`, so both
now swallow `WM_KEYDOWN`/`VK_ESCAPE` and forward everything else. The same guard
went onto `CConfigWindow`, `CArticleWindow`, `CDivisionWindow` and
`CImgScrollBar` (ImgScrollBar.cpp:102), because every one of those windows
either sits on top of the main dialog or owns focus inside the article page and
would otherwise pass Escape to the default `IDCANCEL` handling. The reference
only declares it on the two dialogs it owns directly; the four extra overrides
are deliberate, since the pages are child windows here rather than separate
dialogs.

**G4 Exit cancels the download.** `OnBnClickedExit` (BSClientDlg.cpp:874) calls
`PostCancelDownload` and lets `OnDownloadCanceled` (1137) finish the teardown.
The project has no `PostCancelDownload`; the equivalent internal abort request
is `0x2F02`, exposed as `CClientNet::RequestCharacterList` (ClientNet.cpp:216).
`OnExit` now queues that request while `m_patchState != 0` and the transfer is
live, sets `m_exitPending`, and returns. `OnClientShutdown` - the `0x13FA` ack
`OnMsgCertStepB` posts (ClientProcess.cpp:883) - ends the dialog when the flag
is set. Intentional difference: the reference tears the whole app down inside
the ack handler (`ReleaseAll` + `Shutdown` + a quit message); the project ends
the modal dialog and lets `CBSClientApp` unwind, which reaches the same state
without a second post-quit path.

**G5 Division guard.** `OnBnClickedDivision` (981) refuses to open the list once
the client was launched. `OnDivision` now returns early when a division is saved
and the start button is already hidden.

**G15 DirectX gate, link and ready mutex.** `CheckDirectX` (727) is the whole
gate: the version test, the yes/no box, `LINK_DIRECTX` = index 4 of
reflinkurl.txt, the "Ready" mutex, and the `ERROR_ALREADY_EXISTS` fatal. It
replaces the inline DirectX check that used to live in `OnClientNotify` case 1.
Intentional difference: the failure path calls `CloseLauncher()` instead of the
reference's `ReleaseAll` + `exit(0)`, and the mutex handle is kept in
`m_readyMutex` so it is closed in the destructor rather than leaked. LD-142's
`std::exit` is not reproduced.

**G1/G2 type.txt.** `LoadServiceType` (LauncherConfig.cpp:89) parses the
`Key = "Value"` lines, sets the language index and the service name, and runs in
`InitInstance` before any text is read. `LanguageColumn` (TextStringManager.cpp:38)
turns that index into the text column. `DivisionApplicationName` now prefers the
`GameType` service name and falls back to the division-info type byte, which is
what `GetJoymaxRegistryKey` (1180) keys on. `Country` is not parsed: its only
readers are the Taiwan agreement gate and the Korea review window, both P2.

**G16 content-id text path.** `LoadDivisionInfo` (409) reads the content byte,
loads `server_dep\<content>\TextData\textuisystem.txt`, and only then names the
divisions from `DIV01`.. keys. The project names its entries during
`CDivisionManager::Load`, so the content byte is peeked first
(`PeekDivisionContentType`) and the table is loaded before the parse. The table
path is keyed on the content byte (`ClientContentName`), not on the service
name, because the reference uses two different names here and conflating them
would break both.

The table parse follows the reference reader rather than the old three-column
split: rows whose flag column is not `1` are skipped, the key loses its leading
spaces and control bytes, the text of the chosen column is kept, quotes are
stripped by the `StripQuotes` rule (only a leading quote and a matching trailing
one), and a repeated key keeps its first text because the native map uses
`insert`. LD-140's unchecked open is not reproduced: `LoadLauncherTextStrings`
returns false and leaves the previously loaded table in place.

`CheckServiceIdentity` in `launcher_selftest` seeds a throwaway archive with a
UTF-16 `type.txt` and an eight-column `textuisystem.txt` and asserts the loaded
text, the flag gate, the first-wins rule, the quote rule and the short-row rule.
It failed with the wrong column count before the fixture was corrected, so the
check is falsifiable.

**Correction: the single-instance gate was missing, and it is not a P1 gap.**
The first manual checklist run caught this: two launchers opened side by side.
`OnInitDialog` created `"Silkroad Client"` and `"Silkroad Online Launcher"` but
never looked at `ERROR_ALREADY_EXISTS`, so the names existed and enforced
nothing. The Phase 3 comparison never listed the gate as a gap (it is not in
G1..G22), and the checklist item that asserted it worked was wrong. It is fixed
here as an addition, not as a port that was already accounted for:
`BSClientDlg.cpp:197-215` in the reference probes both names, closes the client
handle immediately, and ends the process on either hit; `OnInitDialog` now does
the same and reports `"Silkroad is already executed!!"` in a
`"Silkroad Online"` box. Two differences: the reference calls
`ReleaseAll` + `theApp.ExitInstance` + `exit(0)`, while this returns `FALSE`
from `OnInitDialog` after `CloseLauncher()`, which is safe that early because
`CClientNet::Shutdown` (ClientNet.cpp:137) no-ops until the engine starts and
every child-window pointer `CloseClient` touches is null-guarded. The client
mutex handle is kept in `m_clientMutex` only long enough to probe it and is
closed at once, matching the reference; the launcher mutex stays open for the
session. Verified by launching the deployed binary twice: the second process
showed the exact message and exited, the first stayed up.

## Phase 51: reference gap table, re-derived (2026-12-07)

The Phase 3 table from the earlier session was never written to disk and was lost
with the conversation. It is rebuilt here from both trees. Every row below was
read this session; nothing is carried over from memory.

Ground truth for this client (`Media.pk2`, read through the shipped
`GFXFileManager.dll`): `type.txt` holds `Language = "English"`,
`Country = "Vietnam"`, `GameType = "Silkroad_TestIn"`, and
`DIVISIONINFO.TXT` starts with content byte `22`. So `SERVICE_VIETNAM` is the
service here: every Korea, Taiwan and Global branch is unreachable code for this
client, which sets the priority of the service-specific rows.

**Confirmed gaps.**

1. *Gateway ID handed to `sro_client`.* Reference passes `m_byGatewayID`, the ID
   the network layer reports for the gateway that accepted
   (`BSClientDlg.cpp:688`), into the `CreateProcessA` command line
   (`BSClientDlg.cpp:920-921`). The project writes that value into
   `m_connectedChannel` (`BSClientDlg.cpp:1127`) and never reads it, then
   launches with a literal `255` (`BSClientDlg.cpp:1212-1214`). Real difference,
   and the only one here that affects this client.

2. *`Country` is not parsed.* Reference sets `g_nServiceType` from the `Country`
   line (`LauncherConfig.cpp:127`, table at `61-69`). Project `LoadServiceType`
   reads only `Language` and `GameType` (`Managers.cpp:188-221`) and takes
   `m_serviceType` from the division content byte instead
   (`BSClientDlg.cpp:1021`). Partial: the value exists but from a different
   source, so no `SERVICE_*` gate can ever be driven by `type.txt`.

3. *Taiwan agreement gate.* Reference runs `CAgreement` before the launcher when
   the service is Taiwan and aborts when not accepted
   (`BSClientApp.cpp:57-65`). The project has the whole dialog
   (`Dialogs.cpp:216-269`) and never constructs it. Dead code. Its asset
   `config\agreement.txt` is absent from `Media.pk2` (only `config\define.txt`
   and `config\option.txt` exist), matching reference `Agreement.cpp`'s own
   hard-coded path.

4. *Korea review window.* Reference `ShowReviewWindow` (`BSClientDlg.cpp:587-616`)
   with `TIMER_REVIEW_SHOW` / `TIMER_REVIEW_CLOSE` (`1151-1165`). Absent here,
   and already documented as unreachable: `Launcher\LauncherReview.dat` is not
   in any shipped archive (`BSClientDlg.cpp:690-693`, `verify_review_asset.py`).

5. *Korea tool bar.* Reference creates it only for Korea
   (`BSClientDlg.cpp:548-549`). Project declares `CToolBarManager`
   (`Managers.cpp:509-518`) and `CToolBarButton` (`LauncherControls.cpp:742-746`)
   but never instantiates either.

6. *Korea home-page dialog.* Reference branches to `CDlgSelectHomePage` for Korea
   (`BSClientDlg.cpp:886-891`). Project implements the dialog
   (`Dialogs.cpp:1172-1189`) and never constructs it; `OnHomePage` always opens
   `LINK_HOMEPAGE` (`BSClientDlg.cpp:409-411`).

7. *Global language combo.* Reference `CConfigWindow` calls `LoadLanguages()`
   for Global (`ConfigWindow.cpp:213-214`), builds a language combo
   (`390-399`) and saves the choice (`629-633`), reading
   `server_dep\<client>\TextData\manylanguage.txt`. Project declares
   `kIdLanguage`, `kSpecLanguageCombo`, `kSpecLabelLanguage`
   (`Dialogs.cpp:33`, `59`, `101`) and references each exactly once, at its own
   definition. `manylanguage.txt` is absent from `Media.pk2`.

8. *Snapshot thread.* Reference runs `SnapshotThreadProc` on `_beginthread` and
   reads modules through it (`BSClientApp.cpp:147-201`, started at `206`).
   Project creates the two events (`BSClientApp.cpp:56-57`) and never starts a
   thread, so the events are inert.

**Deliberate differences, kept as they are.**

9. *Anti-multi-client walk.* Reference kills through the snapshot thread and
   `FindModule` (`BSClientApp.cpp:204-253`); the project walks Toolhelp once in
   `DetectOtherClient` (`BSClientDlg.cpp:1176-1201`). Same observable outcome,
   no thread, no `TerminateThread`, no `PROCESS_ALL_ACCESS` requirement gap.

10. *Escape, exit-cancel, division guard, DirectX, `type.txt` text, content-id
    text table.* Ported in P1; see the section above.

Order proposed for the port: 2, then 1, then 3-7 as one service-gated batch,
then 8. Two is first because it is the shared input the rest read.

### Ported in P2 (2026-12-07)

User approved rows 2 then 1 only; rows 3-8 stay deferred.

**Row 2, `Country` parsed.** `launcher::LoadServiceType` now reads the third
`type.txt` key next to `Language` and `GameType`
(`Managers.cpp:233-243`), the reference's `COUNTRIES` table
(`LauncherConfig.cpp:61-69`) is `kCountries` (`Managers.cpp:192-199`), and the
result is exposed as
`ELauncherService` through `ServiceType()` / `ServiceTypeConfigured()`. The two
accessors exist because the reference starts `g_nServiceType` at zero (Korea) and
only overwrites it from the table (`LauncherConfig.cpp:11`), so an unparsed file
and a literal `Country = "Korea"` are indistinguishable upstream; the `...Named`
flag is the project's way to keep that apart without changing the numeric
contract. The value is not yet consumed by any `SERVICE_*` branch: rows 3-7 are
what would read it, and they are deferred. `CheckServiceIdentity` now seeds
`Country = "Vietnam"` and asserts the parsed value, which matters because Korea
is zero: a `"Korea"` fixture would pass with the parser removed.

**Row 1, gateway ID.** `LaunchClient` passed a literal `255` as the third
command-line field (`BSClientDlg.cpp:1212-1214`). The reference passes
`m_byGatewayID` (`BSClientDlg.cpp:920-921`), the ID the network layer reports for
the gateway that accepted, started at `0xFF` and reset to it on every attempt
(`681-688`). The project already received that value into `m_connectedChannel`
(`BSClientDlg.cpp:1125-1127`, written from `ClientNet.cpp:111-113` for each
candidate) but never read it. `LaunchClient` now sends
`m_connectedChannel`, and `ConnectGateway` resets it to `kNoDivision` before each
attempt so a failed reconnect cannot ship a stale gateway. `255` and
`kNoDivision` are the same value, so the no-gateway case is unchanged.

## Phase 53: reachable-path audit (2026-12-07)

User chose a systematic sweep of every reference path this client can actually
reach, instead of porting the service-gated rows. Rows 3-8 stay deferred; this
section records what the sweep found in the download and config layers.

### Download manager

The reference `CDownloadMgr` (`DownloadMgr.h:53-119`, `DownloadMgr.cpp`, 377
lines, 0x34 bytes) is a resume-and-stage manager. The project has no equivalent
class: its `CDownloadMgr` (`Managers.h:215`, `Managers.cpp:552-580`) is a
23-line stub whose `Start` sets `m_done = true` and returns `true` without
touching a file, and its only consumer is `CDownloadWindow::Begin`
(`Dialogs.cpp:849`). The real transfer lives in `CFileTransMgr` driven from
`ClientProcess.cpp:405-460`, and the manifest in `launcher::WriteReplacePackage`
(`Replacer.cpp:78`). So the reference's seven behaviours were mapped one by one.

| Reference behaviour | Where | Project | Verdict |
|---|---|---|---|
| Resume an interrupted download of the same version, `TempPath\DNINF.dat` | `DownloadMgr.cpp:138-147, 227-306` | Nothing. No `DNINF`, no read of any prior state; `StartTransfers` clears its queue and starts from `seekOffset = 0` (`FileTransMgr.cpp:216, 242`) | **Missing** |
| Reuse only the files whose on-disk time still matches, `IsReceivedFileTime` | `DownloadMgr.cpp:308-338` | `DownloadPatchFile::lastWriteTime` is declared (`ClientProcess.h:36`) and never written or read | **Missing** |
| Drop already-received entries from the patch list, `RemoveReceived` | `DownloadMgr.cpp:358-379` | The whole list is always re-requested (`ClientProcess.cpp:405`) | **Missing** |
| Free-space check before starting, `CheckDiskSpace` | `DownloadMgr.cpp:403-418` | No `GetDiskFreeSpaceEx` call exists anywhere in the project | **Missing** |
| Save the resume record on teardown, `SaveInfo` | `DownloadMgr.cpp:275-306` | Nothing | **Missing** |
| `TempPath\Replace.pk` manifest of non-packed files | `DownloadMgr.cpp:196-225` | `launcher::WriteReplacePackage` (`Replacer.cpp:78-116`) | Yes, byte-identical layout |
| Progress window, two gauges | `DownloadMgr.cpp:170-180` | `CDownloadWindow` (`Dialogs.cpp:841-960`) | Yes |

The manifest is right: record bytes 1/2/3, `u32` length + NUL-terminated strings,
packed files skipped, written at `0x13F8` before the launcher exits.

**What this costs in practice.** After an interrupted patch, a restart downloads
every file again from zero. The reference resumes. The `seekOffset` field the
transfer layer already sends on the wire (`FileTransMgr.cpp:242`) is always
zero, so the protocol can carry a resume but nothing computes one.

**Disk space is the sharper one.** The reference refuses to start with
`DOWNLOAD_START_NO_DISK` and shows `Download Manager Init Failed with
[ error_code = (3)]` (`BSClientDlg.cpp:1032-1038`). The project's `Begin`
returns 0 and the transfer begins; a client partition without room fails
mid-transfer with a file error instead. Since the project also has no resume,
that failure restarts from the first file.

Worth knowing before porting it: the reference's own check is wrong.
`BUG(LD-106)` at `DownloadMgr.cpp:401-402` -- `CheckDiskSpace` compares the free
space against `GetTotalSize`, which sums `m_mapFiles`, and those are the files
*already received* (`LoadInfo`/`AddReceivedFile`), not the ones still pending.
After a resume the reference can therefore approve a download that does not fit.
A straight port would inherit that. The check belongs against the remaining
patch list, which the project still has in `m_shared.patchFiles` at the point
`Begin` runs.

None of this is a 64-bit defect and none of it is service-gated: every client
that patches hits it. It is missing behaviour, not broken behaviour, which is
why nothing failed before.

### Config (`silkcfg.dat`)

None of this is a 64-bit defect and none of it is service-gated: every client
that patches hits it. It is missing behaviour, not broken behaviour, which is
why nothing failed before.

### Config (`silkcfg.dat`)

The codec matches the reference byte for byte. `sub_43B5C0`'s format-1 16-byte
re-read, the format-2 five-byte tail, the format-3 seven-byte tail and the
"always write all 23 bytes" save are all reproduced in `ConfigModel.cpp:37-104`,
and `CheckLauncherConfig` proves each with a golden image. Three differences
remain:

1. **Defaults differ from the reference constructor.**
   `CConfigWindow`'s constructor sets `m_byGraphic = 2` and `m_byGraphic2 = 2`
   (`ConfigWindow.cpp:166,170`); `SLauncherConfig` defaults both to `1`
   (`ConfigModel.h:16,26`). The live client file is
   `... 00 02 01 01 04 02 01`, i.e. graphic `0`, graphic2 `2` -- consistent with
   the reference's `2`, not with the project's `1`.

2. **The reference writes a default file; the project only marks the struct
   dirty.** `Init` (`ConfigWindow.cpp:227-236`) and `Refresh` (`239-256`) both
   call `Save()` after a failed `Load()`, then refresh the controls from what was
   written. `CConfigWindow::OnInitDialog` sets `m_config.changed = 1` and stops
   (`Dialogs.cpp:285-287`); `Reload` does the same (`556-559`). No defaults file
   is produced until the user presses OK, so the client reads whatever it had
   before -- or nothing -- on a first run.

3. **`Refresh` resets the working values before loading; `Reload` does not.**
   `ConfigWindow.cpp:241-250` re-seeds every field. `Dialogs.cpp:556-559` loads
   over the previous object, so a corrupt file leaves the previous values behind
   instead of the documented defaults. This is the same defect as (2) seen from
   the other side.

Default mismatch (1) is the only one that changes a file the client reads, and it
only bites when `SaveLauncherConfig` runs after a failed load -- which today it
does not, because of (2). Fixing (2) without (1) would ship the wrong defaults.

### Not defects

* `WriteReplacePackage` -- **verified byte-identical**, not just similar. The
  reference's `WriteInfoString` (`DownloadMgr.cpp:19-25`) writes a `u32` length
  then `length + 1` bytes and nothing when the length is zero;
  `Replacer.cpp:101-111` does exactly that, including the zero case. The
  `packedFlag != 0` filter matches `FinishDownload` (`DownloadMgr.cpp:213`).
  The header comment in `Replacer.h:46-49` narrows the description to
  empty-`dirPath` files, but the code filters on `packedFlag` alone, same as the
  reference, and `CheckReplacePackage` locks the byte image
  (`launcher_selftest.cpp:852-858`, including the `"."`-to-empty path mapping).
* `CreateControls` control IDs -- the reference's `ID_SOUND_ON = 1`,
  `ID_SOUND_OFF = 2`, `ID_RESOLUTION = 3`, `ID_BRIGHT = 5`, `ID_LANGUAGE = 6`,
  `ID_MODE1 = 7`, `ID_MODE2 = 8`, `ID_GRAPHIC = 9`, `ID_GRAPHIC2 = 10`
  (`ConfigWindow.cpp:51-62`) map to the project's `kIdSoundOn` ... `kIdGraphic1`
  (`Dialogs.cpp:29-37`). Note the reference numbers buttons 7/8 as *mode* and
  combo 9 as graphic-1, which is the reverse of the project's naming; the saved
  bytes are what matter and they land in `graphic`/`graphic2`/`graphic1Check`,
  so the behaviour is equivalent. Worth knowing before touching either.
* The resolution table matches entry for entry (`ConfigWindow.cpp:79-92` vs
  `Dialogs.cpp:111-115`), including the two-space `800  * 600`.

### Correction to the P2 row 1 write-up

Phase 52 said the project's `m_connectedChannel` was "the exact analogue" of the
reference's `m_byGatewayID`. The plumbing is, the value is not, and the difference
is worth recording before someone relies on it.

The reference numbers gateways by their position in the division's gateway list:
`gateway.byID = byGateway` for `byGateway = 0 .. vecGateways.size() - 1`
(`BSClientDlg.cpp:446-451`), and `BuildGatewayMap` copies that `byID` into the map
value (`661-673`). `CClientNet::Start` reports the `byID` of whichever gateway
accepted, so the third command-line field is "which gateway in this division".

The project has no gateway list. `SDivisionEntry` holds two fixed address strings,
`innerIp` and `outerIp` (`Managers.h:157-166`), and `BuildGatewayCandidates`
numbers them by channel: `division.locale = channel`, 0 for inner and 1 for outer
(`Managers.cpp:560-575`). So the project's third field means "inner or outer",
not "which gateway".

For this client the two agree: the shipped `DIVISIONINFO.TXT` is
`16 01 05 00 00 00 44 49 56 30 31 00 01 0D 00 00 00 31 39 32 2E 31 36 38 2E 31 2E 31 32 30 00`
-- content byte `0x16` (22), one division, one gateway (`192.168.1.120`). One
gateway means `byID` is 0 and the only candidate's channel is 0, so `sro_client`
receives the same `0` either way. The port is correct for the deployed content.

It diverges in two ways a different `DIVISIONINFO.TXT` would expose:

* **More than two gateways per division.** The reference connects to all of them;
  the parser reads channels 2 and up and throws the address away
  (`Managers.cpp:527-531`), so those gateways are never tried.
* **A division whose channels are not inner/outer pairs.** The numbering follows
  the file order in the reference and the hard-coded two-slot shape here.

Neither is reachable with the shipped file, which is why nothing failed. The
`CheckGatewayCandidates` selftest (`launcher_selftest.cpp:39-72`) asserts the
channel numbering, so it locks in the current semantics rather than the
reference's.

### Reachable areas checked and clean

* Owner-drawn controls: every reference widget has a project class with the same
  role -- `CProgress`, `CImgScrollBar`, `CImgComboBox`, `CImgStaticWnd`,
  `CBitmapCheckButton`, `CDivisionInfoButton`, `CDlgHoverButton`,
  `CToolBarButton` (`LauncherControls.h:27-312`).
* Notices (`CLIENT_WM_NOTICES` = `0x13F4`): the project routes it to
  `OnArticleList` (`BSClientDlg.cpp:694`) and renders through the launch frame
  instead of the reference's tabbed `CArticleManager`. Intentional redesign, not
  a gap -- the `ELaunchFrameMode::Article` branch is the equivalent path.
* Division ping: reference picks one random gateway per division and pings
  `DIVISION_PING_PORT` (`DivisionWindow.cpp:69-85`); the project keeps a
  per-entry `ping` and updates rows from `0xBD0`
  (`Dialogs.cpp:639-641, 772-782`). Equivalent for the one-gateway file.

## Phase 54: config defaults, disk-space gate, download resume (2026-12-08)

The three gaps Phase 53 left open are closed. Each row below is either ported as
the reference does it or deliberately different with the reason next to it.

### Config defaults (`silkcfg.dat`)

| Reference behaviour | Project | Verdict |
|---|---|---|
| Constructor starts `m_byGraphic`/`m_byGraphic2` at 2 (`ConfigWindow.cpp:166,170`) | `SLauncherConfig` defaults both to 2 (`ConfigModel.h:16,26`) | Yes |
| `Init`/`Refresh` write the defaults after a failed `Load` (`227-236`, `239-256`) | `OnInitDialog` saves after a failed load; `Reload` re-seeds `m_config = SLauncherConfig{}` before reading, then saves | Yes |
| Format-2 tail carries the defaults (`graphic2 = 2`) | Tail is `{2,2,0,1,0,2,1}` (`ConfigModel.cpp:66`) | Yes |

The live file agrees: 23 bytes, `... 00 02 01 01 04 02 01`, graphic2 `2`.
`CheckLauncherConfig` locks the defaults and the re-seed; reverting
`graphic{2}` to `{1}` fails with "SLauncherConfig defaults do not match the
reference constructor".

### Disk-space gate

`CDownloadWindow::Begin` is the project's analogue of `CDownloadMgr::Start`, so
the check sits there — before the download server is contacted, which is what
makes the failure reach `OnPatchResult` case 2 and print
`Download Manager Init Failed with [ error_code = (3)]` rather than the mid-transfer
error path.

| Reference behaviour | Project | Verdict |
|---|---|---|
| Refuse to start with `DOWNLOAD_START_NO_DISK` (3) when the volume is too small | `launcher::kDownloadStartNoDisk`, compare before `m_download.Start` | Yes |
| Sum the files already received and compare that against free space (`CheckDiskSpace`, `403-418`) | Sum the files still pending | **Intentional difference** — the reference sums `m_mapFiles`, which `RemoveReceived` has just pruned, so `BUG(LD-106)` lets a resumed download pass a check it cannot satisfy. Summing the pending list is the check the reference intended. |
| A failed `GetDiskFreeSpaceExA` counts as no space | `QueryFreeBytes` returns false, caller treats it as insufficient | Yes |

`CheckDiskSpace` covers the empty list, the exact-fit boundary, one byte short,
and a real volume query. Changing `>=` to `>` fails "an empty pending list must
fit in zero free bytes".

### Download resume (`TempPath\DNINF.dat`)

New module `PatchResume.h/.cpp` owns the record; the flow is wired through
`CDownloadWindow::Begin`, `BSClientDlg::OnPatchFile` and `CloseClient`.

| Reference behaviour | Project | Verdict |
|---|---|---|
| Record of received files keyed by patch version (`LoadInfo`/`SaveInfo`, `250-306`) | `LoadResumeRecord`/`SaveResumeRecord`; a foreign version yields an empty list | Yes |
| Layout: `u32` version, then `byte 2` + `u32` id + `u32` size + `byte` packed + three length-prefixed strings + 8-byte FILETIME per file, `byte 3` to close (`WriteFileInfo`, `0x43c540`) | Same, in the same field order — `szName`, `szLocalPath`, `szPath` | Yes. `szLocalPath` is written empty because the project derives the path from `dirPath` + `fileName`. |
| Resume only when the on-disk write time equals the recorded one (`IsReceivedFileTime`, `332-338`) | `ResumeEntryStillValid`, both halves compared | Yes |
| Drop resumed files from the patch list (`RemoveReceived`, `358-379`) | `DownloadPatchFile::alreadyReceived` set; the entry stays in the list and is skipped when requests are built (`ClientProcess.cpp:450`) | **Intentional difference** — `Replace.pk` is built from the whole list at `0x13F8`, so erasing an entry would drop it from the manifest. |
| Nothing is written once every file arrived (`275-279`) | Empty list deletes the record | Yes |
| Save the record at teardown (`Release`, `154-168`) | `WritePatchResumeRecord` runs from `OnDestroy`, the sink every graceful exit reaches; it returns early when no patch notification was seen (`m_patchVersion == 0`) | Yes, with a guard: without the version check a plain launcher exit would delete a valid record from an interrupted run. The reference is safe here only because its info path is still empty then, so `DeleteInfoFile` no-ops (`241-246`). Where the write sits is Phase 55. |
| A truncated record leaves `LoadInfo` looping (`BUG(LD-109)`) | `ParseResumeRecord` rejects a foreign version, a short body, a truncated string, a length past the buffer, an unknown record type and a missing end marker | **Intentional difference** — the reference's failure mode is an infinite loop; rejecting the file falls back to a full download. |

Two details the reference does not spell out but the port needs:

* **Resumed files must survive a second interruption.** `LoadInfo` seeds
  `m_mapFiles` from the record before `SaveInfo` rewrites it, so the files a
  resumed run skips stay in the record. `Begin` therefore returns the resumed
  entries and the caller seeds `m_receivedFiles` with them. Without that, a
  patch interrupted twice keeps only the second run's files.
* **An all-resumed list is a finished patch, not a failure.** The request list is
  empty when every announced file resumed, which the old code reported as
  `0x13F9, 2` (patch failed). `ClientProcess.cpp` now reports `0x13F8` with the
  target version in that case, so `Replace.pk` is written and the helper runs.

`CheckPatchResume` and `CheckPatchResumePlan` cover the record round trip, the
version key, four truncation shapes, the real-file mtime match (each write-time
half separately), a missing file, and the plan's four cases (resume, stale,
ghost id, complete). Four falsifications were run and each failed the expected
check before being restored: the version compare, the end-marker guard, the
high-half compare, and the pending-byte sum.

### Live proof against a real interrupted transfer (2026-12-08)

The live leg is closed. The served patch set was re-announced as module-9
versions 5 through 8 to drive the real `0x6004` path, with one synthetic
25 MB payload (`Media\resume_probe\payload.bin`) ordered last so the small
files land first.

**Interruption.** The launcher was started against version 8 and the download
server was suspended (`NtSuspendProcess`) as soon as the first staging file
appeared, then the launcher's window was closed with `WM_CLOSE` so `OnDestroy`
ran. Staging held the six `Media\config` files and nothing else. The record
`TempPath\DNINF.dat` was written: 333 bytes, `u32` version = 8, six entries,
`byte 3` end marker at offset 332, `szLocalPath` empty in each entry, and each
recorded FILETIME equal to the staged file's own write time.

**Resume.** The same build was relaunched with no other change. Only
`media/resume_probe/payload.bin` was re-staged; none of the six config files
was requested again. The run finished normally: the record was deleted,
`Replace.pk` was written, the helper ran, and `Media.pk2` `SV.T` decoded to
version 8. The six `config/*.txt` entries in `Media.pk2` still match
`Patch_Internal` byte for byte afterwards, and the payload entry matches the
inflated served bytes exactly (25165824 bytes, identical digest).

**Failure leg.** `python tools\re\verify_patch_failure.py` passes against a
re-announced version of the same set (run against version 9 and again against
version 11 while the set was being stepped): the launcher is caught
mid-transfer, the download server is frozen and killed, and the box reads
`Failed to patch. Please try again. [Error Code(4)]` before the launcher exits.
Code 4 is `PostClientNotify(0x13F9, 4, 0)` from the session-loss branch in
`ClientProcess.cpp:305-307`.

**Restored state.** Every experiment version above 9 and their file rows were
deleted, the synthetic payload row was removed from the surviving version,
`resume_probe` was deleted from `download_files\9_22` and from `Media.pk2`, and
`Silkroad_probe.exe` was removed. Module 9 now has version 9 as the only valid
row with the six `Media\config` files (versions 1, 2, 3, 4 and 8 remain
invalid), and the client is at `SV.T` 9. A control launch in that state shows
the article list and stages nothing.

Interrupted-transfer manual checks that a build cannot cover, all observed here:
the record's version key matches the announced version; the resumed run skips
recorded files silently rather than re-downloading them; a completed run leaves
no record behind.

## Phase 55: the resume record was only written on three of the exit paths (2026-12-08)

The Phase 54 port put `SaveResumeRecord` inside `CBSClientDlg::CloseClient`,
which only runs for `0x13F9`, `0x13FA` and `0x13F8`. Three paths never reached
it: the window close (`OnClose`), the exit button with no transfer in flight
(`OnExit` falls through to `EndDialog`), and `OnDestroy`. A user who cancelled a
patch that way left no record, so the next launch downloaded everything again.

The reference has no equivalent hole because its teardown is
`OnDestroy` -> `ReleaseAll` -> `DestroyConfigWindow` -> `m_DownloadMgr.Release()`
-> `SaveInfo`, and `OnDestroy` fires on every graceful exit
(`BSClientDlg.cpp:933-939`, `774-807`, `857-867`).

**Fix.** The write moved into `CBSClientDlg::WritePatchResumeRecord`, called from
`OnDestroy` right after `KillTimer`, and removed from `CloseClient`. `OnDestroy`
is the single point every graceful exit passes through, so one call covers all
five paths and nothing is written twice. `CloseClient` still does its own work
(timer, child windows, engine) because the `0x13F9`/`0x13FA` paths need it
before `EndDialog`.

A hard kill still writes nothing: `Release()` never runs, which is the
reference's behaviour too. The live proof above therefore closed the launcher
with `WM_CLOSE` rather than `TerminateProcess`.

Verified: `x64-release` and `x64-debug` build with no new `/W4` warnings and
`ctest` passes 5/5 on both. The behavioural proof is the interrupted-transfer
run recorded in Phase 54 — before this change the same `WM_CLOSE` wrote no
`DNINF.dat` at all.

## Phase 56: the resume record was applied after the requests were built (2026-12-08)

Phase 54 put the resume decision in `CDownloadWindow::Begin`, which runs on the
UI thread when `0x13F1/2` is processed. That is too late. The download session
identifies itself on the network thread and builds its request list there, and
`OnMsgPatchInfo` calls `ConnectHost` (`ClientProcess.cpp:578-586`) *before* it
posts `0x13F1/2`, so the requests exist before `Begin` can set a single flag.

Timestamps from instrumented runs, in steady-clock milliseconds:

```
DIAG requests t=36710660 files=8 reqs=8    all received=0
DIAG begin    t=36710666 version=10 record=7 received=7
```

`Begin` ran 6 ms after the request list was already built. Three consecutive
verifier runs requested all 8 files (`reqs=8`) while the record on disk held 7
correct entries with exact FILETIMEs, so the defect reproduced every time. An
earlier instrumented run passed only because its extra file write shifted the
ordering, which is why it first looked like flakiness rather than a race.

**Fix.** `CClientProcess::SetPatchFileListHook(std::function<void(uint32_t)>)`,
forwarded by `CClientNet`, is invoked in `OnMsgPatchInfo` immediately after the
file list is parsed and before `ConnectHost`. `CBSClientDlg::ApplyPatchResume`
registers it, reads `TempPath\DNINF.dat` for the version handed in, and sets
`alreadyReceived` on the matching entries. The request loop already skipped
flagged entries (`ClientProcess.cpp:450`), so nothing else changed.

`Begin` still computes the plan, because that is what fills `m_receivedFiles`
for the record written at teardown. The two calls read the same record and the
same on-disk write times and both only ever *set* the flag, so the second call
cannot undo the first. The predicate is given a null file manager from the
network thread on purpose: an unpacked entry never consults it, and the real
one belongs to the UI thread.

**Proof.** `tools\re\verify_patch_resume.py` now derives its watched set from
the record's actual entries and passes 4/4 runs with `failures=0` and
`moved: []`. Before the fix the same check failed 3/3.

**Record under-recording, measured not assumed.** A run that freezes inside a
payload can write a record naming fewer files than were staged. `OnPatchFile`
is posted per finished file (`ClientProcess.cpp:807-813`) and the record is
written in `OnDestroy`, so a file whose `0x13F7` was still queued when the
window closed is missing and is downloaded again next run. One diagnostic run
recorded 1 entry while 6 config files were complete. This is benign: no
corruption, only wasted bytes, and the reference has the same shape because it
also writes its map at teardown. The verifier therefore asserts what must hold
(every recorded entry is real, unpacked, and still on disk with the recorded
time, and no payload that never opened is ever named) rather than a fixed
entry count.

Verified: `x64-release` and `x64-debug` build with no new `/W4` warnings,
`ctest` passes 5/5, `verify_docs.py` reports `verifiers=29` and
`docs consistent`.

## Phase 57: the Taiwan agreement gate was a stub (2026-12-08)

Row 3 of the service-gated set. `CAgreement` existed with the right window
class and the right Escape swallow, but it gated nothing: the text was read
from `config\agreement.txt` in the process directory rather than the archive,
neither check box was bound to a handler, and `OnOK` was the stock one.

**The dialog, decoded from the shipped bytes.** `res\r5_197_1042.bin` is a
178-byte `DLGTEMPLATE` (not `DLGTEMPLATEEX`), style `0x80C000C0`, 4 controls at
10pt "stem":

```
ctl0 id=1027 BS_AUTOCHECKBOX "我同意"  rect=(10,145,55,10)
ctl1 id=1028 BS_AUTOCHECKBOX "取消"    rect=(65,145,55,10)
ctl2 id=1    PushButton "OK"           rect=(0,220,145,50)
ctl3 id=1024 Edit                      rect=(10,10,260,130)
```

Both check boxes are real controls in the vendor resource, so `1028` is not an
invented id; `Resource.h` simply never named it, and no message map entry bound
either one. The reference's ids agree: `IDC_AGREE 1027`, `IDC_DISAGREE 1028`,
`IDC_AGREEMENT_TEXT 1024` (`resource.h`).

**Policy.** `BSClientApp.cpp:57-65` runs the gate only when
`g_nServiceType == SERVICE_TAIWAN`, before `LoadRefResources` and before the
main dialog, and aborts `InitInstance` unless `DoModal() == IDOK` *and*
`m_nAgree == 1`. That is two conditions on one value, so the port puts the
service half in `launcher::RequiresAgreementGate(service, configured)` and the
accept half in `CAgreement::OnOK`. `configured` is the existing
`ServiceTypeConfigured()`: the reference starts `g_nServiceType` at zero
(Korea), so an unparsed `type.txt` must not gate. This client ships
`Country = "Vietnam"`, which makes the branch unreachable here; the function
exists so the branch is still provable.

**Check box rule.** `Agreement.cpp:33-49`: pressing one box *clears* the other
and enables OK. It never *sets* the other. Both start clear and OK starts
disabled (`:56-65`).

**Text.** `Agreement.cpp:82-105` reads `config\agreement.txt` from Media.pk2,
and `ConvertUnicodeText` (`:69-78`) converts UTF-16 starting one character in,
which drops the byte order mark. It has no byte-swap branch, so `LoadAgreementText`
accepts `FF FE` only and skips the same two bytes. The conversion target is
UTF-8 rather than ANSI because `CHTMLDrawer` parses UTF-8. A file without the
mark is copied through unchanged, which is what the reference's own
`strlen(p)`-bounded path does with a narrow file.

**A real bug the live probe caught.** The first `SyncCheckBoxes(false)`
implementation set `1028` to `BST_CHECKED` on the theory that "not agreed"
meant "declined". The probe showed the dialog opening with 取消 already ticked,
which the reference never does, and the fix is `BST_UNCHECKED` unconditionally.
This is the kind of defect a build and a unit test both pass over: nothing
compiles wrong and no assertion covers it, only the real window shows it.

**Falsification.** The fixture cannot pass by accident:

* `return false;` in `RequiresAgreementGate` -> check 1 fails
  (`a configured Taiwan service must show the agreement gate`).
* `bytes.data()` instead of `bytes.data() + 2` -> text fails with
  `agreement text came out as "﻿我同意 Agreement 第1"`, the BOM surviving as
  U+FEFF and the last wide character eaten by the length arithmetic.

**Live proof.** `tools\re\verify_agreement_gate.py` switches the archive to
`Country = "Taiwan"`, launches, and drives the dialog through its real message
handling: OK on the disabled button leaves it open, declining enables OK but
does not accept, agreeing clears decline, OK then closes, and the launcher
window opens afterwards. 13/13 checks pass. The archive is restored in a
`finally` block and compared by SHA-256: byte-identical, 1007127096 bytes, and
`type.txt` back to its 71-byte Vietnam form. A follow-up run confirms no gate
appears for Vietnam.

**Intentional differences.**

* The reference releases Media.pk2 for the dialog and reloads it afterwards
  (`:59-64`). This port hands the dialog the live manager instead, because the
  project's `LoadFileManager` owns the DLL handle and the container together;
  releasing and reloading would duplicate that ownership for no benefit. The
  observable behaviour is identical.
* `Launcher\LauncherReview.dat` and `manylanguage.txt` remain absent from every
  shipped archive, so rows 4 and 7 stay deferred.

Verified: `x64-release` and `x64-debug` build with no new `/W4` warnings,
`ctest` passes 5/5 on both, the selftest fixture passes 11 sub-checks,
`verify_docs.py` reports `verifiers=30` and `docs consistent`.


## Phase 58: the Korea home page chooser was declared but never shown (2026-12-08)

Row 6 of the service-gated set, and the first one taken rather than deferred,
because both its dependencies are real: the shipped dialog 198 template and
links 1 and 7 of `launcher\reflinkurl.txt`.

**The dialog, decoded from the shipped bytes.** `res\r5_198_1042.bin` is a
144-byte `DLGTEMPLATEEX` (dlgVer 1, signature `FFFF`), style `0x80C800C8`,
112x46 dialog units, 8pt "MS Shell Dlg", title `HomePage`:

```
ctl0 id=1024 BS_DEFPUSHBUTTON rect=(7,7,97,14)  text=''
ctl1 id=1025 BS_PUSHBUTTON     rect=(7,25,97,14) text=''
```

Both buttons ship with empty captions and get their text at runtime from
`UILM_STT_CHANNEL_01` / `UILM_STT_CHANNEL_02`, which resolve to "JOYMAX" and
"Pepper" in the shipped `textuisystem.txt`. The reference's own ids agree
(`resource.h`: `IDC_HOMEPAGE_CHANNEL_1 1024`, `IDC_HOMEPAGE_CHANNEL_2 1025`).

**The mapping.** `DlgSelectHomePage.cpp:13-17` defines `LINK_CHANNEL_1 = 1` and
`LINK_CHANNEL_2 = 7`, and `61-71` opens that link of `launcher\reflinkurl.txt`
then ends the dialog with 0. Link 1 is `http://www.silkroadonline.net`; link 7
is absent from the shipped file, so channel 2 resolves to nothing and opens
nothing, exactly like the reference.

**Branch.** `BSClientDlg.cpp:886-891` shows the chooser only for
`SERVICE_KOREA` and calls `OpenLinkInExplorer(LINK_HOMEPAGE)` otherwise. That is
a one-condition test on the raw value, not two on one value like the agreement
gate: the reference starts that value at Korea, so an unparsed `type.txt`
behaves like Korea and also sees the chooser. `launcher::UsesHomePageChooser`
is therefore `service == Korea` with no `configured` half, and the port follows
that rather than inventing a second condition.

The project already had the dialog class, the two ids, the spec rects and the
`OpenLink` helper; it simply never constructed the dialog and always opened link
1. `CDlgSelectHomePage` bound `OnOK` and reported a made-up 1/2 selection; it
now reports the reference's link ids, fills both captions at init, and ends
with `EndDialog(0)`. The launcher keeps the shell call, which is the same
division of labour the rest of this build uses.

**Falsification.** `UsesHomePageChooser` returning `false` fails check 1
(`the Korean service must open the home page chooser`); the restored build
passes. The fixture also pins the two control ids, since a wrong id binds no
handler and no compiler can see it.

**A stale note corrected.** Phase 53 said `config\agreement.txt` is absent from
`Media.pk2`. It is not: it ships as 5598 bytes of UTF-16LE behind `FF FE`, which
is why Phase 57's live gate could run at all. The Phase 53 note is left as it
was written and this entry is the correction.

**Still deferred.** Row 4 (Korea review window) and row 7 (Global language
combo) stay deferred, both for a measured reason rather than a guess:
`Launcher\LauncherReview.dat` is in no shipped archive (`verify_review_asset.py`,
re-run today) and no file named `manylanguage*` exists anywhere in `Media.pk2`
(searched at every depth today). Row 5 (Korea tool bar) stays deferred too: its
button text is a hardcoded CP949 string in `ToolBarButton.cpp:20-23`, its
backdrop comes from `Launcher_Europe\bg_4/5.dat`, and clicking it writes the
HKCU Internet Explorer start page (`ToolBarManager.cpp:117-127`) - a
system-wide side effect that should not be added for a branch this client can
never reach without being asked first.

Verified: `x64-release` builds with no new `/W4` warnings, `ctest` passes 5/5,
the new fixture passes and was falsified.

## Phase 59: rows 4, 5 and 7 - the last three reference branches

Phase 58 closed by calling rows 4, 5 and 7 deferred. Two of those reasons still
hold and one does not, so this phase ports all three and records which shape
each one took.

**Row 5 - the Korean tool bar (`ToolBarManager.cpp`, `ToolBarButton.cpp`).**
Ported faithfully, as asked. `launcher::UsesToolBar` is `service == Korea` on the
raw value, matching `BSClientDlg.cpp:548-549`; spec 12 of
`launcher/refresources.txt` is `{ 12, 505, 70, 180, 17 }` and `ToolBarButtonRect`
steps down one spec height per index. The shipped bar creates one button
(`ToolBarManager.cpp:27` lists `BUTTON_START_PAGE` alone), so `kToolBarButtonCount`
is 1 and the dialog holds a single `m_toolBarButton` rather than the reference's
heap vector.

`CToolBarButton` grew from a stub into the reference widget: index, hover with
`WM_MOUSELEAVE` tracking, `IDC_HAND`, a `FW_SEMIBOLD` face plus an italic hover
face, and a paint that draws the caption twice - black at +3/+2, then
`RGB(0xE6, 0xFF, 0x82)` - both `DT_RIGHT`. The caption is the reference's 23-byte
code-page-949 literal, handed to `DrawTextA` unchanged; this build also compiles
without `_UNICODE`, so the system code page decides the rendering, exactly as it
does for the reference.

The click reaches `CBSClientDlg::OnToolBarButton` through `ON_BN_CLICKED(0, ...)`
because `ToolBarManager.cpp:53` creates the button with control id 0. It reads
link 1 of `reflinkurl.txt` and writes
`HKCU\Software\Microsoft\Internet Explorer\Main\Start Page` as a `REG_SZ` with
the terminating NUL, then reports with `UILM_MSG_SILKROAD_STARTING_HOME`. Both
that key and `UIC_STT_FONTNAME` were confirmed present in `textuisystem.txt`
today.

Two intentional differences, both written into the code:

1. **The backdrop.** The reference copies `Launcher_Europe\bg_4.dat` or
   `bg_5.dat` into the button's own DC. This build's asset set has no Europe
   bitmaps; it paints `Launcher\bg_1..3.dat`. The button therefore slices
   `m_sceneBackground` at its own position instead, which yields the same
   visible result - the button shows the pixels underneath it - without
   inventing an asset. Both are 700x419 8bpp, but they are different artwork, so
   the pixels differ even though the shape does not.
2. **`BUG(LD-085)` is not inherited.** `ToolBarManager.cpp:96` passes the URL as
   the format string of a `sprintf`. The URL is used verbatim here.

**Row 4 - the Korean review window (`BSClientDlg.cpp:587-616`, `1151-1176`).**
Ported as a guarded branch, as asked. `launcher::UsesReviewWindow` gates on the
raw service value; the constants are 700x340, close timer 190, show timer 191,
3 s and 1 h. `CImgStaticWnd` gained `SetImageOnly`, which is the reference's
`m_bImageOnly` at +0xD4: blit the image and return, skipping the plate and the
caption path.

`ShowReviewWindow` loads `Launcher\LauncherReview.dat` and returns without a
trace when the load fails, so an absent asset leaves the launcher untouched
instead of parking an empty black window over it. When the asset is there the
full sequence runs: image-only child at (0,0,700,340), home page button and tool
bar button hidden, close timer armed, config page hidden. `CloseReviewWindow`
reverses it and repaints. `OnDestroy` releases a live picture so a graceful exit
cannot leak it.

That asset is genuinely absent. `verify_review_asset.py` re-run today finds
`Launcher\LauncherReview.dat` at no depth of `Media.pk2`, which is why the
guarded shape was chosen and why the fixture - not a live run - is the proof.

**Row 7 - the Global language combo (`ConfigWindow.cpp:263-329`, `390-405`,
`484-494`, `629-633`).** Same guarded shape. `launcher::UsesLanguageCombo` is
`service == Global`; `ManyLanguagePath` picks the folder under `server_dep` from
the division-info content byte (1 -> `Silkroad_TestIn`, 6 -> `Silkroad_TestExt`,
else `Silkroad`), then `TextData\manylanguage.txt`. When the file yields ids the
combo is created on spec `{32, 254, 112, 20}` with one
`UILM_TEXT_MANY_LANGUAGES_SUPPORT_<id>` label per id, sharing `config_box.dat`
and the `new_scroll_down.dat` arrow strip with the four combos above it.
`SyncControls` selects the last row whose id matches the saved language, leaving
row 0 when nothing matches; `Commit` writes the id back, and only when the combo
exists. No file, no combo, and the page looks as it did.

**The parser, and why it is not a literal transliteration.**
`ParseManyLanguageIds` always drops the first UTF-16 unit, because the reference
starts at `pwszText + 1` unconditionally - that unit is the byte order mark in
the shipped shape. The line loop then diverges from a naive reading of the
reference. `ConfigWindow.cpp:315-327` tokenises with `GetToken` and breaks on an
empty token; that tokenizer skips empty lines, so an empty token only appears at
true end of input. Treating a mid-list blank line as a terminator would stop the
list where the reference does not, so this parser skips blank lines and
continues. The fixture pins the resulting behaviour, including the no-BOM case,
which yields `{4}` from `"1\r\n4\r\n"` because the leading `1` is the unit that
gets dropped.

**Falsification.** Three new fixtures, each falsified and restored: `CheckToolBar`
(12 checks, exit 171 on a flipped `UsesToolBar`), `CheckLanguageCombo` (15 checks
including a seeded-archive round trip, exit 181 on a flipped `UsesLanguageCombo`)
and `CheckReviewWindow` (5 checks, exit 191 on a flipped `UsesReviewWindow`). A
stale `ctest` binary produced a spurious failure once - `Copy-Item` preserves
timestamps, so the build skipped the restore. The lesson from Phase 57 repeated
itself: reset `LastWriteTime` and rebuild before trusting a test result.

Verified: `x64-debug` and `x64-release` both build `Silkroad.exe` with zero `/W4`
warnings, `ctest` passes 5/5 on both presets, and all three fixtures pass after
restoration.

**Correction (same phase, second pass).** Re-reading `ToolBarButton.cpp` against
what was committed turned up three defects in the tool bar port, all of them
mine rather than the reference's.

1. **The click fired twice.** `OnLButtonUp` posted `WM_COMMAND`/`BN_CLICKED` by
   hand and then called `CButton::OnLButtonUp`, whose default procedure sends its
   own `BN_CLICKED`. Two deliveries per press means the start-page write and its
   message box would each have run twice. The manual post is gone; one delivery
   arrives, which is also the reference's shape - `ToolBarButton.cpp:40` handles
   `ON_CONTROL_REFLECT(BN_CLICKED)`. The control id is now
   `launcher::kToolBarButtonCommand`, shared by the `Create` call and the
   `ON_BN_CLICKED` binding, because a drifted id binds nothing and no compiler
   can see it. Fixture check 13 pins it and was falsified at exit 183.
2. **The hover face is underlined, not italic.** `CreateFontA`'s seventh argument
   is `fdwUnderline` and `ToolBarButton.cpp:66` passes `TRUE` there, while
   `fdwItalic` stays `FALSE`. Two comments in this phase said italic; both are
   corrected. The rendering was already right, which is exactly why the comments
   mattered - they would have taught the next reader the wrong thing.
3. **Hover now follows the reference's timing.** `ToolBarButton.cpp:110-128`
   arms `TME_HOVER` on mouse move and only turns the flag on at `WM_MOUSEHOVER`,
   clearing it at `WM_MOUSELEAVE`. Setting it on the first move made it instant.
   `SetImages` went with the same cleanup: it had no callers, so `m_normal`,
   `m_focus` and the blit they fed were unreachable, and the button paints only
   its backdrop slice.

Verified after the fix: both presets build `Silkroad.exe` with zero `/W4`
warnings, `ctest` passes 5/5 on both, and the new check was falsified and
restored.

## Phase 60: row 8 - the snapshot thread, the last reference row

The inventory that opened this work (findings, "Ported in P2" section, item 8)
was the one row still unported: the reference runs `SnapshotThreadProc` on a
worker thread and reads other processes' modules through it, while the project
created the two events and never started a thread, so they sat inert. It is
ported now, which closes the service-gated set: rows 1-8 are all in.

**What it does.** `BSClientApp.cpp:204-253` enumerates every process, asks the
worker for a module snapshot of each one, and terminates the ones that have a
module named `Silkroad.exe` - compared against each module's own file name, not
the process name, so a renamed copy of the launcher is still caught. The
project's previous `DetectOtherClient` compared `szExeFile` only, which a
renamed copy slips through; it is deleted and the dialog now calls
`theApp.KillOtherLaunchers()` at the same point in `OnInitDialog`, with the same
"Detected Abnormal Process" refusal behind it.

`FindModule` (`BSClientApp.cpp:147-188`) sets the request event and waits up to
five seconds for the acknowledgement, so a wedged snapshot is abandoned rather
than blocking startup; it returns -1 on timeout, 0 when no snapshot could be
taken or no module matches, and 1 on a match. The worker stops through its flag
in the normal path and is terminated outright only when a query timed out, as
the reference does at `:248`. `BUG(LD-062)` is inherited deliberately: the result
is only the last `TerminateProcess`, an earlier failure forgotten.

**Intentional differences, three.**

1. The `SNAPSHOT_THREAD` layout is restated in this project's idiom (named
   members, no packed offsets, no `C_ASSERT(sizeof == 0x18)`). The two event
   names, `SnapShot_Req` and `SnapShot_Ack`, are kept verbatim because they are
   global kernel objects two launchers rendezvous on by name.
2. `FindModule` and `SnapshotThreadProc` are public here where the reference
   keeps them protected. The fixture has to drive the worker, and constructing
   a second `CWinApp` in the selftest aborts on an MFC debug assertion
   (STATUS_BREAKPOINT, observed) because the global `theApp` already exists;
   driving the global object needs the access. `m_snapshot` is public in both.
3. The worker snapshots with `TH32CS_SNAPMODULE` only, as the reference does.
   From this x64 build that cannot enumerate a 32-bit target's modules (that
   needs `TH32CS_SNAPMODULE32`), so a 32-bit launcher running alongside would
   read as "no such module". Every launcher this deployment runs is the x64
   build, so the case does not arise here; recorded rather than silently
   papered over with a flag change no live test covers.

**Fixture.** `CheckSnapshotThread` (6 checks, dispatch 200) drives the real
worker on `theApp` with unnamed events - the named pair belongs to any running
launcher - against this process: its own module is found, a module it does not
have is not, an invalid pid reads as not found, and the worker stops on request.
`KillOtherLaunchers` itself is deliberately not called: it would terminate a
real launcher. The fixture was falsified by inverting the module comparison
(exit 204, check 4) and restored.

**Build wiring.** `BSClientApp` gained a header. The `.cpp` stays in the
`Silkroad_x64` executable target (moving it into `sro_launcher_app` would leave
that target with no source file) and is additionally compiled into
`launcher_selftest`, which is the only other consumer of `theApp`.

Verified: `x64-debug` and `x64-release` both build `Silkroad.exe` and
`launcher_selftest` with zero `/W4` warnings, `ctest` passes 5/5 on both
presets, and the fixture passes after restoration.

## Phase 61: row 5's click never fired - the id 0 correction, proven live

Phase 60 closed row 8. Testing row 5 live (item 3 of the queue: set
`Country = "Korea"`, launch, click) found a real defect in the Phase 59 tool
bar port, and the earlier "double-fire" reasoning in commit `04d5107` was wrong
in the direction that mattered.

**What was observed in the Korea-mode run.** The button rendered correctly at
spec 12 (505,70,180,17) with the green right-aligned caption. But no click path
reached the handler: posted mouse down/up, `BM_CLICK`, and a direct
`WM_COMMAND` with id 0 / `BN_CLICKED` sent to the dialog all left the registry
unchanged with no message box, while the same direct command with the home
button's id 1001 opened the chooser normally (`HomePage` dialog, JOYMAX/Pepper -
row 6 verified live in passing). Two facts stood out: a notification carrying
control id 0 never reaches an `ON_BN_CLICKED(0)` handler in this routing, and
the button's `GWLP_ID` slot held a heap-pointer value instead of 0, so even the
default procedure's own notification carried a garbage id. Setting the id to 0
live did not rescue `BM_CLICK`, which pinned the routing, not the slot, as the
dead end. The reference never depends on either: `ToolBarButton.cpp:40` handles
the click by reflection on the button itself, where no control id is involved.

**The fix.** `CToolBarButton` now wires `ON_CONTROL_REFLECT(BN_CLICKED)` exactly
as the reference does, and `OnBnClicked` forwards the press to the parent as
`kToolBarButtonClickedMessage` (0x13FC, the free slot after the dialog's
0x13F0-0x13FB range) carrying the button index, mirroring
`ToolBarButton.cpp:130-133` calling the manager with `m_byIndex`. The dialog
routes that message to `OnToolBarButton` and the `ON_BN_CLICKED(0)` bind is
gone: keeping it would risk a double fire in any routing where id 0 did arrive,
and it provably never does. The button is still created with control id 0 as
`ToolBarManager.cpp:53` creates it; fixture check 13 still pins the constant.
One delivery total, by construction rather than by id matching.

**Live proof.** With `type.txt` rewritten in the client archive to
`Country = "Korea"` (a loose override file is ignored by the file manager -
checked first), the deployed release build rendered the caption, and a posted
press produced both expected effects: `HKCU\...\Internet Explorer\Main\Start
Page` became link 1 of `reflinkurl.txt` (`http://www.silkroadonline.net`) and
the message box read "Silkroad homepage is now set up as the default
homepage." Everything was then put back: the registry value restored to its
prior fwlink URL, the archive entry rewritten from the exact 71 backup bytes
(`Country = "Vietnam"`, no trailing CRLF), no loose `type.txt` left behind, no
launcher running, `verify_deploy.py` still `failures=0`.

**Automation caveats, for the next live test.** Real mouse input was unusable:
`WindowFromPoint` at the toolbar centre returned a Chrome overlay window, so
clicks were posted messages instead - still end-to-end through the button
procedure and handler. And the message box's OK would not honour a posted
`BM_CLICK`; it took a sent `WM_CLOSE`. Posted messages are a probe, not a user.

Verified: both presets build `Silkroad.exe` and `launcher_selftest` with zero
`/W4` warnings, `ctest` passes 5/5 on both, row 5 now works live in Korea mode,
and the client/archive/registry are byte-identical to before the test.

## Phase 62: the start button - diagnosed, not a launcher defect

Reported: clicking Start does not start `sro_client.exe`. Reproduced live
against the deployed build, and the launcher side is innocent at every step.

**What happens.** The click reaches `OnStart` (the button hides, which only
that handler does), `LaunchClient` calls `CreateProcessA` successfully, the
launcher ends its dialog and exits - and no client process exists a second
later. No error box, because `CreateProcess` succeeded; the failure is inside
the child after creation. Launching `sro_client.exe` directly, with launcher
style arguments and with none, exits within a second with code 3221225781
(0xC0000135, STATUS_DLL_NOT_FOUND), before any window. No crash event is
logged, consistent with a loader failure rather than a fault.

**Which DLL.** `dumpbin /dependents` on the x86 client lists 17 imports. Every
one is present in SysWOW64 except `vMaxKit.dll`, which exists in none of the
client folder, System32, SysWOW64, the reference client tree under
`Desktop\OpenVSRO`, or anywhere under Desktop/Downloads to depth 4. That is the
whole cause: the loader refuses the process image, `CreateProcess` still
returns success, and both this launcher and the reference one close the handles
and exit without a word. The reference behaved this way on a machine missing
that file too; there is no argument, path, or routing fix on the launcher side
that makes a client load without its DLL.

**What is needed.** The genuine `vMaxKit.dll` that shipped with this client
distribution, placed beside `sro_client.exe` in the client folder. It was
searched for on this machine and is not on it; it has to come from whoever
supplied the client (its original archive or backup). Fabricating or fetching
a same-named DLL from elsewhere is not an option worth taking blind - a stub
with the right name would only move the failure to the first missing export.

**Optional, not taken.** The launcher could wait on the child briefly and
report an abnormal early exit. That is a deviation from the reference, which
closes the handles immediately, so it is recorded as a decision for the user
rather than folded in silently.

## Phase 63: start button retest - the clean client starts

The user replaced `sro_client.exe` in the client folder with the original build
that does not import `vMaxKit.dll` (the dependents list no longer contains it;
the copy preserved the size and timestamp). Retested the same day:

- Direct launches (no arguments and launcher-style arguments) now load and stay
  alive, showing the client's `BSLib Debug Module` window within a second,
  where the injected build exited 0xC0000135 before any window.
- Through the deployed launcher: a posted press on Start hid the button, the
  launcher spawned `sro_client.exe` and ended its dialog as designed, and the
  client process was alive with its window. The start path is proven.

The client then stops at its own debug assertion (`Client.cpp:831`, and further
assertions past it) - it is a debug build running without a live gateway
session in this environment. That is client-internal behaviour past the
launcher's handoff, not something the launcher port owns; the test process was
exited and nothing was left running. No launcher code changed for this phase,
and the early-exit reporting deviation floated in Phase 62 was not taken: the
clean client made it moot.

## Phase 64: chasing the client assert - bounded result, launcher-independent

The clean `sro_client.exe` (Phase 63) loads but stops at its own debug
assertion, then crashes. Traced as far as the launcher boundary allows:

**Sequence (direct launch, no arguments - identical via the launcher).** A
BSLib assertion dialog (`Expression: 0`, `Client.cpp:831` in the original
source), then two Korean error dialogs - "cannot read some pack files" and
"file read failed, the file may be corrupted" - then an access violation
(0xC0000005). Because the direct no-argument launch fails identically, the
launcher's arguments (hwnd, division type/index, gateway channel) are not the
variable: this is the client against this archive set, in this environment.

**What the reference tree says.** `CGame::Startup` (reconstruction) opens
Media/Map/Data/Music/Particles with key `169841` through the same
`GFXFileManager.dll` the launcher uses, then immediately loads derived text
(`resinfo\stringtext.txt` define strings, then the `server_dep` text tables).
All five archives in the client folder open and spot-read through that DLL -
including the 1 MB `textuisystem.txt`, `reflinkurl.txt` and `agreement.txt` -
so the pack *files* are not wholesale unreadable. No `stringtext.txt` exists
under `resinfo` in Media, Data or Map (243 entries there, mostly `if*.txt`),
which may or may not be the file the original binary wants; the reconstruction
is not the binary's source, and its line numbers do not map to `Client.cpp:831`.

**Endpoint.** Pinpointing which read fails inside the original client binary
needs reverse engineering `sro_client.exe` itself (or the known-good
client+archives pair it shipped with). That is outside this launcher port:
the handoff is proven (Phase 63), the launcher side has no remaining lever,
and no launcher change was made for this phase. If the client+archives pair
from the supplier is available, retesting with that pair is the shortest path;
otherwise the next step is a dedicated client RE lane, scoped separately.

## Phase 65: the Replacer size gap - audited, version resource restored

Question: the vendor `Replacer.exe` is 466,944 bytes, the reconstruction
258,048 - is anything not compiled yet? Audited binary against binary:

**The size gap is architecture and linkage, not missing features.** The vendor
is x86 with MFC and the CRT statically linked (its import table is system DLLs
only; code section 229 KB). The reconstruction is x64, plain Win32 with a
dynamic CRT and no MFC at all (code section 74 KB). Resources compare fairly:
155 KB vendor against 139 KB ours, both from the same extracted blocks. The
imported function sets are identical in both directions. Core strings match
byte for byte, including the vendor's typos ("Try agin", "is not exits",
"Can't save version"), and the kept resources (dialogs 100/102, string block 7,
icons, group 129, manifest) verify identical by the extractor's own check.

**One real omission, now fixed.** The vendor's `RT_VERSION` block (id 1,
lang 1042, FileVersion/ProductVersion 1.0.0.1, "Replacer MFC" description) was
dropped by `extract_replacer_resources.py` when only dialog/icon resources
were kept, so Explorer showed no version for the rebuilt helper. It is kept
now (type 16 added to the extractor, payload verified byte-identical like the
rest), the release binary reports the vendor's version values, and the deployed
copy passes `verify_deploy.py` (`failures=0`, 259,072 bytes).

**Remaining deltas, recorded not papered over.**

- The vendor loads `GFXFileManage1.dll` (the x86, 731 KB build sitting beside
  the x64 `GFXFileManager.dll` the launcher uses). Ours loads
  `GFXFileManager.dll`. An x64 binary cannot load the x86 DLL, so the name -
  and its load-failure text - differ by one character, forced by architecture.
- `SILKROADVERSION` in the vendor is the SV.T cipher key, present in ours in
  that role (`ReplacerVersion.h`), not a registry value.
- The vendor's `CAutoFileManager` reports `Ref != 0` and `FreeDll Fail!` when
  releasing/unloading the DLL; ours releases silently, matching how the
  launcher port already treats the same code. Porting the first message would
  mean inventing its caption, which no string in the binary settles, so it
  stays unported and noted here rather than guessed.
- `Replace.pk` path handling differs in form (`%s\%s\Replace.pk` in the vendor,
  argument-driven in ours) with the same records and errors.

No source file in `Silkroad\Replacer` is uncompiled (every `.cpp` is named in a
CMake target), and there are no TODO/stub markers in the app sources.
One unrelated incident during the audit: `Replacer.exe.c` at the repo root was
regenerated by Hex-Rays 9.5 (committed copy is 9.1) by something outside this
session; it was restored rather than committed unattributed.

## Phase 66: GFXFileManager audit - reference x86 source vs the x64 port

Asked what differs between `OpenVSRO\JMX_Library\GFXFileManager` (plus its
implementation tree at `JMX_Library\gfx\GFXFileManager`) and
`GFXFileManager_x64`. Compared per file: exports, the 55-slot interface,
string literals, MessageBox counts and helper-class presence.

**Identical where it matters most.** Exports match exactly (`.def` ordinals
1-3: `GFXDllCreateObject`, `GFXDllReleaseObject`, `GFXFMInfo`). `CBlowFish` is
near-identical (19.5 KB vs 19.1 KB; the only literal gap is a comment phrase).
The interface virtuals align slot for slot with systematic renames
(`GetConfig`/`ConfigGet`, `CreateWriteFile`/`Create`, `Access`/`FileExists`,
`TraverseDirectory`/`ForeachEntry`, ...), so our binaries and our DLL agree
with each other slot for slot.

**Deliberate slot differences.** Reference slots 12/13 are `OpenStub`/
`QueryStub` and 53/54 are `LockDirectory`/`UnlockDirectory`; ours puts
`Lock()`/`Unlock()` at 12/13 and `PrepareIndex`/`ReleaseIndex` at 53/54. Locking
exists in both, at different slots. That is ABI-incompatible with a vendor
caller, but no vendor binary loads our x64 DLL (the client links its own
manager statically; the vendor Replacer is x86 and loads the x86 DLL), and
every consumer of ours compiles against our header.

**The real gap: error reporting.** Reference `CPFileManager.cpp` (78.8 KB vs
our 46.8 KB) carries ~125 error literals and 51 `MessageBoxA` calls - pack
open/password/seek/lock failures are reported to the user with texts like "The
password is wrong." and "Part of the pack file cannot be read." (the family
the client showed in Phase 64). Ours has 16 literals and zero MessageBoxes:
failures return FALSE/INVALID_HANDLE_VALUE silently. `CWFileManager` has the
same pattern in miniature (14 literals vs 8, one MessageBox vs none:
"invalid file object.", "opening the file failed."). Function counts are
similar (77 vs 80 definitions detected), and the write path ours does have is
live-proven by the patch/Replacer tests, so this is reporting fidelity, not
missing pk2 mechanics.

**BUG(GFX-001..013) not carried over.** The reference reconstruction annotates
thirteen original-binary behaviors (cache holding limit+1 pages, the
`nOpenFiles` undercount, lock-state-of-now, the double directory create, the
91+ char name forward-copy overflow in CW, ...). Ours has no `BUG(GFX-`
markers; whether each behavior matches is unverified per site and would need a
targeted pass if it ever matters.

**Folded or stubbed pieces.** `CPageCache`, `PackPath` and `FMExePath` have no
namesakes in ours (page caching and path logic are inlined under other names;
exe-path comes from our `CmdLinePath`/`CmdLineExe`). `ShowFileDialog` shows a
real dialog in the reference (`IDD_FILE_DIALOG` resources included); ours
returns 0 by design ("hosts without custom resource dialogs return 0
cleanly"). `CWin32ListCtrl` exists in ours only in reduced form inside
`CFMFile`. The struct headers (SPackObj, SPackHeader, SOpenFile, ...) are
folded into `PK2Format.hpp` and friends.

**CNFileManager (mode 3) has no reference source anywhere in the OpenVSRO
tree** - ours is the only implementation, from binary reconstruction.

No code changed for this audit. If the error-reporting fidelity is wanted, it
is a bounded port: the literals and MessageBox sites are enumerated in the
reference `CPFileManager.cpp`/`CWFileManager.cpp` and can be lifted site by
site, with the callback path (`RegisterErrorHandler`) kept as ours has it.

## Phase 67: GFX error reporting ported, hosts register PackCallback

Phase 66 audited the gap; this phase closes it the reference way.

**The pattern.** Every reference error site is
`if (m_pfnCallback == NULL || !m_pfnCallback(code, text, ctx)) MessageBoxA(m_hWnd, text, caption, 0)`
with code 1 for API-level failures and 0 for low-level I/O assertions. Our
`ReportError` already existed as a callback-only stub with invented short
texts; it now implements the full pattern (handler returning non-zero claims
the report and suppresses the box), and the CP949 texts are extracted byte for
byte from the reference sources into `CPFileManager.cpp`/`CWFileManager.cpp`
(s_szFiles* block, lock block excluded - see below - plus the inline
`pszText` literals named from their English comments).

**CP wiring.** All 50 reference sites mapped to ours by condition: container
create/open (with the header checks split into bad-id / bad-version /
password-needed / password-wrong), directory create/remove/set-current,
find-next past end, open-by-entry not-a-file, create (read-only, folder-to-
file, name-too-long at the reference's 0x58 limit), open (no-folder, not-a-
file, last-name tracking for bad-handle captions), delete (read-only,
formatted missing/open reports, open-handle check), close/read/write/seek and
the handle queries (bad-handle with the last-name caption), and the raw layer
(ReadRawAt reports "Part of the pack file cannot be read." code 0;
WriteRawAt reports the object-size assertion). `Seek` also takes the
reference's failure semantics: unknown method, before-start and past-end
(signed `dwSize` compare) report and return -1 instead of our old clamp.
Unmapped, documented: lock-directory sites (ours has no lock state - slots
12/13 are stubs and 53/54 are the index pair), MakeDirectoryPath's four
sub-texts (collapsed to the create-failed text at our `ResolvePath` failures),
EnumerateUsedSpace and WriteCachePage (no equivalents in our architecture;
the raw-layer reports cover the same failures once).

**CW wiring.** The reference's free `ReportError` helper becomes a member with
the same contract; bad-handle sites in Close/Read/Write/GetFileName/
GetFileSize/GetFileTime/SetFileTime/Seek report "invalid file object." with
the last-name caption; `SetDirectory` failure reports the folder-change text
with context "0"; `Open` gains the reference's two refusals (upper-case name
in lower-case mode, doubled backslash past path start) through
`ReportOpenFailure`, and a failed create reports once per name to the debug
output only, exactly as the reference does.

**Hosts register PackCallback.** The reference hosts all pass the same
do-nothing handler (`int PackCallback() { return 1; }`, FileTransMgrFM.cpp:183;
the vendor Replacer's sub_401CC0 is identical) - via `CAutoFileManager::
CreateObject`'s dwOption before `OpenContainer`. Ours now do the same at every
product creation site: the launcher's Media manager (BSClientApp), both
FileTransMgr mounts (Win32 + Packed), and the Replacer's loader. Without
this, the faithful DLL boxes would fire in production flows - the patch
importer's `__sro_grow__.tmp` probe-delete did exactly that in tests, and is
now gated on `FileExists` instead (the reference `Access()` silencing pattern
applied at our own workaround). The Replacer's loader also gained the
`CAutoFileManager::FreeDll` structure from Phase 65's open item: refcounted
objects, and `MessageBoxA(NULL, "Ref != 0", "FreeDll Fail!", MB_OK)` when
unloading with live objects (caption now source-settled by
AutoFileManager.cpp:24).

**Proof.** `test_gfx_fm` registers a capturing handler and asserts the
wrong-password, bad-handle, seek-past-end / bad-method / before-start and CW
bad-handle texts byte for byte; falsified by swapping the past-end text
(failed as designed) and restored. Both presets build clean and pass ctest
5/5; the rebuilt `GFXFileManager.dll` is deployed (pin in `verify_deploy.py`
updated to D20E59..., vendor hashes untouched) and a live launcher launch on
the healthy archive shows no spurious boxes.

Two test-harness notes for the record: the Replacer test's own managers and
the GFX test now register suppressing handlers (the pattern's intended use),
and the earlier 413-second release `Launcher_UnitTest` was this same probe
box waiting on a modal that nothing dismissed.

## Phase 68: merged into one executable (new repo)

This repository is the merged successor of the two-exe layout: `Silkroad.exe`
is now the only binary. The updater phase that used to be `Replacer.exe` runs
from the same process image, dispatched in `CBSClientApp::InitInstance`
(`TryRunReplacerMode`):

- `LaunchReplacer` spawns this executable itself with `--sro-replacer`
  prepended to the legacy replacer command line
  (`Silkroad.exe <module> <version> <clientDir>`), which the existing parser
  consumes unchanged after the flag is stripped. Renaming/copying the binary
  to `Replacer.exe` also selects the updater phase with the legacy line as-is.
- The mutex gate, package apply, `client.exe` removal, SV.T write and the
  plain relaunch of `Silkroad.exe` are untouched code paths; the relaunch
  spawns this binary in launcher mode by construction. Process isolation is
  preserved - the updater still runs in its own process, which it must,
  because it waits for the launcher mutex to vanish first.

**Resources.** One linker resource input is allowed, so the launcher and
replacer `.res` streams are concatenated at build time
(`tools/re/merge_res.cmake`, driven from `Silkroad/Launcher/app/CMakeLists.txt`).
Collisions resolved by renumbering the replacer contribution in
`extract_replacer_resources.py`: updater dialog 102 -> 1202, About 100 -> 1200,
string block 7 -> 300 (About label 101 -> 4789). The icon images are
byte-identical in both binaries and stay only in the launcher stream; the
replacer's version block and manifest are dropped - the merged executable
carries the launcher's version info and its existing manifest state.
`verify_deploy.py` no longer compares a built/deployed Replacer.exe (there is
none); the vendor reference copy's hash check remains.

**Proof.** Both presets build clean (`/W4` zero warnings), ctest 5/5 plus the
GFX fixture. Live: `--sro-replacer` with no legacy arguments shows the vendor
"Please execute launcher program." dialog. A full apply cycle in a temp client
dir (copied Media.pk2, staged `Replace.pk` with one loose record): the probe
file lands in the client root, the staged copy and `client.exe` are removed,
SV.T is written (version 1), and the relaunched process comes up in launcher
mode - which then runs its own patch check against the live server list and
spawns the updater phase again, closing the loop. The merged header dispatch
was falsified-by-design in the selftest stub conversion (merged spawn format
asserted in `launcher_selftest`).

Deployed: `Silkroad.exe` 720,384 bytes in the client folder; the old
`Replacer.exe` beside it is inert. The pre-merge deployed launcher is backed
up outside the client folder with the test artifacts.

## Phase 69: built-in GFXFileManager (no DLL in the game dir)

The native executables no longer load or import `GFXFileManager.dll`. One
source set now builds two targets in `GFXFileManager_x64/CMakeLists.txt`:
`GFXFileManager` STATIC (linked into `Silkroad.exe`, `PK2ipinput` and every
test binary; consumers get `GFX_FM_STATIC` PUBLIC, which empties `GFX_FM_API`
in `GFXFileManagerAPI.hpp`) and `GFXFileManagerDll` SHARED (same sources +
`.def`, import library redirected to `importlib/` so it cannot overwrite the
static `.lib` of the same name). The shared build exists only for the .NET
LauncherStudio, which P/Invokes it by name from beside the studio exe, and
for the Python tools/verifiers that load it beside themselves. Nothing
deploys it to the client folder anymore.

Runtime loading is gone from all three native sites: `BSClientApp::
LoadFileManager` calls `GFXDllCreateObject` directly (the "Couldn't find
FileManager.dll" branch and the `m_fileManagerDll` handle are deleted);
`ReplacerVersion.cpp`'s `CAutoFileManager` LoadLibrary/FreeDll wrapper is a
create/release guard now, and the unreachable `kLoadGfx` string and its
missing-DLL selftest leg are removed; `Pk2Archive` drops `Load`/`ResolveDll`/
`FreeLibrary` and the `CreateContainer(archive, dll, ...)` parameter. All
POST_BUILD DLL copies beside exes/tests are deleted.

Two static-link findings:

- **Symbol collision.** Linking the static lib into `Silkroad.exe` failed
  with LNK2005: clientnet carries its own global `CBlowFish` (network
  Blowfish, heap P/S-boxes) while the GFX tree has another global `CBlowFish`
  (PK2 key derivation, inline arrays). They coexisted only because one lived
  in the DLL. The GFX class is now `gfx::fm::CBlowFish`; its uses are
  confined to the GFX tree (header, `CBlowFish.cpp`, `CPFileManager` member
  and derive calls, `test_gfx_fm`).
- **No DllMain in an exe.** `DllMain.cpp` only fills the CmdLine path/exe
  buffers from `DllMain`, which a static build never runs. A
  `CmdLineBufferInit` static initializer now fills them at load (the shared
  build's `DllMain` repeats the idempotent fill), and `DllMain` itself is
  compiled only under `GFXFILEMANAGER_EXPORTS`.

Proof: release and debug presets build clean and `ctest` passes 5/5 in both
with no DLL beside any test binary (stale copies from earlier builds were
removed from the build tree first; the launcher selftest's standalone stub
copy also runs DLL-free). `verify_replacer_port.py` was retargeted from the
pre-merge `Replacer.exe` path to the merged binary (`--sro-replacer`) and no
longer stages a DLL into its sandbox client trees; every leg passes (SV.T
rewrite to 42, archive imports incl. the full-root Media leg, relaunch
marker), and the harness asserts no `GFXFileManager.dll` exists in the
client tree. A PE import-table scan of `Silkroad.exe`, `PK2ipinput.exe` and
all four test exes shows no `GFXFileManager.dll` import anywhere (the vendor
"Invalid Version(GFXFileManager.dll)" caption strings remain as text, by
design). Studio builds warning-free and `StudioSelftest` passes against the
shared build beside itself; its `ResolveDll` now returns the beside-exe path
unconditionally.

Deployed: `Silkroad.exe` 852,992 bytes, sha256
`57B3EE7A3B4E64B8072180BF636455FE95346012A6268D4D0EE01320BE67CC4E` (previous
build backed up outside the client folder). Live probe: with the client
folder's `GFXFileManager.dll` temporarily renamed away, the deployed exe
reached the "Silkroad Online Launcher" main window; the DLL was restored
byte-identical (pin `D20E5922...` unchanged) - it stays in the folder only
for the Python verifiers. Not proved here: a full live gateway patch cycle
with the deployed exe (the sandbox legs cover the write paths offline).
`verify_deploy.py` now reports a missing `Replacer.exe.vendor` instead of
failing on it (the file was transiently absent from the clean client during
this phase, then present again and matching its pin); a present copy must
still match.

**Post-deploy folder swap (external).** After the probe above, the client
folder's `GFXFileManager.dll` was replaced externally with the 2023 vendor
bytes (731,128 bytes, sha256 `FA2010D4...48B8`, the former
`GFXFileManage1.dll` content; that name and `Replacer.exe.vendor` are absent
again). The deployed launcher is unaffected - it loads no DLL at all, which
is the point of this phase - but the x64 Python verifiers that ctypes-load
the folder copy will now fail to load it until an x64 copy is beside the
archive again. The `verify_deploy.py`/`verify_docs.py` pins were updated to
the folder's current contents so the gates track the deliberate layout
instead of the superseded Phase 67 build.

## Phase 70: Start-button pack error - vendor reads fail on EOF-exact entries

Symptom: pressing Start showed the client dialog `false` /
`팩파일 일부를 읽을수 없다.` ("cannot read part of the pack file") and the
client never reached its window. Reproduced by launching the deployed exe,
clicking Start (id 1000): launcher exits 0, `sro_client.exe` spawns, vendor
error box appears. The launcher side is innocent (spawn args/cwd verified).

Evidence chain (32-bit vendor harness + logging shim DLL traced into the
client): the client loads the vendor `GFXFileManager.dll`, opens all five
packs, builds indexes, then reads `sv.t` from Media. With a capture error
handler both vendor DLL builds (458,752 and 731,128 bytes) fail that read
with the two vendor texts (`팩파일 일부를 읽을수 없다.` /
`파일읽기 실패! 파일이 손상 된듯하다.`, ctx `false` - the dialog caption).
Uppercase `SV.T` reads fine; other lowercase names
(`divisioninfo.txt`, `gateport.txt`) read fine both ways. All five archives
read 100% clean (117k files) through our bounds-checked reader, and the
stored entry name case is irrelevant (in-place rename test, restored).
The trigger is the entry ending exactly at EOF: `SV.T` was appended last
(position = filesize - 1024) when the editor saved version 4. Appending
8 KiB of trailing zeros to Media.pk2 makes the vendor read succeed in both
sequential and indexed modes, and the client's own `sv.t` read then
succeeds (shim trace). The same failure then surfaced for
`environment.ifo`/`object.ifo` in Data.pk2 via the `OpenArchive` bypass
path; padding Data.pk2 and Map.pk2 the same way lets the client load
through to its full 1024x768 window with zero error dialogs. The one
failed open in the whole trace, `resinfo\stringtext.txt` (absent from every
pack), is tolerated by this client build - no dialog once the EOF reads
succeed.

Fixes applied: 8 KiB zero padding appended to Media/Data/Map.pk2 in the
client folder (reversible by truncation to the recorded sizes), and
`CPFileManager::PadFileToPage()` now extends archives to a 4096 multiple
on close in read/write mode, matching the vendor writer (our fresh
archives previously ended unpadded; the vendor DLL could not even open
one, and can now open the padded fixture). Separate open quirk, not
pursued: the vendor DLL still cannot find the first payload entry of a
fresh our-written archive when it sits at offset 4096 instead of 2816.
Deployed launcher rebuilt with the fix: 852,992 bytes, sha256
`AA81FA187B7D9A14C2F23EAE86CC754C82AA099158514ED05052CD6C3269E4BC`.
