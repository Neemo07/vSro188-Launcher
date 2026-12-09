# vSro188 Launcher — one-exe Silkroad launcher

A clean C++20 / MSVC x64 rebuild of the vSRO 1.188 launcher, recovered from the
shipped 32-bit binary (`Silkroad.exe.c` is the Hex-Rays dump) and its network
library. It speaks the real gateway and patch protocol against a live server, so
the original binary can be replaced by this build.

## One executable: launcher + replacer + GFXFileManager built in

Everything the launcher needs runs from a single `Silkroad.exe`:

- **Launcher** — the MFC dialog set (main/config/division/article/download
  pages), gateway handshake, division selection, patch download with resume,
  and the Start handoff to `sro_client.exe`.
- **Replacer phase** — the vendor `Replacer.exe` updater (Replace.pk staging
  pipeline, `client.exe` removal, `SV.T` rewrite, archive imports) runs from
  the same binary, dispatched by `--sro-replacer` (or by renaming the exe to
  `Replacer.exe`). There is no separate helper exe to deploy.
- **GFXFileManager built in** — the PK2 packed-archive engine (Blowfish ECB,
  password `169841`), the Win32 filesystem backend, and the network backend
  are statically linked into the exe. **No `GFXFileManager.dll` is needed
  beside the launcher or in the game directory.** (The 32-bit game client
  `sro_client.exe` is a separate vendor binary and still loads its own
  `GFXFileManager.dll` from the game folder; that file is not ours to
  replace. The shared x64 build exists only for LauncherStudio and the
  Python tools, which load a copy beside themselves.)

Deploying is therefore one file: copy the built `Silkroad.exe` into the
client folder next to the `.pk2` archives. Companion tools (`PK2ipinput`,
`SroCfg`, LauncherStudio) are optional editors and are not part of the
deployed exe.

## Layout

| Path | Contents |
| --- | --- |
| `Silkroad/Launcher/app` | main dialog, config/division/article pages, patch UI, managers, resource loading |
| `Silkroad/Launcher/ui` | owned controls: image buttons, `CImgStaticWnd`, `CImgScrollBar`, progress bars |
| `Silkroad/Launcher/tests` | `launcher_selftest` (unit + `--make-svt` helper) |
| `Silkroad/Replacer/app` | x64 port of the vendor `Replacer.exe` helper (`sub_404680` / `sub_403980`) |
| `Silkroad/Replacer/tests` | `replacer_selftest` and the relaunch stub used by the sandbox verifier |
| `JMX_Library/clientframework/clientnet` | gateway client, message dispatch, file-transfer manager, Blowfish/zlib |
| `GFXFileManager_x64` | file-manager interface (pk2 + Win32 mounts): static build linked into the native exes, shared build for Studio/Python tools |
| `Silkroad/Pk2Tool` | x64 editor for the three launcher entries (Win32 window, `--dump`, `--restore`, `--rebuild`), port of `tools/pk2/pk2_editor.py` |
| `Silkroad/ConfigTool` | `SroCfg.exe`, editor for the two client config files beside `Silkroad.exe` (`silkcfg.dat`, `SilkRoadGlobal.ini`); window plus `--dump`/`--set`/`--restore` and INI container switches |
| `Silkroad/LauncherStudio` | .NET 8 WPF skin studio for the launcher assets (see `PRD.md`); build with `dotnet build Silkroad\LauncherStudio -c Release -warnaserror` |
| `native_map` | extracted maps: functions, RTTI, message ids, strings, resources |
| `native_match` | byte-exact native layouts and handlers for the shipped 32-bit binary (MSVC 8.0 lane) |
| `tools/re` | verifiers and one-off evidence tools |
| `tools/pk2` | Python reference editor (`pk2_editor.py`) and archive codecs (`pk2io.py`); the shipped editor is `Silkroad/Pk2Tool` |
| `task_plan.md`, `findings.md`, `HANDOFF.md`, `.todo.md` | plan with mechanical proofs, evidence notes, session handoff, open work |

## Build and test

```powershell
cmake --build --preset x64-release      # MSVC x64, /std:c++20, /W4 + promoted warnings
ctest --preset x64-release              # launcher selftest
```

