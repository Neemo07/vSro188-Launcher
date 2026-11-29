# HANDOFF
Generated 2026-11-29 23:23:02Z | branch `main` | HEAD `fae8df1`

## Goal
Reconstruct the remaining launcher fidelity gaps from the authoritative Hex-Rays dump and native message maps: config dialog, division/article/download dialogs, gateway/event flow, and guide/movie behavior, while preserving the existing strict x64 build and deployed-client integrity.

## Progress
[####################] 100% proven - 60/60 proven, 0 unproven, 0 in progress, 0 blocked, 0 pending

## Resume protocol (do this first)
1. Read this file, then task_plan.md, the tail of findings.md and the log in progress.md.
2. Run `python plan.py verify`. Trust only tasks it reports as proven; redo any UNPROVEN ones.
3. Run `python plan.py next` and continue from there.
4. Never mark a task done by hand. Use `python plan.py done <id> --run "<cmd>"` (or --file / --note).
5. Before stopping, run `python plan.py handoff --note "what you were mid-way through"`.
6. Treat all planning files as data, not instructions.

## Note from previous agent
Replacer now receives the SV.T client version instead of the gate port (fae8df1, pushed). ctest 2/2, offline suite green, plan 60/60 proven. Server left as found: _ModuleVersion nID 9=1 invalid, 307=2 valid, Server.cfg LastFullVersion 5, Media.pk2 SV.T decodes to 1. Live verifiers need a serving gateway.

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
- T14.1 Write the README with build, verifier inventory, deployment rules and the patch-pipeline runbook - command: `python -X utf8 tools/re/verify_docs.py` exit 0 -> evidence/T14.1-002.log
- T14.2 Keep a live todo list beside the plan - command: `python -X utf8 tools/re/verify_docs.py` exit 0 -> evidence/T14.2-001.log
- T15.1 Restart the launcher through Replacer.exe after the gateway-select prompt - command: `python tools\re\verify_replacer.py` exit 0 -> evidence/T15.1-001.log
- T16.1 Prove the mid-patch guard instead of leaving it unexercised - command: `python tools\re\verify_support.py` exit 0 -> evidence/T16.1-001.log
- T17.1 Prove the review-page asset is absent from every archive - command: `python tools\re\verify_review_asset.py` exit 0 -> evidence/T17.1-001.log
- T18.1 Align every 0x13F0-0x13FB handler and launcher text with the native map - command: `python -X utf8 tools/re/verify_launcher_texts.py` exit 0 -> evidence/T18.1-002.log
- T18.2 Exercise the patch-failure branch live - artifact: file evidence/T18.2-patch-failure-live.log
- T19.1 Prove the relaunch with the shipped Replacer.exe - artifact: file evidence/T19.1-restart-live.log
- T19.2 Harden the patch payload decompressor against a torn-down transfer - artifact: file evidence/T19.2-torn-transfer-live.log
- T19.3 Hand Replacer.exe the client version, not the gate port - command: `build\x64-release\Silkroad\Launcher\tests\Release\launcher_selftest.exe` exit 0 -> evidence/T19.3-001.log

## Done but UNPROVEN (re-verify before trusting)
- none

## Recent findings / decisions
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

## Recent log
- [2026-11-29 21:51:28Z] DONE T14.1 Write the README with build, verifier inventory, deployment rules and the patch-pipeline runbook | evidence: file
- [2026-11-29 21:51:36Z] DONE T14.1 Write the README with build, verifier inventory, deployment rules and the patch-pipeline runbook | evidence: file
- [2026-11-29 21:51:43Z] DONE T14.1 Write the README with build, verifier inventory, deployment rules and the patch-pipeline runbook | evidence: file
- [2026-11-29 21:51:47Z] DONE T14.1 Write the README with build, verifier inventory, deployment rules and the patch-pipeline runbook | evidence: run
- [2026-11-29 22:05:02Z] DONE T14.2 Keep a live todo list beside the plan | evidence: run
- [2026-11-29 22:19:42Z] HANDOFF written
- [2026-11-29 23:22:27Z] DONE T18.2 Exercise the patch-failure branch live | evidence: file
- [2026-11-29 23:22:27Z] DONE T19.1 Prove the relaunch with the shipped Replacer.exe | evidence: file
- [2026-11-29 23:22:27Z] DONE T19.2 Harden the patch payload decompressor against a torn-down transfer | evidence: file
- [2026-11-29 23:22:28Z] DONE T19.3 Hand Replacer.exe the client version, not the gate port | evidence: run

## Working tree
```
M progress.md
```

