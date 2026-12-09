# Task Plan

## Goal
Reconstruct the remaining launcher fidelity gaps from the authoritative Hex-Rays dump and native message maps: config dialog, division/article/download dialogs, gateway/event flow, and guide/movie behavior, while preserving the existing strict x64 build and deployed-client integrity.

## Phase 1: Reconstruct CConfigWindow natively
- [x] T1.1 Decode native config control creation and drawing anchors | accept: exact recoverable specs, rects, assets, and translated keys recorded in findings.md
- [x] T1.2 Replace text config with native binary silkcfg.dat layout and committed parent message | accept: CConfigWindow reads/writes 23-byte format and posts WM_USER+0x470, wParam=2
- [x] T1.3 Build dynamic asset-backed config controls and native text rendering | accept: controls at captured rects, asset images loaded, zero warnings in strict build
- [x] T1.4 Verify config build/tests/resource integrity | accept: `cmake --build --preset x64-release --clean-first`, `ctest --preset x64-release`, `python tools\re\verify_res.py` all pass

## Phase 2: Align remaining dialogs
- [x] T2.1 Fix CDivisionWindow message map and native list/destroy behavior | accept: WM_USER+0x464 and WM_USER+0xBD0 handlers plus native destroy semantics
- [x] T2.2 Align CArticleWindow and CDownloadWindow with native message maps | accept: WM_SETCURSOR/WM_TIMER/WM_LBUTTONDOWN/WM_COMMAND and WM_PAINT/WM_DESTROY behavior implemented
- [x] T2.3 Verify dialog build/tests | accept: strict build and ctest pass

## Phase 3: Launcher event flow
- [x] T3.1 Decode native CBSClientDlg message map and handler bodies | accept: handlers 5104-5115, 2024, 1135-1137, 0x470, and guide/movie/home-page routes recorded
- [x] T3.2 Implement event flow and config commit handling in CBSClientDlg | accept: message-map entries added and no speculative dialogs fabricated
- [x] T3.3 Final build, tests, resources, deployment, and hash verification | accept: build/ctest/verify_res pass, deploy to Downloads\Client\Silkroad.exe, GFXFileManager hash unchanged

## Phase 4: Evidence-backed limits
- [x] T4.1 Verify missing assets and text source remain absent | accept: PK2 probe confirms LauncherReview.dat is missing while division assets and textuisystem.txt are present
- [x] T4.2 Record unresolved visible-content gaps in findings and handoff | accept: findings.md records evidence-backed blockers and no fabricated UI

## Phase 5: Gateway handshake
- [x] T5.1 Decode SV.T/GATEPORT.TXT loading and gateway startup path | accept: sub_439AD0 field offsets, sub_438CA0/sub_439000 startup call, and 0x13F1..0x13FB handler bodies recorded in findings.md
- [x] T5.2 Implement native startup validation and version/port decode | accept: UILM_MSG_FAILED_LOAD_VERSION and UILM_MSG_FAILED_LOAD_CONNECT_PORT paths plus SV.T unit test
- [x] T5.3 Wire CClientNet gateway connection into CBSClientDlg | accept: StartupAndConnect called with "SR_Client", SV.T version, GATEPORT.TXT port, division channels; failure shows UILM_MSG_GATEWAY_NOT_IN_SERVICE / UILM_MSG_FAILED_INIT_NETENGINE
- [x] T5.4 Map native client notifications 0x13F0..0x13FB | accept: message map matches native ids, download/patch messages drive CDownloadWindow, 0x7E8 starts the handshake
- [x] T5.5 Verify gateway handshake, tests, resources, and deployment | accept: live TCP session to GATEPORT.TXT host, ctest 2/2, verify_res 65/65, deployed Silkroad.exe hash recorded

## Phase 6: Native child pages and input routing
- [x] T6.1 Decode the persistent option/article child pages and page-switch anchors | accept: sub_434590/sub_4346C0/sub_434A30/sub_434670/sub_434B80/sub_433750/sub_434550 bodies recorded in findings.md
- [x] T6.2 Implement the persistent pages and the native page messages | accept: both pages created hidden at (15,99,332x231), WM_USER+0x46F/0x470/0x471 route to ShowPage/HidePage, command 1006 shows the option page after reloading silkcfg.dat
- [x] T6.3 Implement native window identity and input routing | accept: caption "Silkroad Online Launcher", WM_NCHITTEST returns HTCLIENT, wheel forwarded to the article page
- [x] T6.4 Verify pages, build, tests, resources, and deployment | accept: verify_pages.py passes, ctest 2/2, verify_res 65/65, verify_deploy.py clean with the new hash

## Phase 7: Native download strip
- [x] T7.1 Decode the patch strip anchors | accept: sub_43E8D0/sub_441020/sub_440EC0/sub_440B80/sub_445A00/sub_445E00/sub_441060/sub_43E740/sub_440380/sub_43F9A0 behavior recorded in findings.md
- [x] T7.2 Implement the spec-2 strip and its two gauges | accept: CDownloadWindow moves to (0,376,700,43), paints bitmap_g.dat, hosts CProgress children 145/146 at specs 7/8 with gauge.dat
- [x] T7.3 Implement the native gauge paint and progress routing | accept: CProgress draws black cell + stretched gauge + centred caption, 0x13F5/0x13F6/0x13F7/0x13F8 update it
- [x] T7.4 Verify the strip, build, tests, resources, and deployment | accept: verify_download.py passes, ctest 2/2, verify_res 65/65, verify_deploy.py clean with the new hash

## Phase 8: Headline rows and article fill (0x13F4)
- [x] T8.1 Decode the spec-5 headline list and selection protocol | accept: sub_44C7C0/sub_44C4A0/sub_444E80/sub_44BEE0/sub_44C910/sub_444D00/sub_434AD0 behavior and the raw message-id convention recorded in findings.md
- [x] T8.2 Implement the four headline rows | accept: CBSClientDlg creates four hidden CImgStaticWnd rows at spec 5 (17,21,332,17) stride 18 with the bg_N slice and update_select.dat plate
- [x] T8.3 Route 0x13F4, 0x471 and the row selection message | accept: 0x13F4 fills "%d.%d %s" captions, shows page 1 and selects row 0; 0x471 selects the clicked row; all launcher notifications use the raw native ids
- [x] T8.4 Verify the rows, build, tests, resources, and deployment | accept: verify_article.py passes, ctest 2/2, verify_res 65/65, verify_dialogs 70/70, verify_gateway 34/34, verify_pages/verify_download pass, verify_deploy.py clean with the new hash

