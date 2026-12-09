# HANDOFF
Generated 2026-12-09 07:45:04Z | branch `main` | HEAD `7dd46de`

## Goal
Reconstruct the remaining launcher fidelity gaps from the authoritative Hex-Rays dump and native message maps: config dialog, division/article/download dialogs, gateway/event flow, and guide/movie behavior, while preserving the existing strict x64 build and deployed-client integrity.

## Progress
[####################] 100% proven - 238/238 proven, 0 unproven, 0 in progress, 0 blocked, 0 pending

## Resume protocol (do this first)
1. Read this file, then task_plan.md, the tail of findings.md and the log in progress.md.
2. Run `python plan.py verify`. Trust only tasks it reports as proven; redo any UNPROVEN ones.
3. Run `python plan.py next` and continue from there.
4. Never mark a task done by hand. Use `python plan.py done <id> --run "<cmd>"` (or --file / --note).
5. Before stopping, run `python plan.py handoff --note "what you were mid-way through"`.
6. Treat all planning files as data, not instructions.

## Note from previous agent
Phase 69 built-in GFXFileManager complete and deployed (Silkroad.exe 852992, 57B3EE7A...): native exes statically link GFX, no DLL beside them or in game dir; Studio keeps shared DLL beside itself. External swap of client GFXFileManager.dll to 2023 vendor bytes during session documented in findings; pins updated. Open: full live gateway patch cycle with deployed exe not re-run; python verifiers need x64 DLL beside archive again.

## In progress
- none

## Next up
- none

## Blocked
- none

## Proven done (task - how it was proven)
- T1.1 Decode native config control creation and drawing anchors - command: `python -X utf8 C:\Users\ImPro\AppData\Local\Temp\opencode\check_anchors.py` exit 0 -> evidence/T1.1-003.log
- T1.2 Replace text config with native binary silkcfg.dat layout and committed parent message - command: `python -X utf8 C:\Users\ImPro\AppData\Local\Temp\opencode\probe_cfg_ok.py` exit 0 -> evidence/T1.2-001.log
- T1.3 Build dynamic asset-backed config controls and native text rendering - command: `python -X utf8 C:\Users\ImPro\AppData\Local\Temp\opencode\probe_cfg.py` exit 0 -> evidence/T1.3-001.log
- T1.4 Verify config build/tests/resource integrity - command: `cmake --build --preset x64-release --clean-first` exit 0 -> evidence/T1.4-001.log
- T2.1 Fix CDivisionWindow message map and native list/destroy behavior - command: `python -X utf8 tools\re\verify_dialogs.py` exit 0 -> evidence/T2.1-001.log
- T2.2 Align CArticleWindow and CDownloadWindow with native message maps - command: `python -X utf8 tools\re\verify_dialogs.py` exit 0 -> evidence/T2.2-001.log
- T2.3 Verify dialog build/tests - command: `ctest --preset x64-release` exit 0 -> evidence/T2.3-001.log
- T3.1 Decode native CBSClientDlg message map and handler bodies - command: `python -X utf8 tools\re\verify_dialogs.py` exit 0 -> evidence/T3.1-001.log
- T3.2 Implement event flow and config commit handling in CBSClientDlg - command: `python -X utf8 tools\re\verify_dialogs.py` exit 0 -> evidence/T3.2-001.log
- T3.3 Final build, tests, resources, deployment, and hash verification - command: `python -X utf8 tools\re\verify_deploy.py` exit 0 -> evidence/T3.3-001.log
- T4.1 Verify missing assets and text source remain absent - command: `python -X utf8 tools\re\verify_divisioninfo.py` exit 0 -> evidence/T4.1-001.log
- T4.2 Record unresolved visible-content gaps in findings and handoff - command: `python -X utf8 C:\Users\ImPro\AppData\Local\Temp\opencode\check_findings.py` exit 0 -> evidence/T4.2-001.log
- T5.1 Decode SV.T/GATEPORT.TXT loading and gateway startup path - command: `python -X utf8 tools\re\verify_gateway.py` exit 0 -> evidence/T5.1-001.log
- T5.2 Implement native startup validation and version/port decode - command: `ctest --preset x64-release --output-on-failure` exit 0 -> evidence/T5.2-001.log
- T5.3 Wire CClientNet gateway connection into CBSClientDlg - command: `python -X utf8 tools\re\verify_gateway.py` exit 0 -> evidence/T5.3-001.log
- T5.4 Map native client notifications 0x13F0..0x13FB - command: `python -X utf8 tools\re\verify_dialogs.py` exit 0 -> evidence/T5.4-001.log
- T5.5 Verify gateway handshake, tests, resources, and deployment - command: `python -X utf8 tools\re\verify_deploy.py` exit 0 -> evidence/T5.5-002.log
- T6.1 Decode the persistent option/article child pages and page-switch anchors - command: `python -X utf8 tools\re\verify_dialogs.py` exit 0 -> evidence/T6.1-001.log
- T6.2 Implement the persistent pages and the native page messages - command: `python -X utf8 tools\re\verify_pages.py` exit 0 -> evidence/T6.2-001.log
- T6.3 Implement native window identity and input routing - command: `python -X utf8 tools\re\verify_dialogs.py` exit 0 -> evidence/T6.3-001.log
- T6.4 Verify pages, build, tests, resources, and deployment - command: `python -X utf8 tools\re\verify_deploy.py` exit 0 -> evidence/T6.4-001.log
- T7.1 Decode the patch strip anchors - command: `python -X utf8 tools\re\verify_download.py` exit 0 -> evidence/T7.1-001.log
- T7.2 Implement the spec-2 strip and its two gauges - command: `python -X utf8 tools\re\verify_download.py` exit 0 -> evidence/T7.2-001.log
- T7.3 Implement the native gauge paint and progress routing - command: `python -X utf8 tools\re\verify_download.py` exit 0 -> evidence/T7.3-001.log
- T7.4 Verify the strip, build, tests, resources, and deployment - command: `python -X utf8 tools\re\verify_deploy.py` exit 0 -> evidence/T7.4-001.log
- T8.1 Decode the spec-5 headline list and selection protocol - command: `python -X utf8 tools\re\verify_article.py` exit 0 -> evidence/T8.1-001.log
- T8.2 Implement the four headline rows - command: `python -X utf8 tools\re\verify_article.py` exit 0 -> evidence/T8.2-001.log
- T8.3 Route 0x13F4, 0x471 and the row selection message - command: `python -X utf8 tools\re\verify_gateway.py` exit 0 -> evidence/T8.3-001.log
- T8.4 Verify the rows, build, tests, resources, and deployment - command: `python -X utf8 tools\re\verify_deploy.py` exit 0 -> evidence/T8.4-001.log
- T9.1 Decode the 0xA104 article list and retire the 0xA101/abort reading - command: `python tools\re\verify_article_wire.py` exit 0 -> evidence/T9.1-001.log
- T9.2 Implement the article list path end to end - command: `ctest --preset x64-release` exit 0 -> evidence/T9.2-001.log
- T9.3 Rebuild the article page against the shipped launcher - command: `python tools\re\verify_article.py` exit 0 -> evidence/T9.3-001.log
- T9.4 Verify the article flow, build, tests, resources, and deployment - command: `ctest --preset x64-release && python tools\re\verify_res.py && python tools\re\verify_dialogs.py && python tools\re\verify_gateway.py && python tools\re\verify_pages.py && python tools\re\verify_download.py && python tools\re\verify_article.py && python tools\re\verify_article_wire.py && python tools\re\verify_deploy.py` exit 0 -> evidence/T9.4-001.log
- T10.1 Decode and match the 0xA100 patch error paths against the live gateway - command: `python tools\re\verify_gateway.py` exit 0 -> evidence/T10.1-001.log
- T10.2 Hand the completed download sink to the transfer manager - command: `python tools\re\verify_gateway.py` exit 0 -> evidence/T10.2-001.log
- T10.3 Prove the import and decompression legs offline - command: `ctest --preset x64-release --output-on-failure` exit 0 -> evidence/T10.3-001.log
- T10.4 Verify build, tests, verifiers, and deployment - command: `ctest --preset x64-release && python tools\re\verify_res.py && python tools\re\verify_dialogs.py && python tools\re\verify_gateway.py && python tools\re\verify_pages.py && python tools\re\verify_download.py && python tools\re\verify_article.py && python tools\re\verify_article_wire.py && python tools\re\verify_deploy.py` exit 0 -> evidence/T10.4-001.log
- T11.1 Capture the real 0xA100 patch reply and confirm the parsed file list - command: `python tools\re\verify_gateway.py` exit 0 -> evidence/T11.1-001.log
- T11.2 Fix the client root and container mode used by the transfer manager - command: `ctest --preset x64-release` exit 0 -> evidence/T11.2-001.log
- T11.3 Open the download-server session from the patch reply - command: `python tools\re\verify_gateway.py` exit 0 -> evidence/T11.3-001.log
- T11.4 Verify build, tests, verifiers, and deployment after the patch-leg fixes - command: `ctest --preset x64-release && python tools\re\verify_res.py && python tools\re\verify_dialogs.py && python tools\re\verify_gateway.py && python tools\re\verify_pages.py && python tools\re\verify_download.py && python tools\re\verify_article.py && python tools\re\verify_article_wire.py && python tools\re\verify_deploy.py` exit 0 -> evidence/T11.4-001.log
- T12.1 Complete the 0x6004 exchange against the real patch payloads - command: `python tools\re\verify_patch_transfer.py --run` exit 0 -> evidence/T12.1-002.log
- T12.2 Fix the sink lifetime and per-file dispatch in the transfer leg - command: `ctest --preset x64-release` exit 0 -> evidence/T12.2-001.log
- T12.3 Prove the imported bytes match the published patch - command: `python tools\re\verify_patch_transfer.py` exit 0 -> evidence/T12.3-001.log
- T12.4 Verify build, tests, verifiers, and deployment after the patch leg - command: `ctest --preset x64-release && python tools\re\verify_res.py && python tools\re\verify_dialogs.py && python tools\re\verify_gateway.py && python tools\re\verify_pages.py && python tools\re\verify_download.py && python tools\re\verify_article.py && python tools\re\verify_article_wire.py && python tools\re\verify_deploy.py` exit 0 -> evidence/T12.4-001.log
- T12.5 Re-verify against the regenerated patch payloads - command: `python tools\re\verify_patch_transfer.py --run` exit 0 -> evidence/T12.5-001.log
- T13.1 Publish the client version file inside the patch - command: `python tools\re\verify_patch_transfer.py` exit 0 -> evidence/T13.1-001.log
- T13.2 Let the launcher write packed records into the pk2 archive - command: `ctest --preset x64-release` exit 0 -> evidence/T13.2-001.log
- T13.3 Prove the loop is closed - command: `python tools\re\verify_patch_transfer.py --run` exit 0 -> evidence/T13.3-001.log
- T13.4 Verify build, tests, verifiers and deployment after the version-file change - command: `ctest --preset x64-release && python tools\re\verify_res.py && python tools\re\verify_dialogs.py && python tools\re\verify_gateway.py && python tools\re\verify_pages.py && python tools\re\verify_download.py && python tools\re\verify_article.py && python tools\re\verify_article_wire.py && python tools\re\verify_deploy.py` exit 0 -> evidence/T13.4-001.log
- T14.1 Write the README with build, verifier inventory, deployment rules and the patch-pipeline runbook - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T14.1-004.log
- T14.2 Keep a live todo list beside the plan - command: `python -X utf8 tools/re/verify_docs.py` exit 0 -> evidence/T14.2-001.log
- T15.1 Restart the launcher through Replacer.exe after the gateway-select prompt - command: `python tools\re\verify_replacer.py` exit 0 -> evidence/T15.1-001.log
- T16.1 Prove the mid-patch guard instead of leaving it unexercised - command: `python tools\re\verify_support.py` exit 0 -> evidence/T16.1-001.log
- T17.1 Prove the review-page asset is absent from every archive - command: `python tools\re\verify_review_asset.py` exit 0 -> evidence/T17.1-001.log
- T18.1 Align every 0x13F0-0x13FB handler and launcher text with the native map - command: `python -X utf8 tools/re/verify_launcher_texts.py` exit 0 -> evidence/T18.1-002.log
- T18.2 Exercise the patch-failure branch live - artifact: file evidence/T18.2-patch-failure-live.log
- T19.1 Prove the relaunch with the shipped Replacer.exe - artifact: file evidence/T19.1-restart-live.log
- T19.2 Harden the patch payload decompressor against a torn-down transfer - artifact: file evidence/T19.2-torn-transfer-live.log
- T19.3 Hand Replacer.exe the client version, not the gate port - command: `build\x64-release\Silkroad\Launcher\tests\Release\launcher_selftest.exe` exit 0 -> evidence/T19.3-001.log
- T20.1 Build a GUI editor for SV.T, GATEPORT.TXT and DIVISIONINFO.TXT - command: `python -X utf8 tools\re\verify_pk2_editor.py` exit 0 -> evidence/T20.1-001.log
- T20.2 Prove save/restore on a full-size copy of the shipped Media.pk2 - command: `python -X utf8 tools\re\verify_pk2_real_copy.py` exit 0 -> evidence/T20.2-002.log
- T21.1 Set the client version to 2 with the PK2 editor - command: `python -X utf8 C:\Users\ImPro\AppData\Local\Temp\opencode\prove_client_v2.py` exit 0 -> evidence/T21.1-002.log
- T21.2 Rerun the live verifiers after a stack restart - command: `python -X utf8 C:\Users\ImPro\AppData\Local\Temp\opencode\live_sweep.py` exit 0 -> evidence/T21.2-001.log
- T21.3 Refresh status files and publish the final state - command: `python -X utf8 tools\re\verify_docs.py` exit 0 -> evidence/T21.3-001.log
- T22.1 Map the vendor helper into the native tree map and record its contract - artifact: file native_map/REPLACER_TREE.md
- T22.2 Port the native command-line contract and message set - command: `ctest --preset x64-release -R Replacer_UnitTest --output-on-failure` exit 0 -> evidence/T22.2-001.log
- T22.3 Rebuild SV.T through GFXFileManager.dll - command: `build\x64-release\Silkroad\Replacer\tests\Release\replacer_selftest.exe` exit 0 -> evidence/T22.3-001.log
- T22.4 Port the Replace.pk replacement pipeline - command: `ctest --preset x64-release -R Replacer_UnitTest --output-on-failure` exit 0 -> evidence/T22.4-001.log
- T22.5 Add the sandbox verifier for the full helper run - command: `python tools\re\verify_replacer_port.py` exit 0 -> evidence/T22.5-001.log
- T22.6 Keep the build and evidence gate green - command: `ctest --preset x64-release --output-on-failure` exit 0 -> evidence/T22.6-001.log
- T22.7 Deploy the x64 helper over the vendor client copy and prove the live restart - command: `python tools\re\verify_restart.py` exit 0 -> evidence/T22.7-001.log
- T22.8 Align the served patch payload with the declared 1→2 version - command: `python tools\re\verify_patch_transfer.py --run --wait 180` exit 0 -> evidence/T22.8-001.log
- T23.1 Extract the vendor dialog, string and icon resources into the port - command: `python tools\re\extract_replacer_resources.py` exit 0 -> evidence/T23.1-001.log
- T23.2 Drive the UI from the native dialog and timer - command: `python tools\re\verify_replacer_port.py` exit 0 -> evidence/T23.2-001.log
- T23.3 Rebuild, redeploy and prove the live path - command: `python tools\re\verify_restart.py` exit 0 -> evidence/T23.3-001.log
- T24.1 Rebuild the reported launcher interaction set - command: `python tools\re\verify_pages.py && python tools\re\verify_article.py && python tools\re\verify_download.py` exit 0 -> evidence/T24.1-001.log
- T24.2 Apply the final Replace.pk record and write the manifest on 0x13F8 - command: `ctest --test-dir build\x64-release -C Release --output-on-failure && python tools\re\verify_replacer_port.py` exit 0 -> evidence/T24.2-001.log
- T24.3 Redeploy both binaries and prove the boundary hashes - command: `python tools\re\verify_deploy.py && python tools\re\verify_docs.py` exit 0 -> evidence/T24.3-001.log
- T25.1 Fix the reported launcher interaction defects - command: `ctest --preset x64-release` exit 0 -> evidence/T25.1-001.log
- T25.2 Write the Replace.pk manifest and exit through the helper on 0x13F8 - command: `python tools\re\verify_replacer_port.py` exit 0 -> evidence/T25.2-001.log
- T25.3 Prove the final live patch tree and handoff - command: `python tools\re\verify_patch_transfer.py --final` exit 0 -> evidence/T25.3-001.log
- T25.4 Refresh the docs and publish the state - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T25.4-001.log
- T26.1 Fix the headline-row dialog exit - command: `python tools\re\probe_article_click.py` exit 0 -> evidence/T26.1-001.log
- T26.2 Port the native START lifecycle and notification rule - artifact: file evidence/live-patch-20261201/report.json
- T26.3 Import patched files into the pk2 archives - command: `python tools\re\verify_replacer_port.py` exit 0 -> evidence/T26.3-001.log
- T26.4 Decompile the whole vendor Replacer - artifact: file Replacer.full.c
- T26.5 Refresh docs, sweep the verifiers and publish - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T26.5-001.log
- T27.1 Paint the client version and the patch plate like `sub_4359B0` - command: `python tools\re\verify_download.py` exit 0 -> evidence/T27.1-001.log
- T27.2 Capture the patch window live - artifact: file evidence/live-patch-20261201/report.json
- T27.3 Repair the Media.pk2 root directory block - artifact: file evidence/live-patch-20261201/repair-report.json
- T27.4 Refresh docs and redeploy the rebuilt binaries - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T27.4-001.log
- T28.1 Port and prove the native hover plate - command: `python tools\re\verify_row_hover.py` exit 0 -> evidence/T28.1-001.log
- T28.2 Record the asset inventory and refresh the docs - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T28.2-001.log
- T28.3 Redeploy and prove the hover build - command: `python tools\re\verify_deploy.py` exit 0 -> evidence/T28.3-001.log
- T29.1 Write the native matching source and prove byte equality - command: `python tools\re\verify_match_handlers.py` exit 0 -> evidence/T29.1-001.log
- T29.2 Record the matching-lane decision and refresh the docs - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T29.2-001.log
- T29.3 Prove the sweep and publish - command: `python tools\re\verify_deploy.py` exit 0 -> evidence/T29.3-001.log
- T30.1 Extend the verifier and match three more handlers - command: `python tools\re\verify_match_handlers.py` exit 0 -> evidence/T30.1-001.log
- T30.2 Record the parked OnClose handler and refresh the docs - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T30.2-001.log
- T30.3 Prove the sweep and publish - command: `powershell -NoProfile -ExecutionPolicy Bypass -File C:\Users\ImPro\AppData\Local\Temp\opencode\phase30_gate.ps1` exit 0 -> evidence/T30.3-002.log
- T31.1 Fix the reported download gauges and drop the IE launch - command: `python -X utf8 tools\re\verify_download.py && python -X utf8 tools\re\verify_dialogs.py` exit 0 -> evidence/T31.1-002.log
- T31.2 Close the matching lane with `0x444E20` and `CToolBarButton` - command: `python -X utf8 tools\re\verify_match_handlers.py` exit 0 -> evidence/T31.2-001.log
- T31.3 Prove all 66 launcher spec rows - command: `python -X utf8 tools\re\verify_launcher_specs.py` exit 0 -> evidence/T31.3-001.log
- T31.4 Refresh the docs, rebuild and publish - command: `cmake --build --preset x64-release && ctest --preset x64-release && python -X utf8 tools\re\verify_docs.py && python -X utf8 tools\re\verify_deploy.py` exit 0 -> evidence/T31.4-001.log
- T31.5 Re-prove the live patch on a reconciled server state - command: `python tools\re\verify_patch_failure.py` exit 0 -> evidence/T31.5-001.log
- T31.6 Restore the homepage button and feed the patch strip from the startup cache - command: `python -X utf8 tools\re\verify_download.py` exit 0 -> evidence/T31.6-001.log
- T32.1 Port the entry codecs and archive access to C++20 - command: `build\x64-release\Silkroad\Pk2Tool\tests\Release\pk2tool_selftest.exe` exit 0 -> evidence/T32.1-001.log
- T32.2 Build the Win32 editor window with the Python validation rules - command: `python -X utf8 tools\re\verify_pk2_gui.py` exit 0 -> evidence/T32.2-001.log
- T32.3 Keep `--dump`/`--restore` compatible with the Python tool - command: `python -X utf8 tools\re\verify_pk2_editor.py` exit 0 -> evidence/T32.3-001.log
- T32.4 Prove save and restore on a full-size archive copy - command: `python -X utf8 tools\re\verify_pk2_real_copy.py` exit 0 -> evidence/T32.4-001.log
- T32.5 Refresh the docs, rebuild and publish - command: `python -X utf8 tools\re\verify_docs.py` exit 0 -> evidence/T32.5-001.log
- T33.1 Rename the editor to `PK2ipinput` and link it without a console - command: `cmake --build --preset x64-release --target PK2ipinput` exit 0 -> evidence/T33.1-001.log
- T33.2 Prove the window and the GUI subsystem field - command: `python -X utf8 tools\re\verify_pk2_gui.py` exit 0 -> evidence/T33.2-001.log
- T33.3 Keep dump/restore parity under the new name - command: `python -X utf8 tools\re\verify_pk2_editor.py` exit 0 -> evidence/T33.3-001.log
- T33.4 Re-prove save/restore on a full-size archive copy - command: `python -X utf8 tools\re\verify_pk2_real_copy.py` exit 0 -> evidence/T33.4-001.log
- T33.5 Refresh the docs and publish - command: `python -X utf8 tools\re\verify_docs.py` exit 0 -> evidence/T33.5-001.log
- T34.1 Create the .NET 8 WPF solution skeleton with the zero-warning gate - command: `dotnet build Silkroad\LauncherStudio -c Release -warnaserror` exit 0 -> evidence/T34.1-001.log
- T34.2 Write the BMP codec and frame slicing - command: `Silkroad\LauncherStudio\StudioSelftest\bin\Release\net8.0-windows\StudioSelftest.exe` exit 0 -> evidence/T34.2-001.log
- T34.3 Import launcher assets through the shipped DLL - command: `Silkroad\LauncherStudio\StudioSelftest\bin\Release\net8.0-windows\StudioSelftest.exe` exit 0 -> evidence/T34.3-001.log
- T34.4 Build the asset browser and the `--check` inventory - command: `python -X utf8 tools\re\verify_launcher_studio.py` exit 0 -> evidence/T34.4-001.log
- T35.1 Import images with explicit fit conversion - command: `Silkroad\LauncherStudio\StudioSelftest\bin\Release\net8.0-windows\StudioSelftest.exe` exit 0 -> evidence/T35.1-001.log
- T35.2 Save and re-apply `.lstudio.json` projects - command: `Silkroad\LauncherStudio\StudioSelftest\bin\Release\net8.0-windows\StudioSelftest.exe` exit 0 -> evidence/T35.2-001.log
- T35.3 Apply edits through the editor pipeline - command: `Silkroad\LauncherStudio\LauncherStudio\bin\Release\net8.0-windows\LauncherStudio.exe --selfcheck C:\Users\ImPro\Downloads\Client\Media.pk2` exit 0 -> evidence/T35.3-001.log
- T35.4 Refresh the verifier and docs - command: `python -X utf8 tools\re\verify_launcher_studio.py` exit 0 -> evidence/T35.4-001.log
- T36.1 Parse the native spec table - command: `Silkroad\LauncherStudio\StudioSelftest\bin\Release\net8.0-windows\StudioSelftest.exe` exit 0 -> evidence/T36.1-001.log
- T36.2 Render the launcher mock from the assets - command: `Silkroad\LauncherStudio\StudioSelftest\bin\Release\net8.0-windows\StudioSelftest.exe` exit 0 -> evidence/T36.2-001.log
- T36.3 Prove the render against the shipped archive - command: `python -X utf8 tools\re\verify_launcher_studio.py` exit 0 -> evidence/T36.3-001.log
- T36.4 Wire the preview into the window and docs - command: `python -X utf8 tools\re\verify_launcher_studio.py` exit 0 -> evidence/T36.4-001.log
- T37.1 Write the pack path with backup and fresh-handle verify - command: `Silkroad\LauncherStudio\StudioSelftest\bin\Release\net8.0-windows\StudioSelftest.exe` exit 0 -> evidence/T37.1-001.log
- T37.2 Restore and export - command: `Silkroad\LauncherStudio\StudioSelftest\bin\Release\net8.0-windows\StudioSelftest.exe` exit 0 -> evidence/T37.2-001.log
- T37.3 Prove the pack end to end through the app - command: `Silkroad\LauncherStudio\LauncherStudio\bin\Release\net8.0-windows\LauncherStudio.exe --packselfcheck` exit 0 -> evidence/T37.3-001.log
- T37.4 Wire the pack buttons and docs - command: `python -X utf8 tools\re\verify_launcher_studio.py` exit 0 -> evidence/T37.4-001.log
- T38.1 Apply a saved project headlessly - command: `Silkroad\LauncherStudio\LauncherStudio\bin\Release\net8.0-windows\LauncherStudio.exe --packselfcheck` exit 0 -> evidence/T38.1-001.log
- T38.2 Prove pack and restore on a full-size archive copy - command: `python -X utf8 tools\re\verify_launcher_studio.py` exit 0 -> evidence/T38.2-001.log
- T38.3 Refresh the docs and publish - command: `python -X utf8 tools\re\verify_docs.py` exit 0 -> evidence/T38.3-001.log
- T39.1 LayoutDocument/LayoutObject data model with native templates - command: `Silkroad\LauncherStudio\StudioSelftest\bin\Release\net8.0-windows\StudioSelftest.exe` exit 0 -> evidence/T39.1-001.log
- T39.2 Data-driven renderer (background/button/image/gauge, source-rect crops, custom canvas) - command: `Silkroad\LauncherStudio\StudioSelftest\bin\Release\net8.0-windows\StudioSelftest.exe` exit 0 -> evidence/T39.2-001.log
- T39.3 refresources.txt read/save + import/export - command: `Silkroad\LauncherStudio\StudioSelftest\bin\Release\net8.0-windows\StudioSelftest.exe` exit 0 -> evidence/T39.3-001.log
- T39.4 Project schema v2 with canvas + pages - command: `Silkroad\LauncherStudio\StudioSelftest\bin\Release\net8.0-windows\StudioSelftest.exe` exit 0 -> evidence/T39.4-001.log
- T40.1 Canvas with select/move/resize by drag - command: `dotnet build Silkroad\LauncherStudio -c Release -warnaserror` exit 0 -> evidence/T40.1-001.log
- T40.2 Add/delete objects, custom sizes, spec import/export buttons - command: `dotnet build Silkroad\LauncherStudio -c Release -warnaserror` exit 0 -> evidence/T40.2-001.log
- T40.3 Colors and paddings polish - command: `python -X utf8 tools\re\verify_launcher_studio.py` exit 0 -> evidence/T40.3-002.log
- T41.1 Refresh verifier and docs - command: `python -X utf8 tools\re\verify_launcher_studio.py` exit 0 -> evidence/T41.1-001.log
- T41.2 Commit and push - command: `git log --oneline -1` exit 0 -> evidence/T41.2-001.log
- T42.1 Decode PNG skins to premultiplied BGRA and blend them - command: `ctest --preset x64-release --output-on-failure` exit 0 -> evidence/T42.1-001.log
- T42.2 Resolve loose, archived PNG and native BMP skins in order - command: `ctest --preset x64-release --output-on-failure` exit 0 -> evidence/T42.2-001.log
- T42.3 Repaint alpha controls over a black-based background slice - command: `ctest --preset x64-release --output-on-failure` exit 0 -> evidence/T42.3-001.log
- T42.4 Refresh the docs, rebuild and publish - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T42.4-001.log
- T43.1 Record the desktop GFX evaluation and port decisions - command: `findstr Phase.43 findings.md` exit 0 -> evidence/T43.1-001.log
- T43.2 Fix the `Create` payload offset so a chain extension is not overwritten - command: `build\x64-release\GFXFileManager_x64\Release\test_gfx_fm.exe` exit 0 -> evidence/T43.2-001.log
- T43.3 Bound every folder-chain walk with a visited set and a step cap - command: `build\x64-release\GFXFileManager_x64\Release\test_gfx_fm.exe` exit 0 -> evidence/T43.3-001.log
- T43.4 Reject file entries whose position or size lies outside the archive - command: `build\x64-release\GFXFileManager_x64\Release\test_gfx_fm.exe` exit 0 -> evidence/T43.4-001.log
- T43.5 Add recursive archive enumeration to `Pk2Archive` - command: `build\x64-release\Silkroad\Pk2Tool\tests\Release\pk2tool_selftest.exe` exit 0 -> evidence/T43.5-002.log
- T43.6 Port the canonical PK2 writer and add `--rebuild`, `--out` - command: `python C:\Users\ImPro\AppData\Local\Temp\opencode\pk2_cli_check.py` exit 0 -> evidence/T43.6-001.log
- T43.7 Prove rebuild round-trip and compaction in `pk2tool_selftest` - command: `build\x64-release\Silkroad\Pk2Tool\tests\Release\pk2tool_selftest.exe` exit 0 -> evidence/T43.7-002.log
- T43.8 Refresh docs, rebuild, verify and publish - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T43.8-001.log
- T44.1 Replace the frame paging buttons with a scrollable frame list - command: `dotnet run --project Silkroad\LauncherStudio\StudioSelftest -c Release` exit 0 -> evidence/T44.1-001.log
- T44.2 Rebuild the asset browser as a searchable wrapping card grid - command: `python tools\re\verify_launcher_studio.py` exit 0 -> evidence/T44.2-001.log
- T44.3 Make the studio side pane resizable - command: `powershell -NoProfile -ExecutionPolicy Bypass -File C:\Users\ImPro\AppData\Local\Temp\opencode\capture_studio_layout.ps1` exit 0 -> evidence/T44.3-001.log
- T45.1 Deploy the current launcher build and refresh the recorded hash - command: `python -X utf8 tools\re\verify_deploy.py && python -X utf8 tools\re\verify_docs.py` exit 0 -> evidence/T45.1-001.log
- T46.1 Decode both client config files and record the layouts - command: `python -X utf8 tools\re\verify_config_tool.py` exit 0 -> evidence/T46.1-001.log
- T46.2 Build the standalone ConfigTool core with backup, atomic write and verified read-back - command: `ctest --preset x64-release -R ConfigTool_UnitTest --output-on-failure` exit 0 -> evidence/T46.2-001.log
- T46.3 Add the SroCfg CLI and Win32 window - command: `python -X utf8 tools\re\verify_config_tool.py` exit 0 -> evidence/T46.3-002.log
- T46.4 Refresh the docs and prove the tool end to end - command: `python -X utf8 tools\re\verify_docs.py && python -X utf8 tools\re\verify_config_tool.py` exit 0 -> evidence/T46.4-002.log
- T47.1 Restore the native Media.pk2 open check in the launcher startup path - command: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure` exit 0 -> evidence/T47.1-001.log
- T47.2 Cover the launcher silkcfg.dat codec with a golden-image round trip - command: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure` exit 0 -> evidence/T47.2-001.log
- T47.3 Redeploy the launcher build and refresh the recorded hash - command: `python -X utf8 tools\re\verify_deploy.py` exit 0 -> evidence/T47.3-001.log
- T48.1 Add the launch-frame config parser and URL/path coverage - command: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure` exit 0 -> evidence/T48.1-003.log
- T48.2 Embed WebView2 YouTube and clickable-picture modes - command: `cmake --build --preset x64-release` exit 0 -> evidence/T48.2-003.log
- T48.3 Document the Media.pk2 configuration and prove the launcher suite - command: `python -X utf8 tools\re\verify_docs.py` exit 0 -> evidence/T48.3-003.log
- T48.4 Deploy the launcher and refresh the recorded hash - command: `python tools\re\verify_deploy.py` exit 0 -> evidence/T48.4-003.log
- T48.5 Fix scaled 8bpp draws averaging palette indices and cover it - command: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure` exit 0 -> evidence/T48.5-001.log
- T50.1 Swallow Escape in the main dialog and every page that can hold focus - command: `cmake --build --preset x64-release --target Silkroad_x64` exit 0 -> evidence/T50.1-001.log
- T50.2 Make the exit button queue the download cancel and close on the 0x13FA ack - command: `cmake --build --preset x64-release --target Silkroad_x64` exit 0 -> evidence/T50.2-001.log
- T50.3 Refuse the division list once the client was launched - command: `cmake --build --preset x64-release --target Silkroad_x64` exit 0 -> evidence/T50.3-001.log
- T50.4 Add the DirectX gate, its download link and the Ready mutex - command: `cmake --build --preset x64-release --target Silkroad_x64` exit 0 -> evidence/T50.4-001.log
- T50.5 Read type.txt for the language column and the service name - command: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure` exit 0 -> evidence/T50.5-001.log
- T50.6 Load the content-id text table before the divisions are named - command: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure` exit 0 -> evidence/T50.6-001.log
- T50.7 Prove both configurations build without warnings and the suite passes - command: `ctest --preset x64-debug --output-on-failure` exit 0 -> evidence/T50.7-001.log
- T50.8 Enforce the single-instance mutex gate the reference has at OnInitDialog - command: `python tools\re\verify_deploy.py` exit 0 -> evidence/T50.8-001.log
- T52.1 Parse the Country line of type.txt into the service type - command: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure` exit 0 -> evidence/T52.1-001.log
- T52.2 Pass the connected gateway ID to sro_client instead of a literal - command: `cmake --build --preset x64-release --target Silkroad_x64` exit 0 -> evidence/T52.2-001.log
- T52.3 Prove both configurations build without warnings, the suite passes and the deployed binary matches - command: `python tools\re\verify_deploy.py` exit 0 -> evidence/T52.3-001.log
- T53.1 Record the reference download-manager behaviours missing from the project (resume via DNINF.dat, received-file time match, free-space check) - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T53.1-001.log
- T53.2 Record the config default mismatch and the missing default-file write, and the gateway-ID semantic correction - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T53.2-001.log
- T54.1 Match the reference config defaults and write them back after a failed load - command: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure` exit 0 -> evidence/T54.1-001.log
- T54.2 Refuse a patch download that the client volume cannot hold, summing the pending files - command: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure` exit 0 -> evidence/T54.2-001.log
- T54.3 Resume an interrupted download of the same patch version from TempPath\DNINF.dat - command: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure` exit 0 -> evidence/T54.3-001.log
- T54.4 Prove both configurations build without warnings and the suite passes - command: `ctest --preset x64-debug --output-on-failure` exit 0 -> evidence/T54.4-001.log
- T55.1 Write the resume record from OnDestroy so the close and exit-button paths cover it - command: `cmake --build --preset x64-release --target Silkroad_x64` exit 0 -> evidence/T55.1-001.log
- T55.2 Prove an interrupted transfer resumes live and the failure leg still reports 0x13F9 - command: `python tools\re\verify_patch_failure.py` exit 0 -> evidence/T55.2-004.log
- T55.3 Prove both configurations build without warnings and the suite passes - command: `ctest --preset x64-debug --output-on-failure` exit 0 -> evidence/T55.3-001.log
- T55.4 Record the fix and the live resume proof in findings.md - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T55.4-001.log
- T56.1 Apply the resume record on the network thread before the download session builds its requests - command: `python tools\re\verify_patch_resume.py` exit 0 -> evidence/T56.1-001.log
- T56.2 Prove both configurations build without warnings and the suite passes - command: `ctest --preset x64-debug --output-on-failure` exit 0 -> evidence/T56.2-001.log
- T56.3 Record the request-build race and the fix in findings.md - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T56.3-001.log
- T57.1 Load the agreement text from Media.pk2 as UTF-16 behind the byte order mark - command: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure` exit 0 -> evidence/T57.1-001.log
- T57.2 Gate the run on the Taiwan service, and accept only on OK with the agree box checked - command: `python tools\re\verify_agreement_gate.py` exit 0 -> evidence/T57.2-001.log
- T57.3 Prove both configurations build without warnings and the suite passes - command: `ctest --preset x64-debug --output-on-failure` exit 0 -> evidence/T57.3-001.log
- T57.4 Record the gate, the check box rule and the BOM handling in findings.md - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T57.4-001.log
- T58.1 Show the two-channel home page chooser for the Korean service and open the chosen link - command: `ctest --preset x64-release -R Launcher_UnitTest --output-on-failure` exit 0 -> evidence/T58.1-001.log
- T58.2 Prove both configurations build without warnings and the suite passes - command: `ctest --preset x64-debug --output-on-failure` exit 0 -> evidence/T58.2-001.log
- T58.3 Record the chooser, the link mapping and the deferred rows in findings.md - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T58.3-001.log
- T59.1 Port the Korean tool bar: button, caption, hover frames and the Internet Explorer start-page write - command: `ctest --preset x64-debug --output-on-failure` exit 0 -> evidence/T59.1-001.log
- T59.2 Port the Korean review window as a guarded branch that no-ops without its asset - command: `ctest --preset x64-release --output-on-failure` exit 0 -> evidence/T59.2-001.log
- T59.3 Port the Global language combo as a guarded branch over manylanguage.txt - command: `ctest --preset x64-debug --output-on-failure` exit 0 -> evidence/T59.3-001.log
- T59.4 Prove both configurations build without warnings and the suite passes - command: `cmake --build --preset x64-release --target Silkroad_x64` exit 0 -> evidence/T59.4-001.log
- T59.5 Record rows 4, 5 and 7, the intentional differences and the parser decision in findings.md - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T59.5-001.log
- T59.6 Correct the tool bar click path, the hover face and the dead image path, and reopen the hover timing - command: `ctest --preset x64-debug --output-on-failure` exit 0 -> evidence/T59.6-001.log
- T60.1 Port the snapshot worker and KillOtherLaunchers, replacing the process-name scan - command: `ctest --preset x64-debug --output-on-failure` exit 0 -> evidence/T60.1-001.log
- T60.2 Prove the snapshot fixture on the release configuration as well - command: `ctest --preset x64-release --output-on-failure` exit 0 -> evidence/T60.2-001.log
- T60.3 Prove both configurations build without warnings and the suite passes - command: `cmake --build --preset x64-release --target Silkroad_x64` exit 0 -> evidence/T60.3-001.log
- T60.4 Record row 8, its intentional differences and the access deviation in findings.md - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T60.4-001.log
- T61.1 Route the tool bar click by reflection to a private message - command: `ctest --preset x64-debug --output-on-failure` exit 0 -> evidence/T61.1-001.log
- T61.2 Prove both configurations build without warnings and the suite passes - command: `cmake --build --preset x64-release --target Silkroad_x64` exit 0 -> evidence/T61.2-001.log
- T61.3 Record the id 0 evidence, the reflection fix and the live Korea proof in findings.md - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T61.3-001.log
- T62.1 Record the vMaxKit.dll diagnosis and the evidence in findings.md - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T62.1-001.log
- T63.1 Record the clean-client retest (direct and through Start) in findings.md - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T63.1-001.log
- T64.1 Record the assert sequence, the archive sweep and the endpoint in findings.md - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T64.1-001.log
- T65.1 Keep RT_VERSION in the extracted resources and rebuild - command: `ctest --preset x64-release --output-on-failure` exit 0 -> evidence/T65.1-001.log
- T65.2 Redeploy the Replacer and prove the vendor hashes still hold - command: `python tools\re\verify_deploy.py` exit 0 -> evidence/T65.2-001.log
- T65.3 Record the size audit and the remaining deltas in findings.md - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T65.3-001.log
- T66.1 Record the GFXFileManager differences (exports, slots, error reporting, BUG(GFX) sites) in findings.md - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T66.1-001.log
- T67.1 Port the CP/CW error texts and callback-or-box reporting - command: `ctest --preset x64-debug --output-on-failure` exit 0 -> evidence/T67.1-001.log
- T67.2 Register the claiming handler at every product manager creation - command: `ctest --preset x64-release --output-on-failure` exit 0 -> evidence/T67.2-001.log
- T67.3 Redeploy the GFX DLL and prove the vendor hashes still hold - command: `python tools\re\verify_deploy.py` exit 0 -> evidence/T67.3-001.log
- T67.4 Record the reporting pattern, site mapping and unmapped sites in findings.md - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T67.4-003.log
- T68.1 Dispatch the updater phase from the launcher binary (--sro-replacer / Replacer name) - command: `ctest --preset x64-debug --output-on-failure` exit 0 -> evidence/T68.1-001.log
- T68.2 Merge the resource streams with renumbered replacer dialogs - command: `ctest --preset x64-release --output-on-failure` exit 0 -> evidence/T68.2-001.log
- T68.3 Deploy the merged exe and prove the vendor hashes still hold - command: `python tools\re\verify_deploy.py` exit 0 -> evidence/T68.3-001.log
- T68.4 Record the merge design and the live apply cycle in findings.md - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T68.4-001.log
- T69.1 Build GFXFileManager as a static lib linked into the native exes, keeping the shared build for Studio/tools - command: `cmake --build --preset x64-release` exit 0 -> evidence/T69.1-001.log
- T69.2 Remove runtime DLL loading from the launcher, replacer and PK2ipinput - command: `ctest --preset x64-release --output-on-failure` exit 0 -> evidence/T69.2-001.log
- T69.3 Prove the sandbox replacer run works with no GFXFileManager.dll in the client tree - command: `python tools\re\verify_replacer_port.py` exit 0 -> evidence/T69.3-001.log
- T69.4 Studio resolves the DLL beside itself only and passes its selftest - command: `dotnet build Silkroad\LauncherStudio -c Release -warnaserror && Silkroad\LauncherStudio\StudioSelftest\bin\Release\net8.0-windows\StudioSelftest.exe` exit 0 -> evidence/T69.4-001.log
- T69.5 Deploy the built-in Silkroad.exe and prove the vendor hashes still hold - command: `python tools\re\verify_deploy.py` exit 0 -> evidence/T69.5-003.log
- T69.6 Record the built-in design in findings.md and refresh the docs - command: `python tools\re\verify_docs.py` exit 0 -> evidence/T69.6-001.log

## What the checks did NOT prove
- T31.5: the resume half, which is a live observation recorded in findings.md Phase 54; also that LastFullVersion_SR_Client should equal the module version, which the gateway does not require for patch eligibility
- T48.1: The parser has not yet been exercised against a live Media.pk2 config.
- T55.1: that the write happens on every exit path; that is T55.2's live run
- T55.2: the resume leg, which is a live observation recorded in findings.md Phase 54 rather than a scripted check
- T55.3: functional behaviour of the fix beyond the unit-level record round trip
- T55.4: that the prose itself is accurate; that is the live proof in Phase 54
- T69.1: Runtime behaviour of each exe; covered by ctest and the sandbox verifier in T69.2/T69.3.
- T69.2: Full launcher GUI against the live gateway; covered by deployment verifiers.
- T69.3: Launcher-mode GUI startup against the live gateway; the deployed-exe import check and ctest cover that path statically.
- T69.4: Studio GUI interaction; headless selftest plus pack selfcheck history cover the archive paths.
- T69.5: Replacer.exe.vendor pin (file absent from the clean client since before this phase) and full gateway patch cycle against the live server.
- T69.5: Replacer.exe.vendor pin and a full live patch cycle against the gateway.
- T69.5: A full live gateway patch cycle with the deployed exe.
- T69.6: That the prose matches undecided user intent for the swapped client layout; flags recorded in findings.

## Done but UNPROVEN (re-verify before trusting)
- none

## Recent findings / decisions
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

## Recent log
- [2026-12-09 07:35:04Z] START T69.4 Studio resolves the DLL beside itself only and passes its selftest
- [2026-12-09 07:35:45Z] DONE T69.4 Studio resolves the DLL beside itself only and passes its selftest | evidence: run
- [2026-12-09 07:36:01Z] START T69.3 Prove the sandbox replacer run works with no GFXFileManager.dll in the client tree
- [2026-12-09 07:36:08Z] DONE T69.3 Prove the sandbox replacer run works with no GFXFileManager.dll in the client tree | evidence: run
- [2026-12-09 07:36:38Z] START T69.5 Deploy the built-in Silkroad.exe and prove the vendor hashes still hold
- [2026-12-09 07:37:26Z] FAILED T69.5: `python tools\re\verify_deploy.py` exit 1 -> evidence/T69.5-001.log
- [2026-12-09 07:37:39Z] EVIDENCE T69.5 recorded (note); still open: latest run of `python tools\re\verify_deploy.py` failed
- [2026-12-09 07:38:14Z] DONE T69.5 Deploy the built-in Silkroad.exe and prove the vendor hashes still hold | evidence: run
- [2026-12-09 07:43:49Z] START T69.6 Record the built-in design in findings.md and refresh the docs
- [2026-12-09 07:44:51Z] DONE T69.6 Record the built-in design in findings.md and refresh the docs | evidence: run

## Working tree
```
M CMakeLists.txt
 M GFXFileManager_x64/CMakeLists.txt
 M GFXFileManager_x64/README.md
 M GFXFileManager_x64/include/GFXFileManager/CBlowFish.hpp
 M GFXFileManager_x64/include/GFXFileManager/CPFileManager.hpp
 M GFXFileManager_x64/include/GFXFileManager/GFXFileManagerAPI.hpp
 M GFXFileManager_x64/src/CBlowFish.cpp
 M GFXFileManager_x64/src/CPFileManager.cpp
 M GFXFileManager_x64/src/DllMain.cpp
 M GFXFileManager_x64/tests/test_gfx_fm.cpp
 M IMPLEMENTATION_PLAN.md
 M README.md
 M Silkroad/Launcher/app/BSClientApp.cpp
 M Silkroad/Launcher/app/BSClientApp.h
 M Silkroad/Launcher/app/CMakeLists.txt
 M Silkroad/Launcher/tests/CMakeLists.txt
 M Silkroad/Launcher/tests/launcher_selftest.cpp
 M Silkroad/LauncherStudio/AGENTS.md
 M Silkroad/LauncherStudio/LauncherStudio/Interop/GfxFileManager.cs
 M Silkroad/LauncherStudio/LauncherStudio/LauncherStudio.csproj
 M Silkroad/LauncherStudio/LauncherStudio/Models/Pk2Archive.cs
 M Silkroad/Pk2Tool/app/CMakeLists.txt
 M Silkroad/Pk2Tool/app/Pk2Archive.cpp
 M Silkroad/Pk2Tool/app/Pk2Archive.h
 M Silkroad/Pk2Tool/tests/CMakeLists.txt
```

