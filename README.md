# Silkroad Launcher — reconstructed from `Silkroad.exe`

A clean C++20 / MSVC x64 rebuild of the vSRO 1.188 launcher, recovered from the
shipped 32-bit binary (`Silkroad.exe.c` is the Hex-Rays dump) and its network
library. It speaks the real gateway and patch protocol against a live server, so
the original binary can be replaced by this build.

## Layout

| Path | Contents |
| --- | --- |
| `Silkroad/Launcher/app` | main dialog, config/division/article pages, patch UI, managers, resource loading |
| `Silkroad/Launcher/ui` | owned controls: image buttons, `CImgStaticWnd`, `CImgScrollBar`, progress bars |
| `Silkroad/Launcher/tests` | `launcher_selftest` (unit + `--make-svt` helper) |
| `Silkroad/Replacer/app` | x64 port of the vendor `Replacer.exe` helper (`sub_404680` / `sub_403980`) |
| `Silkroad/Replacer/tests` | `replacer_selftest` and the relaunch stub used by the sandbox verifier |
| `JMX_Library/clientframework/clientnet` | gateway client, message dispatch, file-transfer manager, Blowfish/zlib |
| `GFXFileManager_x64` | x64 build of the shipped file-manager interface (pk2 + Win32 mounts) |
| `native_map` | extracted maps: functions, RTTI, message ids, strings, resources |
| `native_match` | byte-exact native layouts and handlers for the shipped 32-bit binary (MSVC 8.0 lane) |
| `tools/re` | verifiers and one-off evidence tools |
| `tools/pk2` | `pk2_editor.py` (window for the three launcher entries) and `pk2io.py` (archive access, SV.T / DIVISIONINFO.TXT / GATEPORT.TXT codecs) |
| `task_plan.md`, `findings.md`, `HANDOFF.md`, `.todo.md` | plan with mechanical proofs, evidence notes, session handoff, open work |

## Build and test

```powershell
cmake --build --preset x64-release      # MSVC x64, /std:c++20, /W4 + promoted warnings
ctest --preset x64-release              # launcher selftest
```

Output: `build\x64-release\Silkroad\Launcher\app\Release\Silkroad.exe`
(and `GFXFileManager.dll`, copied next to the test binary by the test target).

The unit test also generates version files for the patch pipeline:

```powershell
launcher_selftest.exe --make-svt 2 SV.T     # writes the Blowfish SV.T blob for version 2
```

## Verifiers

Each script prints `0 failures` / `missing=0 mismatch=0` on success and exits
non-zero otherwise.

| Command | Proves |
| --- | --- |
| `python tools\re\verify_res.py` | 65 launcher resources (bitmaps, texts, cursors) resolve |
| `python tools\re\verify_dialogs.py` | 70 native dialog/event anchors |
| `python tools\re\verify_gateway.py` | 34 gateway-protocol anchors |
| `python tools\re\verify_pages.py` | runtime page layout, 0x471/0x470 page switching, option command |
| `python tools\re\verify_download.py` | download strip geometry, staging, the `ver %.3f` line and the `patch.dat` plate (client pixels vs a GDI reference) |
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
| `python tools\re\verify_launcher_texts.py` | every `UILM_MSG_*` key resolves and matches a native reference |

The launcher builds with `/MAP`, so `build/x64-release/Silkroad/Launcher/app/Release/Silkroad.map`
resolves any faulting RVA reported by Windows Error Reporting to a decorated symbol.

| `python tools\re\verify_support.py` | the mid-patch precondition both UI verifiers share (four-case truth table) |
| `python tools\re\verify_docs.py` | README lists every verifier and keeps the deployment hashes; `.todo.md` still parses |
| `python tools\re\verify_match_handlers.py` | compiled native handlers are byte-identical to `Silkroad.exe` (MSVC 8.0, `/O2 /GS-`; DIR32 IAT slots and REL32 call targets validated against their recorded addresses) |
| `python tools\re\verify_deploy.py` | built launcher/helper match the deployed copies; `GFXFileManager.dll` and the vendor backup untouched |
| `python tools\re\verify_divisioninfo.py` | `divisioninfo.txt` parsing |
| `python tools\re\verify_review_asset.py` | probes every pk2 for `Launcher\LauncherReview.dat`; absent means the native review page is dead code |
| `python tools\re\verify_pk2_editor.py` | the pk2 editor: encoder/decoder round-trips, malformed input is rejected, save/backup/restore work, shipped entries decode |
| `python tools\re\verify_pk2_real_copy.py` | full-size `Media.pk2` copy accepts edits and `--restore` returns all three entries byte-for-byte |