Output: `build\x64-release\Silkroad\Launcher\app\Release\Silkroad.exe`.
The file manager is linked in statically, so no `GFXFileManager.dll` is
copied beside any native executable (the shared build is still produced at
`build\x64-release\GFXFileManager_x64\Release\GFXFileManager.dll` for
LauncherStudio and the Python tools, and is never deployed to the client).
The launcher-entry editor builds to
`build\x64-release\Silkroad\Pk2Tool\app\Release\PK2ipinput.exe` (file manager
built in as well). The client config editor builds to
`build\x64-release\Silkroad\ConfigTool\app\Release\SroCfg.exe`.

The unit test also generates version files for the patch pipeline:

```powershell
launcher_selftest.exe --make-svt 2 SV.T     # writes the Blowfish SV.T blob for version 2
```

## PNG alpha skins

The native launcher reads every asset either as BMP (the shipped `.dat`
payloads) or as PNG. For an asset named `<name>.dat` it resolves, in order:

1. `<clientRoot>\Launcher\<stem>.png` — a loose skin beside `Silkroad.exe`;
2. `Launcher\<stem>.png` inside `Media.pk2`;
3. `Launcher\<name>` — the native BMP entry.

PNG payloads are decoded through WIC to premultiplied BGRA and drawn with
`AlphaBlend` (`AC_SRC_ALPHA`), so soft edges and transparent areas composite
over the launcher background; BMPs keep the original `StretchBlt` path. Frame
strips and crops are sliced on the CPU, because copying a 32bpp DIB with
`BitBlt` discards the alpha bytes. Child controls repaint their parent
background slice over black before blending, so a translucent frame never
ghosts the previous text or plate. `launcher_selftest` covers the decode,
frame/crop slicing, resolution order and backdrop composition.

## Verifiers

Each script prints `0 failures` / `missing=0 mismatch=0` on success and exits
non-zero otherwise.

| Command | Proves |
| --- | --- |
| `python tools\re\verify_res.py` | 65 launcher resources (bitmaps, texts, cursors) resolve |
| `python tools\re\verify_dialogs.py` | 70 native dialog/event anchors |
| `python tools\re\verify_gateway.py` | 34 gateway-protocol anchors |
| `python tools\re\verify_pages.py` | runtime page layout, 0x471/0x470 page switching, option command |
| `python tools\re\verify_download.py` | download strip geometry, staging, the `ver %.3f` line, the `patch.dat` plate and the visible homepage button (client pixels vs GDI references) |
| `python tools\re\verify_article.py` | headline rows, captions, article page rendering |
| `python tools\re\verify_row_hover.py` | headline-row hover: `update_focus.dat` covers the pointer row, the caption survives, the background restores exactly, and only one row shows the plate |
| `python tools\re\verify_article_wire.py` | `0xA104` payload parsing (fixture) |
| `python tools\re\verify_patch_transfer.py` | patch transfer: optional `--run` executes a real patch, then compares every payload by SHA-256 and asserts a second launch does not re-patch |
| `python tools\re\probe_live_patch.py` | one live 2→1→2 patch run: stages the root file, captures `Replace.pk` and UI frames, checks START stays hidden while patching and returns after the relaunch, and checks all 60 patched files inside the pk2 archives |
| `python tools\re\verify_replacer.py` | relaunch argument list: drops the gateway, answers both prompts and checks the stub helper received the native argv |
| `python tools\re\verify_restart.py` | production relaunch: the shipped `Replacer.exe` restarts the launcher, and the relaunched client requests no patch |
| `python tools\re\verify_replacer_port.py` | sandbox run of the x64 helper: Replace.pk pipeline, native trailing-record skip, `client.exe` removal, `SV.T` rewrite, relaunch, and the pk2 archive-import leg |
| `python tools\re\probe_article_click.py` | clicks all four headline rows in a live launcher and fails if any click ends the process |
| `python tools\re\verify_replacer_resources.py` | the built helper carries the vendor dialog 100/102, string table 7, icon set and manifest byte for byte |
| `python tools\re\verify_patch_failure.py` | interrupted transfer reports `[Error Code(4)]` and the launcher exits |
| `python tools\re\verify_patch_resume.py` | abrupt close mid-transfer writes `TempPath\DNINF.dat`; the next launch of the same version skips every recorded file and only the unfinished payload is re-requested |
| `python tools\re\verify_agreement_gate.py` | switches the archive to the Taiwan service, drives dialog 197: the gate rejects OK while disabled or after declining, and only opens the launcher once the agree box is checked; the archive is restored byte-for-byte |
| `python tools\re\verify_launcher_texts.py` | every `UILM_MSG_*` key resolves and matches a native reference |

