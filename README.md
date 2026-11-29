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
| `JMX_Library/clientframework/clientnet` | gateway client, message dispatch, file-transfer manager, Blowfish/zlib |
| `GFXFileManager_x64` | x64 build of the shipped file-manager interface (pk2 + Win32 mounts) |
| `native_map` | extracted maps: functions, RTTI, message ids, strings, resources |
| `tools/re` | verifiers and one-off evidence tools |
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
| `python tools\re\verify_download.py` | download strip geometry and staging |
| `python tools\re\verify_article.py` | headline rows, captions, article page rendering |
| `python tools\re\verify_article_wire.py` | `0xA104` payload parsing (fixture) |
| `python tools\re\verify_patch_transfer.py` | patch transfer: optional `--run` executes a real patch, then compares every payload by SHA-256 and asserts a second launch does not re-patch |
| `python tools\re\verify_replacer.py` | relaunch argument list: drops the gateway, answers both prompts and checks the stub helper received the native argv |
| `python tools\re\verify_restart.py` | production relaunch: the shipped `Replacer.exe` restarts the launcher, and the relaunched client requests no patch |
| `python tools\re\verify_patch_failure.py` | interrupted transfer reports `[Error Code(4)]` and the launcher exits |
| `python tools\re\verify_launcher_texts.py` | every `UILM_MSG_*` key resolves and matches a native reference |

The launcher builds with `/MAP`, so `build/x64-release/Silkroad/Launcher/app/Release/Silkroad.map`
resolves any faulting RVA reported by Windows Error Reporting to a decorated symbol.

| `python tools\re\verify_support.py` | the mid-patch precondition both UI verifiers share (four-case truth table) |
| `python tools\re\verify_docs.py` | README lists every verifier and keeps the deployment hashes; `.todo.md` still parses |
| `python tools\re\verify_deploy.py` | built binary == deployed binary, `GFXFileManager.dll` untouched |
| `python tools\re\verify_divisioninfo.py` | `divisioninfo.txt` parsing |
| `python tools\re\verify_review_asset.py` | probes every pk2 for `Launcher\LauncherReview.dat`; absent means the native review page is dead code |

`verify_pages.py` / `verify_article.py` need a client that is not mid-patch; when
one is, they print `SKIP: client is mid-patch ...` and exit `2`.

## Deployment rules

- Deploy only to `C:\Users\ImPro\Downloads\Client\Silkroad.exe`.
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

Phases 1–13 are complete and proven (50/50 plan tasks). Known gaps — the
review/guide/movie pages (their `LauncherReview.dat` asset is absent from
`Media.pk2`), the untested `0x6004` resume path, and one unexercised verifier
branch — are recorded in `findings.md`; open work lives in `.todo.md`.