`verify_pk2_real_copy.py` needs about 850 MB of free disk space; it deletes its
copy even when a check fails.

`verify_pages.py` / `verify_article.py` need a client that is not mid-patch; when
one is, they print `SKIP: client is mid-patch ...` and exit `2`.

## Replacer helper

`Silkroad/Replacer` is the x64 port of the vendor updater the launcher starts
after a gateway-select retry. It keeps the native contract: the four-token
command line (`Silkroad.exe <moduleBase> <version> <clientDir>`), the
`Replace.pk` staging pipeline, `client.exe` removal, the 1024-byte Blowfish
`SV.T` rewrite through `GFXFileManager.dll` and the launcher relaunch.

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
(sha256 `E1E5B7A40D30AE66CB0D4D7D19947E455F65539D8BFD7E77EE5F6B4023348CF3`,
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
Particles/Map` into the matching `<Component>.pk2` through
`GFXFileManager.dll` (mode 1, 0x1007, password `169841`), moves the rest loose,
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
`/O2 /GS-`. The translation units need no SDK headers; `native_match/context.h`
declares the imports and the native field offsets (`CWnd::m_hWnd` +0x20,
`CImgStaticWnd::m_hCursor` +0xa4, `m_selected` +0xd2).

```powershell
python tools\re\verify_match_handlers.py
```

The verifier compiles the file, parses the COFF object and compares every
function with `Silkroad.exe` at its message-map address. Two kinds of four-byte
field may differ, and both are checked against the recorded target rather than
masked blindly:

- a DIR32 slot in `call dword ptr [__imp_...]` — the object leaves it zero and
  the image holds the resolved IAT address;
- a REL32 displacement in an external `call` — the object leaves it zero and
  the image holds the displacement to the callee.

Current matches (6/6): `0x444D40` (0x464, 29 bytes), `0x444A20`
(`WM_SETCURSOR`, 21 bytes), `0x444A40` (0xBC19, 11 bytes), `0x444B60` (0x1,
8 bytes), `0x444D00` (0xBD11, 60 bytes) and `0x444B70` (0x200, 124 bytes).
`evidence/matching-handlers/report.json` records the compiler banner, the image
hash, every IAT and call target and each per-function result.

`0x444E20` (message `0x10`, 67 bytes) is instruction-identical but parked: the
vendor build schedules the two `CDC` argument setups into different registers,
so eight bytes differ under every source formulation and optimisation flag
tried. `0x444E80` (`WM_PAINT`, 512+ bytes, SEH) is the only unclaimed entry.

The decomp.anything / WSL 2 matching workbench was not installed: the system
drive had 0.29 GB free and the Debian image plus toolchain needs roughly 3 GB.
This lane uses the bundled Horus-Decompiler guides with the local VS2005 tools
instead. `cl.exe` needs
`...\Microsoft Visual Studio 8\Common7\IDE` on `PATH` for `mspdb80.dll` (without
it the compiler exits `0xC0000135`); the verifier sets that itself.

## Deployment rules

- Deploy only to `C:\Users\ImPro\Downloads\Client\Silkroad.exe`
  (current build `19A55889F750A1ADCF59950F7F36AAA44B984A93C5A7BC2F809EC4B7BEBB949F`,
  533,504 bytes) and `...\Replacer.exe`
  (`E1E5B7A40D30AE66CB0D4D7D19947E455F65539D8BFD7E77EE5F6B4023348CF3`,
  258,048 bytes).
- Never overwrite `GFXFileManager.dll`
  (sha256 `E5943B31543BA496D21B3093BFC838DCFB665AE5DCF82BAEFACA64AD6EE133DC`).
- `silkcfg.dat` (23 bytes, sha256 `B0D83206…121D08`) must be restored after any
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

Phases 1–30 are complete and proven (101/101 plan tasks proven, `plan.py verify`
clean). The launcher rebuild, the PK2 editor and the live patch flow are
verified against the serving gateway. The client ends at `SV.T` version 2,
`verify_patch_transfer.py --final` matches all 60 patched files inside the pk2
archives, and the deployed binaries are the launcher
`19A55889…7BEBB949F` and the helper `E1E5B7A4…23348CF3`. Notes on the
headline-row id collision, the headline-row hover plate, the START lifecycle,
the `sub_40BB50` notification rule, the pk2 import design, the patch-window
paint, the live timeline and the MSVC 8.0 matching lane are recorded in
`findings.md`; `.todo.md` has no open requirements.