## Phase 9: Gateway article list and native article page
- [x] T9.1 Decode the 0xA104 article list and retire the 0xA101/abort reading | accept: count/u16 title/u16 body/6x u16 timestamp/u32 checksum format proven on the 1356-byte capture and the correction recorded in findings.md
- [x] T9.2 Implement the article list path end to end | accept: CClientProcess::OnMsgArticleList + ParseArticleList fill ClientSharedState::articles, CClientNet::GetArticleList exposes them, and 0x13F4 captions read "%d.%d title"
- [x] T9.3 Rebuild the article page against the shipped launcher | accept: window_update.dat caption, background slice, 12 px UIC_STT_FONTNAME body on a 19 px pitch wrapped at page width, CImgScrollBar composed from the scroll_* dat files
- [x] T9.4 Verify the article flow, build, tests, resources, and deployment | accept: verify_article.py 0 failures with populated rows and body pixels, ctest 2/2, verify_res 65/65, all page verifiers pass, verify_deploy.py clean with the new hash

## Phase 10: Patch transfer leg
- [x] T10.1 Decode and match the 0xA100 patch error paths against the live gateway | accept: result=2/errCode=5 renders the same full-client prompt as the shipped launcher, errCode mapping recorded in findings.md
- [x] T10.2 Hand the completed download sink to the transfer manager | accept: OnMsgDownloadComplete passes CNetEngine::GetOpenFile(sessionId) into CFileTransMgr::OnFileTransferEvent instead of nullptr
- [x] T10.3 Prove the import and decompression legs offline | accept: launcher_selftest imports plain and zlib-packed payloads into a temporary client root and compares the written bytes
- [x] T10.4 Verify build, tests, verifiers, and deployment | accept: ctest 2/2 with the transfer test, verify_article/verify_pages/verify_download green, verify_deploy.py clean with the new hash

## Phase 11: Patch client leg against a live patch list
- [x] T11.1 Capture the real 0xA100 patch reply and confirm the parsed file list | accept: result=2/errCode=2 with ip/port/target version and one 304-byte record parsed as patch_test.txt, recorded in findings.md
- [x] T11.2 Fix the client root and container mode used by the transfer manager | accept: Initialize falls back to ClientNetSharedState::clientRootDir and CPackerFM::MountRoot mounts the client dir plus all pk2 archives
- [x] T11.3 Open the download-server session from the patch reply | accept: OnMsgPatchInfo connects to the advertised address and the DownloadServer identify path becomes reachable
- [x] T11.4 Verify build, tests, verifiers, and deployment after the patch-leg fixes | accept: ctest 2/2, all verifiers green, verify_deploy.py clean with the new hash

## Phase 12: Live patch transfer
- [x] T12.1 Complete the 0x6004 exchange against the real patch payloads | accept: 55 of 55 records requested and received from the download server, each decoded from [u32 size][zlib] and imported
- [x] T12.2 Fix the sink lifetime and per-file dispatch in the transfer leg | accept: the sink stays open until 0xA004, CloseFileOrSession uses the session id, and every completion dispatches the next 0x6004
- [x] T12.3 Prove the imported bytes match the published patch | accept: python tools/re/verify_patch_transfer.py --run reports patched files=55 checked=55 missing=0 mismatch=0
- [x] T12.4 Verify build, tests, verifiers, and deployment after the patch leg | accept: ctest 2/2 with zero warnings, verify_res/verify_dialogs/verify_gateway/verify_pages/verify_download/verify_article/verify_article_wire green, verify_deploy.py clean
- [x] T12.5 Re-verify against the regenerated patch payloads | accept: python tools/re/verify_patch_transfer.py --run reports 55/55 byte-identical after the operator re-uploaded the patch

## Phase 13: Close the patch loop
- [x] T13.1 Publish the client version file inside the patch | accept: packed _ModuleVersionFile record for Media/SV.T plus download_files\9_22\media\sv.t; Media.pk2 grows by the 12-byte blob
- [x] T13.2 Let the launcher write packed records into the pk2 archive | accept: MountRoot opens mounts read/write with a read-only fallback and the launcher releases Media.pk2 through SetPatchContainerHook
- [x] T13.3 Prove the loop is closed | accept: python tools/re/verify_patch_transfer.py --run reports 55/55 loose files identical and a second launch does not patch
- [x] T13.4 Verify build, tests, verifiers and deployment after the version-file change | accept: ctest 2/2 with the --make-svt mode, all verifiers green, verify_deploy.py clean

## Phase 14: Operator documentation
- [x] T14.1 Write the README with build, verifier inventory, deployment rules and the patch-pipeline runbook | accept: README.md covers every verifier, the deploy hashes and the version-bump sequence
- [x] T14.2 Keep a live todo list beside the plan | accept: horus_todo.py list reports the finished milestones and the open gaps
## Phase 15: Gateway-select relaunch
- [x] T15.1 Restart the launcher through Replacer.exe after the gateway-select prompt | accept: sub_435380 port with the native argument list, both failure texts, unit check plus a live dialog run
## Phase 16: Verifier precondition
- [x] T16.1 Prove the mid-patch guard instead of leaving it unexercised | accept: one shared predicate with a four-case truth table, used by both UI verifiers
## Phase 17: Review page resolved as dead code
- [x] T17.1 Prove the review-page asset is absent from every archive | accept: Launcher\\LauncherReview.dat probed in all client and pristine archives, all absent
## Phase 18: Notification and failure paths
- [x] T18.1 Align every 0x13F0-0x13FB handler and launcher text with the native map | accept: error code taken from wParam, connect-IP and failed-execute texts restored, verify_launcher_texts.py green
- [x] T18.2 Exercise the patch-failure branch live | accept: interrupted transfer reports [Error Code(4)] and the launcher exits
## Phase 19: Restart flow
- [x] T19.1 Prove the relaunch with the shipped Replacer.exe | accept: a new launcher process appears and the relaunched client requests no patch
- [x] T19.2 Harden the patch payload decompressor against a torn-down transfer | accept: no access violation at zlib.c:DecodeDeflateStream when DownloadServer dies mid-file
- [x] T19.3 Hand Replacer.exe the client version, not the gate port | accept: the command slot carries the version decoded from SV.T and a relaunch no longer leaves a port in the version entry

## Phase 20: PK2 launcher-entry editor
- [x] T20.1 Build a GUI editor for SV.T, GATEPORT.TXT and DIVISIONINFO.TXT | accept: `python tools\re\verify_pk2_editor.py` passes: shipped entries decode, byte-exact shipped payloads round-trip through a throwaway archive, malformed input is rejected, and save/backup/restore work
- [x] T20.2 Prove save/restore on a full-size copy of the shipped Media.pk2 | accept: a copied archive accepts edited values, `--restore` returns all three entries byte-for-byte to the shipped values, and the copy is removed afterwards