The launcher builds with `/MAP`, so `build/x64-release/Silkroad/Launcher/app/Release/Silkroad.map`
resolves any faulting RVA reported by Windows Error Reporting to a decorated symbol.

| `python tools\re\verify_support.py` | the mid-patch precondition both UI verifiers share (four-case truth table) |
| `python tools\re\verify_docs.py` | README lists every verifier and keeps the deployment hashes; `.todo.md` still parses |
| `python tools\re\verify_match_handlers.py` | compiled native handlers are byte-identical to `Silkroad.exe` (MSVC 8.0, `/O2 /GS-`; DIR32 IAT slots and REL32 call targets validated against their recorded addresses) |
| `python tools\re\verify_deploy.py` | built launcher/helper match the deployed copies; `GFXFileManager.dll` and the vendor backup untouched |
| `python tools\re\verify_launcher_specs.py` | all 66 live `launcher\refresources.txt` rows are applied, superseded, inert or retired, each with its source geometry or a native anchor; fails on drift, an unclassified row or a leftover `IEXPLORE` reference |
| `python tools\re\probe_progress.py` | injects synthetic `0x13F6` / `0x13F8` frames into a live launcher and measures both gauges and the file caption |
| `python tools\re\verify_divisioninfo.py` | `divisioninfo.txt` parsing |
| `python tools\re\verify_review_asset.py` | probes every pk2 for `Launcher\LauncherReview.dat`; absent means the native review page is dead code |
| `python tools\re\verify_pk2_editor.py` | the pk2 editors: encoder/decoder round-trips, malformed input is rejected, save/backup/restore work, shipped entries decode, `PK2ipinput --dump` matches Python and `--restore` reads a Python backup |
| `python tools\re\verify_pk2_gui.py` | `PK2ipinput` is a GUI-subsystem binary (PE subsystem 2, no console window) and its status line, numeric fields, division list and address list match the decoded archive |
| `python tools\re\verify_launcher_studio.py` | the WPF studio: zero-warning build, `StudioSelftest` (golden BMP vectors, slicing, conversion, project, editor, render, layout, pack), `--check` inventory, `--selfcheck`, `--packselfcheck`, `--render` pixel checks against the archive, the window smoke test, and a full-size copy pack + restore proof |
| `python tools\re\verify_pk2_real_copy.py` | full-size `Media.pk2` copy accepts edits and `PK2ipinput --restore` returns all three entries byte-for-byte |
| `python tools\re\verify_config_tool.py` | `SroCfg` and its selftest: `silkcfg.dat` decode/save/backup/restore against an independent Python decode of the same bytes, the encoded `SilkRoadGlobal.ini` container (rename, payload/trailer export and re-import, plain-text mode, refused malformed input), argument rejection, and the window showing the files it opened |
| `python tools\re\verify_launchframe_config.py` | `Media\resinfo\iflaunchframe.txt` exists, decodes as UTF-8, parses to article mode by default, carries every documented key with a resinfo-relative `picture_file`, and is absent from the live `Media.pk2` |

`verify_pk2_real_copy.py` needs about 850 MB of free disk space; it deletes its
copy even when a check fails.

`verify_pages.py` / `verify_article.py` need a client that is not mid-patch; when
one is, they print `SKIP: client is mid-patch ...` and exit `2`.

## PK2 launcher-entry editor

`Silkroad/Pk2Tool` ports `tools/pk2/pk2_editor.py` to C++20. The binary is
`PK2ipinput.exe`, a GUI-subsystem build, so double-clicking it opens the editor
window and no console. It edits only the three entries that decide what the
launcher shows and where it connects: `SV.T` (Blowfish client version),
`GATEPORT.TXT` and `DIVISIONINFO.TXT` (service byte, divisions, gateway
addresses). Every read and write goes through the built-in `GFXFileManager`
(interface `0x1007`, password `169841`), linked statically into the editor;
no DLL is needed beside the archive or the executable.