## Phase 21: Restore live service
- [x] T21.1 Set the client version to 2 with the PK2 editor | accept: `SV.T` decodes to 2, port/content/divisions are unchanged, a backup exists beside the archive, and the protected file hashes are unchanged
- [x] T21.2 Rerun the live verifiers after a stack restart | accept: page/article/download, replacer, restart, patch-failure and patch-transfer runs pass against the serving gateway
- [x] T21.3 Refresh status files and publish the final state | accept: `.todo.md` and `README.md` reflect 62+ proven tasks, `plan.py verify` is clean, and the tree is committed and pushed

## Phase 22: Replacer helper port
- [x] T22.1 Map the vendor helper into the native tree map and record its contract | accept: `native_map/REPLACER_TREE.md` and `native_map/replacer_function_index.tsv` cover the app/dialog split and `sub_404680`/`sub_403980`; `findings.md` records the 4-token command line, the 1024-byte SV.T blob and the Replace.pk record layout
- [x] T22.2 Port the native command-line contract and message set | accept: ctest replacer cases cover the 4-token split, error codes 3/4/5/6, `Abnormal execute detected.` and every native message text
- [x] T22.3 Rebuild SV.T through GFXFileManager.dll | accept: a golden `[u32 8][Blowfish "2"]` 1024-byte entry plus a throwaway archive written and read back through `GFXDllCreateObject` mode 1 with password `169841`
- [x] T22.4 Port the Replace.pk replacement pipeline | accept: ctest covers record order, the final record before the `[3]` marker, `Replacer.exe` filtering, missing source, delete/move retries and `client.exe` removal
- [x] T22.5 Add the sandbox verifier for the full helper run | accept: `python tools\re\verify_replacer_port.py` proves replacements, Replace.pk cleanup, the SV.T rewrite, client.exe removal and the launcher relaunch in a temporary client tree
- [x] T22.6 Keep the build and evidence gate green | accept: `x64-release` build has zero warnings, ctest passes, `plan.py verify` is clean, and README/todo/findings are updated
- [x] T22.7 Deploy the x64 helper over the vendor client copy and prove the live restart | accept: the installed `Replacer.exe` is the x64 build with the vendor binary backed up, `verify_restart.py` passes against the serving gateway, and the relaunched client requests no patch
- [x] T22.8 Align the served patch payload with the declared 1→2 version | accept: `download_files\9_22\media\sv.t` serves the version-2 blob, a real `verify_patch_transfer.py --run` ends with the client at version 2, and the live sweep still passes

## Phase 23: Replacer UI and resource parity
- [x] T23.1 Extract the vendor dialog, string and icon resources into the port | accept: `tools\re\extract_replacer_resources.py` emits `Silkroad\Replacer\app\Replacer.res` and proves dialogs 100/102, string block 7, icons 1..6, group icon 129 and the manifest are byte-identical to `Replacer.exe.vendor`
- [x] T23.2 Drive the UI from the native dialog and timer | accept: the built helper shows class `#32770` titled `Silkroad Online Updater` with child 1000, runs the update on the first `WM_TIMER` ID 0, opens dialog 100 on command `0x10`, and keeps the ownerless native message boxes
- [x] T23.3 Rebuild, redeploy and prove the live path | accept: zero-warning build, ctest 3/3, `verify_replacer_resources.py` 11/11, `verify_replacer_port.py`, `verify_replacer.py` and `verify_restart.py` pass with the deployed helper, and the new hash is recorded in README/findings

## Phase 24: Reported interaction and patch-pipeline defects
- [x] T24.1 Rebuild the reported launcher interaction set | accept: `verify_pages`, `verify_article` and `verify_download` pass, and the real-input probe reports `WM_NCHITTEST=2`, a drag that moves the window and a headline click that opens the article page
- [x] T24.2 Apply the final Replace.pk record and write the manifest on 0x13F8 | accept: ctest 3/3, `verify_replacer_port.py` proves writer -> reader, and `findings.md` records the `0x4388A9` call and the `[1]/[2]/[3]` layout
- [x] T24.3 Redeploy both binaries and prove the boundary hashes | accept: `verify_deploy.py` matches the launcher and helper builds, the vendor backup, `GFXFileManager.dll` and `silkcfg.dat` stay untouched, and the static verifier sweep passes

## Phase 25: Article scroll proof and live patch handoff
- [x] T25.1 Fix the reported launcher interaction defects | accept: checkbox clicks reflect `BN_CLICKED` with native pairs 1/2 and 7/8, config OK subclasses template 1009, headline rows are `SS_NOTIFY`, `HTCAPTION` is 2, and the article bar is id 1005 at 18x194, hidden until overflow
- [x] T25.2 Write the Replace.pk manifest and exit through the helper on 0x13F8 | accept: the `sub_4388A0`/`sub_437C00`/`sub_4375F0` disassembly is recorded and `verify_replacer_port.py` proves writer -> reader
- [x] T25.3 Prove the final live patch tree and handoff | accept: `verify_patch_transfer.py --final` reports 55 checked, 0 missing, 0 mismatch and the live probe relaunches the launcher at SV.T 2
- [x] T25.4 Refresh the docs and publish the state | accept: `findings.md` carries the timeline and hashes, `plan.py verify` is clean, the full verifier sweep passes and the tree is committed

## Phase 26: row-id collision, START lifecycle, pk2 import, full Replacer listing
- [x] T26.1 Fix the headline-row dialog exit | accept: rows carry ids from `kHeadlineRowIdBase = 0xE900` and `python tools\re\probe_article_click.py` exits 0 with `exit_after: null` for all four rows
- [x] T26.2 Port the native START lifecycle and notification rule | accept: the live probe reports `start_during_patch=false` and `start_after_relaunch=true`, and `OnMsgArticleList` posts 0x13F1/1|2 per `sub_40BB50`
- [x] T26.3 Import patched files into the pk2 archives | accept: `python tools\re\verify_replacer_port.py` proves the archive-import sandbox leg and `python tools\re\verify_patch_transfer.py --final` reports 55 checked, 0 missing, 0 mismatch with no loose payload trees
- [x] T26.4 Decompile the whole vendor Replacer | accept: `Replacer.full.c` holds every function of `Replacer.exe.i64` (1880/1881, ExFilterRethrow documented) generated headlessly from the vendor database
- [x] T26.5 Refresh docs, sweep the verifiers and publish | accept: findings/README/todo updated, `plan.py verify` clean, the verifier sweep passes and the tree is committed and pushed