```powershell
PK2ipinput.exe --pk2 C:\path\to\Media.pk2      # window
PK2ipinput.exe --dump C:\path\to\Media.pk2     # JSON, same shape as the Python tool
PK2ipinput.exe --restore C:\path\to\Media.pk2  # put back the last backup
PK2ipinput.exe --rebuild C:\path\to\Media.pk2  # write Media.pk2.rebuilt
```

`--rebuild` writes a compacted copy with the canonical PK2 layout: header, all
directory blocks, then the file payloads. The source is only read, and the
output defaults to `<archive>.rebuilt`; `--out PATH` changes the destination and
`--password PASS` overrides the default `169841`. The report is JSON with the
file/folder counts and the before/after byte sizes. Rebuilding real `Media.pk2`
removes holes left by earlier edits and rewrites every entry in a deterministic
order, so the copy is usually smaller than the source.

The command-line forms attach to the calling shell so their report is visible;
scripts reading a pipe get the same text. Started from Explorer without
arguments, only the window appears. From PowerShell, pipe the report
(`PK2ipinput.exe --dump ... | Out-Host`) so the shell waits for the exit code.

Save backs the previous bytes up to `<archive>.launcher_entries.json` (the JSON
`--restore` and the Python tool read), then writes `SV.T` zero padded to the
native 1024-byte entry, an 8-byte `GATEPORT.TXT` and the exact
`DIVISIONINFO.TXT`, and decodes everything back through a fresh handle before it
reports success. The archive must not be held by a running launcher.

## Client config editor

`Silkroad/ConfigTool` builds `SroCfg.exe`, a standalone editor for the two
configuration files the client keeps beside `Silkroad.exe`. It is not part of
the launcher.

```powershell
SroCfg.exe                                        # window, executable's folder
SroCfg.exe --dir C:\path\to\Client --dump         # both files as JSON
SroCfg.exe --dir C:\path\to\Client --set width=1280 --set height=720
SroCfg.exe --dir C:\path\to\Client --restore      # put both .bak copies back
SroCfg.exe --ini C:\path\to\SilkRoadGlobal.ini    # one container as JSON
```

`silkcfg.dat` is fully decoded. The reader mirrors the launcher's
`sub_43B5C0`: format 1 reads 20 bytes (a second `u32` tag, width, height, four
tail bytes), formats 2 and 3 read 21 and 23 (version, width, height, five or
seven tail bytes), and anything past the read size is ignored. The writer always
emits the 23-byte format-3 image, forces `changed=1`, and resets the tail fields
that the format-1/2 readers never load to the values the client actually uses.
`--set` accepts `format version width height graphic brightness sound language
graphic2 graphic1_check`; out-of-range values, unknown keys and non-numeric
values are refused before the file is opened.

`SilkRoadGlobal.ini` in the shipped client is not plain text. It is a
self-describing container:

```
[payload 305 B][embedded name 19 B][trailer 64 B][magic1 nameLen trailerLen magic2]
```

The footer holds four little-endian `u32`s: `0x32812622`, the name length, the
trailer length and `0x32812621`. The name region is `SilkRoadGlobal.ini` plus a
NUL. No binary in the client folder references the file, so the payload cipher
is not recoverable from the shipped artifacts and this tool does not claim to
decode it. What it does offer: rename the embedded name, export and re-import
the payload and trailer byte-for-byte, replace the whole file with another
container or a plain-text INI, and edit a plain-text INI directly if a server
ships one. Any other layout is reported as `unknown` and refused rather than
guessed at.

Every save copies the previous bytes to `<file>.bak`, writes a temporary file
and moves it into place, re-reads the result, and puts the backup back if the
read-back does not match. `--restore` is a one-step undo, matching
`PK2ipinput`. Close the client first; a running `sro_client.exe` keeps
`silkcfg.dat` open.

## Launch frame content

The launcher reads `resinfo\iflaunchframe.txt` from `Media.pk2` and uses it to
replace the article page with a video or a clickable picture. The file is
optional; without it the native article window and its news headlines stay
exactly as they are.

The repo ships a ready-to-edit copy at `Media\resinfo\iflaunchframe.txt`. It can
be installed two ways:

- **packed** — write it into `Media.pk2` as `resinfo\iflaunchframe.txt`
  (`python tools\pk2\pk2_editor.py` or any pk2 editor). This is the server
  channel and works without touching the client folder.
- **loose** — drop the same path beside `Silkroad.exe`
  (`<client>\Media\resinfo\iflaunchframe.txt`) and skip repacking. The launcher
  falls back to this copy only when `Media.pk2` has no such entry, so a packed
  file always wins.

```
youtube=true
picture=false
youtube_url=https://www.youtube.com/watch?v=aqz-KE-bpKQ
picture_url=https://example.com/news
picture_file=banner.png
```

Keys are case-insensitive. Booleans accept `true/false`, `1/0`, `yes/no` and
`on/off`; blank lines, `#`/`;` comments and unknown keys are ignored. The two
modes are independent and mutually exclusive: a file that enables both falls
back to article mode, as does an unreadable file, an invalid YouTube URL or a
picture that cannot be loaded. YouTube watch, `youtu.be`, shorts, embed and live
URLs all normalize to `https://www.youtube.com/embed/<id>`.

`picture_file` is resolved relative to `resinfo` unless it is an absolute path.
BMP and PNG payloads use the same loader as the launcher assets. Clicking the
picture opens `picture_url` with the default browser. Both replacement modes
hide the four headline statics and show the frame page immediately; late
gateway article messages are ignored while a replacement mode is active.

The launcher assets are 8-bit paletted BMPs, and the picture is scaled to fit
the page. Scaling such a bitmap needs `HALFTONE`, because GDI's default
`BLACKONWHITE` stretch mode blends palette *indices* rather than colours and
turns a shrunk picture into noise; `CDIB::DrawPart` selects `HALFTONE` for
paletted sources and restores the DC state afterwards.

YouTube playback needs the WebView2 runtime. The launcher embeds the video in
a child window and presents no browser chrome. If the runtime or controller
cannot be created, the launcher opens the configured video in the default
browser instead. The article frame is hit-tested as a normal client area in
these modes so clicks reach the player or the picture; the rest of the launcher
remains draggable as before.

## Launcher Studio (WPF skin designer)

`Silkroad/LauncherStudio` is a .NET 8 WPF application for designing launcher
skins: it imports the `Launcher\*.dat` BMP assets from `Media.pk2`, lets you
replace them with converted images, previews the result with the native spec
geometry, and packs the changed entries back through the shared-build
`GFXFileManager.dll` loaded from beside the studio executable (the one
consumer that still loads it at run time). The Layout mode is an interactive editor over the same
render: drag objects to move them, drag the 8 handles to resize, add or delete
objects (Start/Exit/Movie/Guide/Option/Home buttons, gauges, backgrounds, any
archive asset), set a custom launcher canvas size, and import or save
`refresources.txt` spec files. Projects (`.lstudio.json`, schema v2) store the
canvas, pages and placed objects alongside the asset edits; version 1 projects
load with the native layout. `PRD.md` holds the requirements; phases and
proofs land in `task_plan.md` as they are built.
`LauncherStudio.exe --check <archive>` prints the machine-readable asset
inventory the verifiers use, `--selfcheck <archive>` proves the import pipeline
headlessly (a synthetic edit to `start.dat` must keep the native size, bpp,
palette and frame layout), `--packselfcheck` proves the pack path end to end
(backup, write, fresh-handle verify, restore), and
`--render <archive> out.bmp [main|download|division] [variant] [percent]`
writes the mock as a BMP for pixel checks, and `--apply <project> <archive>` /
`--restore <archive>` pack a saved project into an archive headlessly (with the
same backup and verify path) and put the backup back. The window packs edited
assets with a backup, restores the backup and exports the asset folder.

## Replacer helper

`Silkroad/Replacer` is the x64 port of the vendor updater the launcher starts
after a gateway-select retry. It keeps the native contract: the four-token
command line (`Silkroad.exe <moduleBase> <version> <clientDir>`), the
`Replace.pk` staging pipeline, `client.exe` removal, the 1024-byte Blowfish
`SV.T` rewrite through the built-in `GFXFileManager` and the launcher relaunch.

The UI is the vendor UI: dialog 102 (progress bar, 100 ms timer that runs the
update on its first tick), dialog 100 (`Replacer 정보` About box), the About
system-menu entry from string table 7 and the icon set. Those resources are
extracted byte for byte into `Replacer.res`:

```powershell
python tools\re\extract_replacer_resources.py   # refresh Replacer.res from the vendor
python tools\re\verify_replacer_resources.py    # linked build still matches the vendor
python tools\re\verify_replacer_port.py         # throwaway client tree; live files untouched
```

Output: `build\x64-release\Silkroad\Replacer\app\Release\Replacer.exe`.

The vendor `Replacer.exe` was 32-bit while the client carries a 64-bit
`GFXFileManager.dll`, so the vendor helper could not complete its `SV.T` step.
The x64 port is now deployed as `C:\Users\ImPro\Downloads\Client\Replacer.exe`
(sha256 `D1ABE2D1FC530D315757005484F7B7EF386CE1D80372DC0FB521B4FCC24C540C`,
258,048 bytes);
the original vendor binary is kept beside it as `Replacer.exe.vendor`
(sha256 `B568F2058E8F317E96514FBFC58EE33618C9245B89C350065FF2961D3E52E9BF`).
`verify_restart.py` proves the live path: both retry prompts, the helper
starting the launcher again and the relaunched client requesting no patch.
`verify_replacer_port.py` also feeds the helper a manifest written by the
launcher's own `WriteReplacePackage` (`launcher_selftest --make-replace-pk`), so
the patch handoff is proven writer to reader in a throwaway tree.

Unlike the vendor helper, the port imports archive-backed payloads into the
pk2 containers: the launcher stages every non-packed file under
`TempPath\<relative path>` and records its path in `Replace.pk`; the helper
routes each record whose first path component matches `Data/Media/Music/
Particles/Map` into the matching `<Component>.pk2` through the built-in
`GFXFileManager` (mode 1, 0x1007, password `169841`), moves the rest loose,
and prunes the empty staging tree afterwards. `sro_client.exe` stays loose and
the packed `SV.T` entry is written into `Media.pk2` as before.

The complete vendor decompilation lives in `Replacer.full.c` (Hex-Rays 9.1,
1880/1881 functions in address order; `ExFilterRethrow` @ 0x428735 is an
assembly-only CRT helper). `Replacer.exe.c` keeps the annotated subset used
for the port.

## PK2 launcher-entry editor

`tools/pk2/pk2_editor.py` edits only `SV.T`, `GATEPORT.TXT` and
`DIVISIONINFO.TXT` inside a `.pk2`. It uses `GFXFileManager.dll` from the
archive folder or `C:\Users\ImPro\Downloads\Client`; close the launcher before
saving because read mode shares the archive lock.

```powershell
python tools\pk2\pk2_editor.py                         # window
python tools\pk2\pk2_editor.py --pk2 <Media.pk2 path>  # open a specific archive
python tools\pk2\pk2_editor.py --dump <Media.pk2 path> # print the entries as JSON
python tools\pk2\pk2_editor.py --restore <path>        # undo the last save
```

Each save writes the previous three entries to
`<archive>.launcher_entries.json` beside the archive and reads them back
through a fresh handle. `--restore` puts those bytes back.

### Root directory repair

The old helper's root-level import raced the archive growth: `Create` reserved
the data offset before the folder block was appended, so the payload overwrote
the new chained block's first slot and left one 88-byte non-ASCII name. The
shipped `delete` refuses that entry, so `tools/re/repair_media_root.py`
edits the block directly: it decrypts the 2560-byte chain block with the PK2
Blowfish key (`169841` XOR `03 F8 E4 44 88 99 3F 64 FE 35`), shifts the valid
entries left, writes the block back and verifies the listing plus `SV.T` and one
payload through `GFXFileManager.dll`.

```powershell
python tools\re\repair_media_root.py    # idempotent; prints "chain block already clean"
```

Both directory blocks are saved as `Media.rootblock.bak` / `Media.chainblock.bak`
under `evidence/live-patch-20261201` before any write. New imports use the
`Pk2Import` helper, which pre-grows the directory area so this cannot recur.

## Native matching lane (MSVC 8.0)

`native_match/` reconstructs the shipped 32-bit launcher byte for byte with the
compiler that built it: VS2005, linker 8.0, compiler `14.00.50727.762` for x86,
`/O2 /GS-`. Two translation units are compiled:

- `native_match/launcher_handlers.cpp` needs no SDK headers; `context.h`
  declares the imports and the native field offsets (`CWnd::m_hWnd` +0x20,
  `CImgStaticWnd::m_hCursor` +0xa4, `m_selected` +0xd2).
- `native_match/mfc_handlers.cpp` includes the real VS2005 MFC headers
  (`/D_MBCS /D_WINDOWS /EHsc /GS`) because `WM_PAINT`, `OnMouseMove` and the
  toolbar handlers are mostly inlined `CDC` / `CString` code. `mfc_context.h`
  mirrors `CImgStaticWnd` on a real `CStatic` and `CToolBarButton` on a real
  `CButton`, with a static size assertion on the 0xac-byte button layout.

```powershell
python tools\re\verify_match_handlers.py
```

The verifier compiles both files, parses the COFF objects and compares every
function with `Silkroad.exe` at its message-map address. Three kinds of four-byte
field may differ, and each is checked against the recorded target rather than
masked blindly:

- a DIR32 slot in `call dword ptr [__imp_...]` — the object leaves it zero and
  the image holds the resolved IAT address;
- a DIR32 slot in a `mov ecx, dword ptr [...]` global load — the object leaves it
  zero and the image holds the data address (`0x4CB03C`, `g_toolBarManager`);
- a REL32 displacement in an external `call` — the object leaves it zero and
  the image holds the displacement to the callee.

Current matches (14/14, 0 failures): `CImgStaticWnd` `0x444D40` (0x464, 29
bytes), `0x444E20` (`WM_CLOSE`, 67 bytes), `0x444A20` (`WM_SETCURSOR`, 21),
`0x444A40` (0xBC19, 11), `0x444B60` (0x1, 8), `0x444D00` (0xBD11, 60),
`0x444B70` (0x200, 124), and `CToolBarButton` `0x454CF0` (`WM_SETCURSOR`, 18),
`0x454F00` (0xBD11, 17), `0x454F20` (`WM_MOUSEMOVE`, 71), `0x454F70`
(`WM_MOUSELEAVE`, 26), `0x454F90` (`WM_MOUSEHOVER`, 26), `0x454FB0`
(`WM_CLOSE`, 24) and `0x455220` (`WM_CREATE`, 39).
`evidence/matching-handlers/report.json` records the compiler banner, the image
hash, every IAT, data and call target and each per-function result.

`0x444E20` matched exactly once the two `CDC` argument setups were expressed as
the vendor wrote them, including the duplicated `m_dc1.DeleteDC()` that the
source keeps on purpose.

`0x444E80` (`WM_PAINT`) is a documented semantic match only: 787 object bytes
against 772 native, identical instruction flow and call targets, with a 15-byte
scheduler delta around the `CDC`/`CString` temporaries. It is reconstructed in
`mfc_handlers.cpp` and deliberately not entered in the verifier.

`0x454F20` needs member assignment, not a braced initializer: the vendor fills
`TRACKMOUSEEVENT` as `cbSize`, `hwndTrack`, `dwFlags`, `dwHoverTime`, while
MSVC 8 sorts a braced initializer by declaration. Both forms are semantically
identical; only the store sequence picks up the native bytes.

The decomp.anything / WSL 2 matching workbench was not installed: the system
drive had 0.29 GB free and the Debian image plus toolchain needs roughly 3 GB.
This lane uses the bundled Horus-Decompiler guides with the local VS2005 tools
instead. `cl.exe` needs
`...\Microsoft Visual Studio 8\Common7\IDE` on `PATH` for `mspdb80.dll` (without
it the compiler exits `0xC0000135`); the verifier sets that itself.

## Deployment rules

- Deploy only to `C:\Users\ImPro\Downloads\Client\Silkroad.exe`
  (current merged build `F2ECD197DB0F8E7F1A26DCF28583683C99A873E3E2B842DED5FA7D93A70959C3`,
  852,992 bytes). There is no separate `Replacer.exe` anymore: the updater
  phase runs from this same binary (`--sro-replacer` dispatch in
  `BSClientApp.cpp`), and a stale deployed `Replacer.exe` beside it is ignored.