## Phase 27: patch-window rendering and archive repair
- [x] T27.1 Paint the client version and the patch plate like `sub_4359B0` | accept: `python tools\re\verify_download.py` exits 0, requiring 141 background-differing pixels in spec 2006 and 0 `patch.dat` mismatches at patch state 2
- [x] T27.2 Capture the patch window live | accept: `evidence/live-patch-20261201/report.json` reports `strip_seen=true`, `gauges_seen=true`, `start_during_patch=false`, `start_after_relaunch=true`, and `ui-0.bmp` shows the version line, plate and gauges
- [x] T27.3 Repair the Media.pk2 root directory block | accept: `evidence/live-patch-20261201/repair-report.json` reports 21 clean root entries, `SV.T` 2 and the `TESTAT.txt` hash match, with both block backups present
- [x] T27.4 Refresh docs and redeploy the rebuilt binaries | accept: `verify_docs.py` and `verify_deploy.py` exit 0 with the new launcher/helper hashes, and the protected hashes are unchanged

## Phase 28: headline-row hover and the asset inventory
- [x] T28.1 Port and prove the native hover plate | accept: `python tools\re\verify_row_hover.py` exits 0 with at least 85% of the 332x17 row in RGB(124,54,27), the caption kept, an exact background restore and 0 plate pixels on an unselected neighbour; `evidence/row-hover/report.json` records 5443/5644
- [x] T28.2 Record the asset inventory and refresh the docs | accept: `findings.md` names `update_focus.dat` as the hover plate, `gauge_back.dat` as unused and the six handlers IDA missed; the README lists `verify_row_hover.py`; `verify_docs.py` exits 0
- [x] T28.3 Redeploy and prove the hover build | accept: zero-warning build, `ctest` 3/3, `verify_deploy.py` matches the deployed launcher to the new hash, the verifier sweep and `plan.py verify` are clean, and the tree is committed and pushed

## Phase 29: byte-exact native matching lane (MSVC 8.0)
- [x] T29.1 Write the native matching source and prove byte equality | accept: `python tools\re\verify_match_handlers.py` exits 0 with 3/3 handlers identical to `Silkroad.exe` (only the DIR32 IAT slots masked and shape-checked), the report records the MSVC 8.0 version and `evidence/matching-handlers/report.json`
- [x] T29.2 Record the matching-lane decision and refresh the docs | accept: `findings.md` names the MSVC 8.0 toolchain, the `/O2 /GS-` flags, the `mspdb80.dll` path requirement and the disk constraint that ruled out the WSL decomp.anything install; the README lists `native_match/` and `verify_match_handlers.py`; `verify_docs.py` exits 0
- [x] T29.3 Prove the sweep and publish | accept: zero-warning build, `ctest` 3/3, the full verifier sweep passes, `plan.py verify` is clean, and the tree is committed and pushed

## Phase 30: call-target validation and the rest of the message map
- [x] T30.1 Extend the verifier and match three more handlers | accept: `python tools\re\verify_match_handlers.py` exits 0 with 6/6 handlers identical to `Silkroad.exe`, every DIR32 IAT slot and REL32 external call target validated against its recorded address, and `evidence/matching-handlers/report.json` carrying the `iat_targets` / `call_targets` fields
- [x] T30.2 Record the parked OnClose handler and refresh the docs | accept: `findings.md` names `0x444E20` as instruction-identical except the 8-byte argument-setup register scheduling, lists the formulations and compiler flags tried, and names `0x444E80` (`WM_PAINT`) as the only unclaimed entry; the README states 6/6 and the REL32 rule; `verify_docs.py` exits 0
- [x] T30.3 Prove the sweep and publish | accept: zero-warning build, `ctest` 3/3, the full verifier sweep passes, `plan.py verify` is clean, and the tree is committed and pushed

## Phase 31: reported progress gauges, the closed matching lane and the spec audit
- [x] T31.1 Fix the reported download gauges and drop the IE launch | accept: `python tools\re\verify_download.py` exits 0 with synthetic `0x13F6` frames covering the reset, multi-file, no-directory and single-file cases (8/6, 283/350, 240, 627), the caption is the native `dirPath\fileName`, `Complete()` sets both gauges to 100 on `0x13F8`, and every launcher `OpenLink` site calls `ShellExecuteA` so no `IEXPLORE` reference remains
- [x] T31.2 Close the matching lane with `0x444E20` and `CToolBarButton` | accept: `python tools\re\verify_match_handlers.py` exits 0 with 14/14 functions identical to `Silkroad.exe`, the report carries `data_targets` for `0x4CB03C`, `native_match/mfc_handlers.cpp` compiles against the VS2005 MFC headers, and `0x444E80` is recorded as a 787-vs-772-byte semantic match with identical instruction flow
- [x] T31.3 Prove all 66 launcher spec rows | accept: `python tools\re\verify_launcher_specs.py` reports `rows=66 applied=42 superseded=20 inert=3 retired=1` with 0 failures, the committed CP949 fixture `tools\re\fixtures\refresources.txt` is the only geometry source, every superseded row is proven unresolved by `sub_448A00`, every inert and retired row re-reads its native anchor, and a deliberate `kSpecGaugePercent` drift fails the gate
- [x] T31.4 Refresh the docs, rebuild and publish | accept: `findings.md` covers the per-chunk progress, the default-browser launch, the spec dispositions and the two new handler sets, the README lists the spec/progress verifiers and 14/14, `verify_docs.py` and `verify_deploy.py` exit 0, the zero-warning build and `ctest` 3/3 pass, `plan.py verify` is clean, and the tree is committed and pushed
- [x] T31.5 Re-prove the live patch on a reconciled server state | accept: `python tools\re\verify_patch_failure.py`
  resume leg is a live/manual observation, not machine-checkable: the interrupted-transfer run is recorded in `findings.md` Phase 54 (333-byte `DNINF.dat` keyed to the version under test, resumed run re-staged only the payload, finished at that version). Reconciled state at close: module 9 version 9 is the only valid row with six `Media\config` files, and the client sits at `SV.T` 9.
- [x] T31.6 Restore the homepage button and feed the patch strip from the startup cache | accept: `python -X utf8 tools\re\verify_download.py` exits 0 with the homepage button 1001 visible at (540, 13, 148, 33) painting the background-matched `homepage_N.dat` frame 0, and both gauges plus `bitmap_g.dat` load through `LoadCachedAsset` so the strip survives the Media.pk2 release during a patch

## Phase 32: native pk2 launcher-entry editor (C++20)
- [x] T32.1 Port the entry codecs and archive access to C++20 | accept: `build\x64-release\Silkroad\Pk2Tool\tests\Release\pk2tool_selftest.exe` prints `all ok` with golden `SV.T`/port/`DIVISIONINFO.TXT` vectors, malformed input rejected, and a throwaway archive saved, backed up and restored
- [x] T32.2 Build the Win32 editor window with the Python validation rules | accept: `python tools\re\verify_pk2_gui.py` exits 0 with the status line, content/version/port fields, division list and address list matching the decoded archive
- [x] T32.3 Keep `--dump`/`--restore` compatible with the Python tool | accept: `python tools\re\verify_pk2_editor.py` exits 0 with `failures=0`, `Pk2Editor --dump` equals the Python state and `--restore` consumes a Python-written backup
- [x] T32.4 Prove save and restore on a full-size archive copy | accept: `python tools\re\verify_pk2_real_copy.py` prints `PASS` after the C++ dump matches the edit and `Pk2Editor --restore` returns the shipped entries
- [x] T32.5 Refresh the docs, rebuild and publish | accept: zero-warning `x64-release` build, `ctest --preset x64-release` 4/4, `python tools\re\verify_docs.py` exits 0, `plan.py verify` is clean, and the tree is committed and pushed

## Phase 33: GUI-subsystem editor named PK2ipinput
- [x] T33.1 Rename the editor to `PK2ipinput` and link it without a console | accept: `cmake --build --preset x64-release --target PK2ipinput` produces `build\x64-release\Silkroad\Pk2Tool\app\Release\PK2ipinput.exe` and no console window can open because the PE subsystem is 2
- [x] T33.2 Prove the window and the GUI subsystem field | accept: `python tools\re\verify_pk2_gui.py` exits 0, reports `PE subsystem=2`, and the window fields and lists match the archive
- [x] T33.3 Keep dump/restore parity under the new name | accept: `python tools\re\verify_pk2_editor.py` exits 0 with `failures=0` and `PK2ipinput --restore` consumes a Python-written backup
- [x] T33.4 Re-prove save/restore on a full-size archive copy | accept: `python tools\re\verify_pk2_real_copy.py` prints `PASS` and `PK2ipinput --restore` returns the pre-edit entries
- [x] T33.5 Refresh the docs and publish | accept: zero-warning build, `ctest --preset x64-release` 4/4, `python tools\re\verify_docs.py` exits 0, `plan.py verify` is clean, and the tree is committed and pushed