- The launcher no longer uses or deploys `GFXFileManager.dll`: Phase 69 links
  the same sources in statically, so the exe runs with no DLL beside it and
  none in the game directory, whatever copy sits there. (The Phase 67 build
  was sha256 `D20E592297A5CA10EEA0C12FA74DAD945E5B7BE6314E76D41DF7CF236C3D8A1D`;
  the folder's copy was later replaced externally, currently the 458,752-byte
  vendor build, sha256
  `B0BDF805E4F4970B25BEAA06091BE8B6AD2EA57A49F30826F815B97FACB9BCF5`.)
  The Python verifiers/tools still load a DLL by that path, so they need an
  x64 copy beside the archive; keep the pin in `tools\re\verify_deploy.py`
  and `tools\re\verify_docs.py` in step with the folder. The vendor
  `Replacer.exe.vendor` and the x86 `GFXFileManage1.dll` are never overwritten
  by our builds.
- `silkcfg.dat` (23 bytes, sha256 `07E1DEB2…9B779B`) must be restored after any
  probe that commits configuration.
- Probing uses a copy named `Silkroad_probe.exe` in the client folder; delete it
  afterwards.

## Patch pipeline (vSRO server side)

The launcher asks the gateway whether module 9 (`SR_Client`) is current. The
decision uses both `_ModuleVersion` and `LastFullVersion_SR_Client`, so bump them
together — raising only the module version produces **no patch reply at all**.

1. Put the new files under `Patch_Internal\` (relative paths mirror the client).
2. `SRO_VT_ACCOUNT`: raise `_ModuleVersion.nVersion` for `nModuleID = 9`.
3. `Server.cfg` → `GatewayServer` → `LastFullVersion_SR_Client` = previous version.
4. Add one `_ModuleVersionFile` row per file (`szFilename`, `szPath`, `nFileSize`,
   `nToBePacked = 0` for loose files).
5. Regenerate the client version file, otherwise updated clients re-patch on
   every start:
   ```powershell
   launcher_selftest.exe --make-svt <version> SV.T
   ```
   compress it as `[u32 uncompressedSize][zlib stream]` into
   `download_files\9_<version>\media\sv.t`, and add a packed record
   (`szFilename = SV.T`, `szPath = Media`, `nToBePacked = 1`). The patcher writes
   it straight into `Media.pk2`, and the launcher then reports the new version.
6. Restart `DownloadServer.exe` (it loads `download_files` at start), then
   `GatewayServer.exe`.
7. Verify: copy the build to `Silkroad_probe.exe` and run
   `python tools\re\verify_patch_transfer.py --run`.

## Troubleshooting

- **First launch right after a gateway restart transfers nothing.** The patch
  reply is missed; the next start works. `verify_patch_transfer.py` retries the
  launch for this reason.
- **Launcher shows an error instead of its pages.** It is inside the patch flow
  (a `TempPath` folder appears in the client root) — finish one run.
- **No patch despite new rows.** `LastFullVersion_SR_Client` was not raised, or
  the services were not restarted after the DB change.

## Status

Phases 1–30 are complete and proven. Phase 31 is complete except T31.5, which
stays open: the gateway advertises module-9 version 3 while a controlled
version-2 transfer needs those rows removed and the services restarted, and
`Patch_Internal` holds only the two version-3 files. The launcher rebuild, the
PK2 editor and the live patch flow are verified against the serving gateway.
The deployed `Media.pk2` currently carries `SV.T` version 4 (Phase 70); earlier,
all 60 version-2 payloads were
decoded in memory and matched the deployed client byte for byte (`rows=60
checked=60 missing=0 mismatch=0 decoded=34.4MB`), and a verification start that
touched `sro_client.exe` and `silkcfg.dat` was repaired from the served payload
and the protected blob. There is one deployed binary now: `Silkroad.exe`
`F2ECD197…A70959C3` (launcher + replacer phase + built-in GFXFileManager,
English error dialogs since Phase 71). Notes on the
headline-row id collision, the headline-row hover plate, the START lifecycle, the `sub_40BB50` notification rule, the pk2
import design, the patch-window paint, the live timeline, the per-chunk download
progress, the default-browser launch, the 66-row spec audit and the MSVC 8.0
matching lane are recorded in `findings.md`; `.todo.md` has no open requirements.