## Phase 34: Launcher Studio M1 — asset pipeline (C#/.NET 8 WPF)
- [x] T34.1 Create the .NET 8 WPF solution skeleton with the zero-warning gate | accept: `dotnet build Silkroad\LauncherStudio\LauncherStudio.sln -c Release -warnaserror` exits 0 with the `LauncherStudio` app and `StudioSelftest` console projects, no external NuGet packages
- [x] T34.2 Write the BMP codec and frame slicing | accept: `StudioSelftest` decodes and re-encodes golden BMP vectors extracted from the shipped archive byte-exactly, slices horizontal and vertical strips like `CDIB::LoadFrameFromMemory`, and rejects malformed headers and truncated pixels
- [x] T34.3 Import launcher assets through the shipped DLL | accept: `StudioSelftest` seeds a throwaway archive via `GFXDllCreateObject`, imports `Launcher\*.dat` entries through the real interface, decodes them back byte-exact, and refuses entry names outside `Launcher\`
- [x] T34.4 Build the asset browser and the `--check` inventory | accept: `LauncherStudio.exe --check <archive>` prints the JSON inventory of every `Launcher\*.dat` entry with its size and frame layout, the 24 `kLauncherAssets` names are all reported present for the shipped `Media.pk2`, and `python tools\re\verify_launcher_studio.py` exits 0

## Phase 35: Launcher Studio M2 — editor
- [x] T35.1 Import images with explicit fit conversion | accept: the selftest `import conversion matrix` and `image files` sections pass: nearest-neighbor scale, center crop and letterbox land on exact pixels, alpha loss is reported, and a PNG round-trips through the WIC decoder
- [x] T35.2 Save and re-apply `.lstudio.json` projects | accept: the selftest `project files` section round-trips a project with an adopted image beside it and resolves the source path
- [x] T35.3 Apply edits through the editor pipeline | accept: the selftest `editor pipeline` section packs an 8bpp edit with the original palette preserved and reverts byte-exact, and `LauncherStudio.exe --selfcheck <archive>` reports `size_bpp_palette_kept: true` for `start.dat`
- [x] T35.4 Refresh the verifier and docs | accept: `python tools\re\verify_launcher_studio.py` exits 0 with the selfcheck and window sections, and `python tools\re\verify_docs.py` exits 0

## Phase 36: Launcher Studio M3 — pixel-true preview
- [x] T36.1 Parse the native spec table | accept: the selftest render section runs with the embedded `refresources.txt` copy, including the `274-22` row expression
- [x] T36.2 Render the launcher mock from the assets | accept: the selftest `render mock` section proves the background, button frames at the ButtonRect rects, START hidden with the patch plate on the download page, the gauge fill boundary at 50%, and the division window rows and select plate
- [x] T36.3 Prove the render against the shipped archive | accept: `LauncherStudio.exe --render <archive> out.bmp` output matches `bg_1`/`homepage_1`/`option`/`patch`/`gauge` pixels at the native rectangles, checked by `python tools\re\verify_launcher_studio.py`
- [x] T36.4 Wire the preview into the window and docs | accept: the Preview pane toggles in the browser window (window smoke test still exits 0) and `python tools\re\verify_docs.py` exits 0

## Phase 37: Launcher Studio M4 — pack, backup, restore
- [x] T37.1 Write the pack path with backup and fresh-handle verify | accept: the selftest `pack and restore` section packs an edited asset, leaves `<archive>.launcher_assets.json`, and reports failure without a backup restore path when the write does not verify
- [x] T37.2 Restore and export | accept: the selftest restores the backup byte-exact after a second pack overwrote it, exports the asset folder, and refuses a backup naming entries outside `Launcher\*.dat`
- [x] T37.3 Prove the pack end to end through the app | accept: `LauncherStudio.exe --packselfcheck` reports `verified: true` and `restored_byte_exact: true` on a throwaway archive
- [x] T37.4 Wire the pack buttons and docs | accept: `python tools\re\verify_launcher_studio.py` exits 0 with the packselfcheck section and `python tools\re\verify_docs.py` exits 0

## Phase 38: Launcher Studio M5 — publish
- [x] T38.1 Apply a saved project headlessly | accept: `LauncherStudio.exe --apply <project> <archive>` packs a project with the backup/verify path and prints `verified: true`
- [x] T38.2 Prove pack and restore on a full-size archive copy | accept: `python tools\re\verify_launcher_studio.py` copies the shipped `Media.pk2`, applies a project to the copy, requires the entry to change and the backup to exist, then `--restore` returns the shipped entry byte-identical
- [x] T38.3 Refresh the docs and publish | accept: zero-warning build, `python tools\re\verify_docs.py` exits 0, `plan.py verify` is clean, and the tree is committed and pushed

## Phase 39: Layout editor — model layer
- [x] T39.1 LayoutDocument/LayoutObject data model with native templates | accept: the selftest `layout editing` section renders the native template data-driven and byte-matches the legacy page render on all three pages
- [x] T39.2 Data-driven renderer (background/button/image/gauge, source-rect crops, custom canvas) | accept: the selftest proves a custom 800x500 canvas paints its background and a moved/resized start button follows its rect while the old position shows background
- [x] T39.3 refresources.txt read/save + import/export | accept: the selftest round-trips the embedded 66-row fixture (including the `274-22` row), imports it into pages with the native offsets, and export->import reproduces the same geometry
- [x] T39.4 Project schema v2 with canvas + pages | accept: the selftest project section still passes with version 2 projects and version 1 projects load with the native layout

## Phase 40: Layout editor — interactive canvas
- [x] T40.1 Canvas with select/move/resize by drag | accept: zero-warning build and the window smoke test passes with the layout mode wired (object rects, 8 resize handles, zoom)
- [x] T40.2 Add/delete objects, custom sizes, spec import/export buttons | accept: the layout pane offers the named control templates plus any archive asset, deletes objects, sets custom canvas sizes, and imports/saves refresources.txt
- [x] T40.3 Colors and paddings polish | accept: App.xaml dark styles for TextBox/ListBox/Buttons with a consistent spacing ramp, zero-warning build, window smoke test exits 0

## Phase 41: Layout editor — publish
- [x] T41.1 Refresh verifier and docs | accept: `python tools\re\verify_launcher_studio.py` exits 0 end to end and `python tools\re\verify_docs.py` exits 0
- [x] T41.2 Commit and push | accept: `plan.py verify` is clean and the tree is committed and pushed

## Phase 42: native launcher PNG alpha skins
- [x] T42.1 Decode PNG skins to premultiplied BGRA and blend them | accept: `ctest --preset x64-release` passes and `launcher_selftest` proves WIC decode, premultiplied channels, frame slicing, crop and `AlphaBlend` over opaque blue
- [x] T42.2 Resolve loose, archived PNG and native BMP skins in order | accept: `ctest --preset x64-release` passes and `CheckAssetResolution` seeds a throwaway archive, proving the loose PNG, archived PNG and native `.dat` precedence plus the miss
- [x] T42.3 Repaint alpha controls over a black-based background slice | accept: `ctest --preset x64-release` passes and `CheckBackdropComposition` proves a transparent pixel exposes the black base instead of the stale frame while half-alpha pixels blend
- [x] T42.4 Refresh the docs, rebuild and publish | accept: zero-warning build, `ctest --preset x64-release` 4/4, `python tools\re\verify_docs.py` exits 0, `plan.py verify` is clean, and the tree is committed and pushed

## Phase 43: GFX port Tier 1
- [x] T43.1 Record the desktop GFX evaluation and port decisions | accept: `findings.md` contains a `Phase 43` section with the Tier 1/2/3 evidence
- [x] T43.2 Fix the `Create` payload offset so a chain extension is not overwritten | accept: `test_gfx_fm` fills a folder past 20 entries, creates and writes the 21st file, then reopens the archive and reads it back intact
- [x] T43.3 Bound every folder-chain walk with a visited set and a step cap | accept: `test_gfx_fm` opens a crafted self-looping chain and the walk returns instead of hanging
- [x] T43.4 Reject file entries whose position or size lies outside the archive | accept: `test_gfx_fm` opens an archive with a forged 0xFFFFFFFF size and `Open` returns -1
- [x] T43.5 Add recursive archive enumeration to `Pk2Archive` | accept: `pk2tool_selftest` lists a seeded multi-folder archive with names, types, sizes and times
- [x] T43.6 Port the canonical PK2 writer and add `--rebuild`, `--out` | accept: `PK2ipinput --rebuild` turns a seeded archive into a compacted one with identical entries
- [x] T43.7 Prove rebuild round-trip and compaction in `pk2tool_selftest` | accept: every seeded file reads back byte-identical and the rebuilt archive is no larger than the source
- [x] T43.8 Refresh docs, rebuild, verify and publish | accept: zero-warning build, `ctest --preset x64-release` passes, `python tools\re\verify_docs.py` exits 0, `plan.py verify` is clean, and the tree is committed and pushed

## Phase 44: Launcher Studio asset UI
- [x] T44.1 Replace the frame paging buttons with a scrollable frame list | accept: `dotnet run --project Silkroad\LauncherStudio\StudioSelftest -c Release` exits 0 with the frame strip section on the golden `soundbox.dat` (two rows, first row selected, picking frame 2 changes the preview, clearing empties both)
- [x] T44.2 Rebuild the asset browser as a searchable wrapping card grid | accept: `python tools\re\verify_launcher_studio.py` exits 0 with the filter selftest and the window smoke test, and a 1280x760 capture shows six cards across with no clipped column
- [x] T44.3 Make the studio side pane resizable | accept: `dotnet run --project Silkroad\LauncherStudio\StudioSelftest -c Release` exits 0 with the side-pane visibility/width checks, `python tools\re\verify_launcher_studio.py` exits 0, and a drag capture at 1280x760 shows the layout pane wider than 380 px with the canvas narrowed

## Phase 45: Ship the PNG alpha launcher build
- [x] T45.1 Deploy the current launcher build and refresh the recorded hash | accept: `python tools\re\verify_deploy.py` exits 0 with built and deployed both at `9216887E...0B27B7` / 544,768 bytes, the helper and vendor hashes unchanged, and `python tools\re\verify_docs.py` exits 0

## Phase 46: Client config editor (SroCfg)
- [x] T46.1 Decode both client config files and record the layouts | accept: `python -X utf8 tools\re\verify_config_tool.py` matches the tool's JSON against independent Python decodes of the live silkcfg.dat and SilkRoadGlobal.ini
- [x] T46.2 Build the standalone ConfigTool core with backup, atomic write and verified read-back | accept: `ctest --preset x64-release -R ConfigTool_UnitTest --output-on-failure` covers format 1/2/3 decode, save normalization, backup and restore, and refused invalid input
- [x] T46.3 Add the SroCfg CLI and Win32 window | accept: `python -X utf8 tools\re\verify_config_tool.py` exits 0 with the argument and window sections, and the window shows the decoded silkcfg.dat fields and the container sizes for the folder it opened
- [x] T46.4 Refresh the docs and prove the tool end to end | accept: `python -X utf8 tools\re\verify_config_tool.py` and `python -X utf8 tools\re\verify_docs.py` both exit 0 with the ConfigTool verifier listed in the README

## Phase 47: audit remediation for the launcher and Replacer scope
- [x] T47.1 Restore the native Media.pk2 open check in the launcher startup path | accept: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure` passes with the zero-warning build
- [x] T47.2 Cover the launcher silkcfg.dat codec with a golden-image round trip | accept: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure` passes and the section asserts the 23-byte golden image plus the format-1 and format-2 reads
- [x] T47.3 Redeploy the launcher build and refresh the recorded hash | accept: `python tools\re\verify_deploy.py` exits 0 with built and deployed matching after the copy

## Phase 48: configurable launcher frame media
- [x] T48.1 Add the launch-frame config parser and URL/path coverage | accept: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure`
- [x] T48.2 Embed WebView2 YouTube and clickable-picture modes | accept: `cmake --build --preset x64-release`
- [x] T48.3 Document the Media.pk2 configuration and prove the launcher suite | accept: `python -X utf8 tools\re\verify_docs.py`
- [x] T48.4 Deploy the launcher and refresh the recorded hash | accept: `python tools\re\verify_deploy.py`
- [x] T48.5 Fix scaled 8bpp draws averaging palette indices and cover it | accept: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure`

## Phase 50: P1 reference-launcher port (ESC, cancel, guards, type.txt, content-id)
- [x] T50.1 Swallow Escape in the main dialog and every page that can hold focus | accept: `cmake --build --preset x64-release --target Silkroad_x64`
- [x] T50.2 Make the exit button queue the download cancel and close on the 0x13FA ack | accept: `cmake --build --preset x64-release --target Silkroad_x64`
- [x] T50.3 Refuse the division list once the client was launched | accept: `cmake --build --preset x64-release --target Silkroad_x64`
- [x] T50.4 Add the DirectX gate, its download link and the Ready mutex | accept: `cmake --build --preset x64-release --target Silkroad_x64`
- [x] T50.5 Read type.txt for the language column and the service name | accept: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure`
- [x] T50.6 Load the content-id text table before the divisions are named | accept: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure`
- [x] T50.7 Prove both configurations build without warnings and the suite passes | accept: `ctest --preset x64-debug --output-on-failure`
- [x] T50.8 Enforce the single-instance mutex gate the reference has at OnInitDialog | accept: `python tools\re\verify_deploy.py`

## Phase 52: P2 reference gap port (Country, gateway ID)
- [x] T52.1 Parse the Country line of type.txt into the service type | accept: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure`
- [x] T52.2 Pass the connected gateway ID to sro_client instead of a literal | accept: `cmake --build --preset x64-release --target Silkroad_x64`
- [x] T52.3 Prove both configurations build without warnings, the suite passes and the deployed binary matches | accept: `python tools\re\verify_deploy.py`

## Phase 53: reachable-path audit (download, config, controls)
- [x] T53.1 Record the reference download-manager behaviours missing from the project (resume via DNINF.dat, received-file time match, free-space check) | accept: `python tools\re\verify_docs.py`
- [x] T53.2 Record the config default mismatch and the missing default-file write, and the gateway-ID semantic correction | accept: `python tools\re\verify_docs.py`

## Phase 54: close the three gaps Phase 53 found
- [x] T54.1 Match the reference config defaults and write them back after a failed load | accept: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure`
- [x] T54.2 Refuse a patch download that the client volume cannot hold, summing the pending files | accept: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure`
- [x] T54.3 Resume an interrupted download of the same patch version from TempPath\DNINF.dat | accept: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure`
- [x] T54.4 Prove both configurations build without warnings and the suite passes | accept: `ctest --preset x64-debug --output-on-failure`

## Phase 55: the resume record must be written on every graceful exit
- [x] T55.1 Write the resume record from OnDestroy so the close and exit-button paths cover it | accept: `cmake --build --preset x64-release --target Silkroad_x64`
- [x] T55.2 Prove an interrupted transfer resumes live and the failure leg still reports 0x13F9 | accept: `python tools\re\verify_patch_failure.py`
- [x] T55.3 Prove both configurations build without warnings and the suite passes | accept: `ctest --preset x64-debug --output-on-failure`
- [x] T55.4 Record the fix and the live resume proof in findings.md | accept: `python tools\re\verify_docs.py`

## Phase 56: apply the resume record before the request list is built
- [x] T56.1 Apply the resume record on the network thread before the download session builds its requests | accept: `python tools\re\verify_patch_resume.py`
- [x] T56.2 Prove both configurations build without warnings and the suite passes | accept: `ctest --preset x64-debug --output-on-failure`
- [x] T56.3 Record the request-build race and the fix in findings.md | accept: `python tools\re\verify_docs.py`


## Phase 57: the Taiwan agreement gate port (row 3)
- [x] T57.1 Load the agreement text from Media.pk2 as UTF-16 behind the byte order mark | accept: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure`
- [x] T57.2 Gate the run on the Taiwan service, and accept only on OK with the agree box checked | accept: `python tools\re\verify_agreement_gate.py`
- [x] T57.3 Prove both configurations build without warnings and the suite passes | accept: `ctest --preset x64-debug --output-on-failure`
- [x] T57.4 Record the gate, the check box rule and the BOM handling in findings.md | accept: `python tools\re\verify_docs.py`


## Phase 58: the Korea home page chooser (row 6)
- [x] T58.1 Show the two-channel home page chooser for the Korean service and open the chosen link | accept: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure`
- [x] T58.2 Prove both configurations build without warnings and the suite passes | accept: `ctest --preset x64-debug --output-on-failure`
- [x] T58.3 Record the chooser, the link mapping and the deferred rows in findings.md | accept: `python tools\re\verify_docs.py`


## Phase 59: rows 4, 5 and 7 - the last three reference branches
- [x] T59.1 Port the Korean tool bar: button, caption, hover frames and the Internet Explorer start-page write | accept: `ctest --preset x64-debug --output-on-failure`
- [x] T59.2 Port the Korean review window as a guarded branch that no-ops without its asset | accept: `ctest --preset x64-release --output-on-failure`
- [x] T59.3 Port the Global language combo as a guarded branch over manylanguage.txt | accept: `ctest --preset x64-debug --output-on-failure`
- [x] T59.4 Prove both configurations build without warnings and the suite passes | accept: `cmake --build --preset x64-release --target Silkroad_x64`
- [x] T59.5 Record rows 4, 5 and 7, the intentional differences and the parser decision in findings.md | accept: `python tools\re\verify_docs.py`

- [x] T59.6 Correct the tool bar click path, the hover face and the dead image path, and reopen the hover timing | accept: `ctest --preset x64-debug --output-on-failure`


## Phase 60: row 8 - the snapshot thread, the last reference row
- [x] T60.1 Port the snapshot worker and KillOtherLaunchers, replacing the process-name scan | accept: `ctest --preset x64-debug --output-on-failure`
- [x] T60.2 Prove the snapshot fixture on the release configuration as well | accept: `ctest --preset x64-release --output-on-failure`
- [x] T60.3 Prove both configurations build without warnings and the suite passes | accept: `cmake --build --preset x64-release --target Silkroad_x64`
- [x] T60.4 Record row 8, its intentional differences and the access deviation in findings.md | accept: `python tools\re\verify_docs.py`


## Phase 61: row 5's click path - reflection instead of the dead id 0 bind
- [x] T61.1 Route the tool bar click by reflection to a private message | accept: `ctest --preset x64-debug --output-on-failure`
- [x] T61.2 Prove both configurations build without warnings and the suite passes | accept: `cmake --build --preset x64-release --target Silkroad_x64`
- [x] T61.3 Record the id 0 evidence, the reflection fix and the live Korea proof in findings.md | accept: `python tools\re\verify_docs.py`


## Phase 62: start-button diagnosis - client loader failure, not a launcher defect
- [x] T62.1 Record the vMaxKit.dll diagnosis and the evidence in findings.md | accept: `python tools\re\verify_docs.py`


## Phase 63: start button retest with the clean client
- [x] T63.1 Record the clean-client retest (direct and through Start) in findings.md | accept: `python tools\re\verify_docs.py`


## Phase 64: chase the client assert to the launcher boundary
- [x] T64.1 Record the assert sequence, the archive sweep and the endpoint in findings.md | accept: `python tools\re\verify_docs.py`


## Phase 65: Replacer size audit - version resource restored
- [x] T65.1 Keep RT_VERSION in the extracted resources and rebuild | accept: `ctest --preset x64-release --output-on-failure`
- [x] T65.2 Redeploy the Replacer and prove the vendor hashes still hold | accept: `python tools\re\verify_deploy.py`
- [x] T65.3 Record the size audit and the remaining deltas in findings.md | accept: `python tools\re\verify_docs.py`


## Phase 66: GFXFileManager x86-vs-x64 audit
- [x] T66.1 Record the GFXFileManager differences (exports, slots, error reporting, BUG(GFX) sites) in findings.md | accept: `python tools\re\verify_docs.py`


## Phase 67: GFX error reporting port and PackCallback host registration
- [x] T67.1 Port the CP/CW error texts and callback-or-box reporting | accept: `ctest --preset x64-debug --output-on-failure`
- [x] T67.2 Register the claiming handler at every product manager creation | accept: `ctest --preset x64-release --output-on-failure`
- [x] T67.3 Redeploy the GFX DLL and prove the vendor hashes still hold | accept: `python tools\re\verify_deploy.py`
- [x] T67.4 Record the reporting pattern, site mapping and unmapped sites in findings.md | accept: `python tools\re\verify_docs.py`

## Phase 68: merged single-executable build
- [x] T68.1 Dispatch the updater phase from the launcher binary (--sro-replacer / Replacer name) | accept: `ctest --preset x64-debug --output-on-failure`
- [x] T68.2 Merge the resource streams with renumbered replacer dialogs | accept: `ctest --preset x64-release --output-on-failure`
- [x] T68.3 Deploy the merged exe and prove the vendor hashes still hold | accept: `python tools\re\verify_deploy.py`
- [x] T68.4 Record the merge design and the live apply cycle in findings.md | accept: `python tools\re\verify_docs.py`

## Phase 69: built-in GFXFileManager (no DLL in the game dir)
- [x] T69.1 Build GFXFileManager as a static lib linked into the native exes, keeping the shared build for Studio/tools | accept: `cmake --build --preset x64-release`
- [x] T69.2 Remove runtime DLL loading from the launcher, replacer and PK2ipinput | accept: `ctest --preset x64-release --output-on-failure`
- [x] T69.3 Prove the sandbox replacer run works with no GFXFileManager.dll in the client tree | accept: `python tools\re\verify_replacer_port.py`
- [x] T69.4 Studio resolves the DLL beside itself only and passes its selftest | accept: `dotnet build Silkroad\LauncherStudio -c Release -warnaserror && Silkroad\LauncherStudio\StudioSelftest\bin\Release\net8.0-windows\StudioSelftest.exe`
- [x] T69.5 Deploy the built-in Silkroad.exe and prove the vendor hashes still hold | accept: `python tools\re\verify_deploy.py`
- [x] T69.6 Record the built-in design in findings.md and refresh the docs | accept: `python tools\re\verify_docs.py`

## Phase 71: English GFX dialog texts, README refresh, private-repo publish
- [x] T71.1 Translate all GFX vendor error-dialog texts to English with test updates | accept: `ctest --preset x64-release --output-on-failure`
- [x] T71.2 Refresh the README around the one-exe built-in build | accept: `python tools\re\verify_docs.py`
- [x] T71.3 Redeploy the rebuilt launcher | accept: `python tools\re\verify_deploy.py`
- [~] T71.4 Commit everything and push the new private vSro188-Launcher repo | accept: `git log --oneline -1`

## Phase 70: Start-button pack error diagnosis and writer padding fix
- [x] T70.1 Pad written archives to a 4096 multiple on close (vendor EOF-read failure) | accept: `ctest --preset x64-release --output-on-failure`
- [x] T70.2 Redeploy the launcher with the padding fix | accept: `python tools\re\verify_deploy.py`
- [x] T70.3 Record the diagnosis and evidence chain in findings.md | accept: `python tools\re\verify_docs.py`
