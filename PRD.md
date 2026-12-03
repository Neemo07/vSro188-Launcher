# PRD — Silkroad Launcher Studio (v1)

A C# / .NET 8 WPF application that lets a server owner design custom launcher
skins for the reconstructed vSRO 1.188 launcher and pack them into `Media.pk2`
without touching code.

The launcher reads every visual from BMP payloads stored under `Launcher\`
inside `Media.pk2` (the `.dat` files are plain `BITMAPFILEHEADER` +
`BITMAPINFOHEADER` images, sometimes horizontal or vertical frame strips). The
studio treats those assets as the design surface: import images, map them to
asset slots, preview the result with the exact geometry the C++ launcher paints,
and write the changed entries back through the shipped `GFXFileManager.dll`.

## Users and the workflow that proves value

One user: the server owner designing a skin on Windows, with the client folder
at hand.

1. Open `Media.pk2` (read-only) — the studio imports the current `Launcher\*`
   assets and shows them in a browser.
2. Replace images: drag a PNG/BMP onto an asset slot; the studio converts it to
   the asset's native BMP form (size, bpp, palette, frame layout).
3. Preview: a pixel-true mock of the 700x419 launcher window, painted from the
   edited assets at the native spec rectangles.
4. Save the project (JSON + image files beside it).
5. Pack: write the changed entries into `Media.pk2` with a backup, then verify
   by reading them back.

## Functional requirements

- **FR1 Archive import** — open an archive read-only, enumerate `Launcher\*.dat`,
  decode every asset to a bitmap. Missing assets appear as placeholders and are
  skipped at pack time.
- **FR2 Asset editor** — per-asset import of PNG/BMP/JPEG, converted to the
  asset's native size, bpp and palette. A size mismatch is resolved explicitly
  (scale to fit, crop, or letterbox) and the chosen semantics are recorded in
  the project.
- **FR3 Frame strips** — assets the launcher slices (gauges, scroll buttons,
  focus/select plates) keep their frame count and direction (horizontal or
  vertical); the editor shows every frame and slices on export exactly like
  `CDIB::LoadFrameFromMemory` / `LoadVerticalFrameFromMemory` (width/frames,
  height/frames).
- **FR4 Pixel-true preview** — the main-window mock paints the background
  variant, button skins, article viewer, scrollbars, patch plate, gauges and the
  division window at the rectangles from `tools/re/fixtures/refresources.txt`
  (the same specs the C++ launcher uses). The `bg_N` / `homepage_N` variant is
  picked per project (the native launcher picks one at random per process and
  uses it for both).
- **FR5 Project files** — a `.lstudio.json` project beside an asset folder
  records the archive path, per-asset source images, conversion choices and
  frame counts. Projects are diff-friendly text.
- **FR6 Pack with backup** — writing backs the previous bytes up to
  `<archive>.launcher_assets.json` (the same JSON shape `PK2ipinput` writes:
  `archive` + base64 `entries`, missing entries as `null`), writes only the
  changed entries, then re-reads them through a fresh handle and compares before
  reporting success.
- **FR7 Restore** — restore the last backup; only known `Launcher\*.dat` entry
  names are accepted, so backups written by the studio and by `PK2ipinput` are
  interchangeable in format.
- **FR8 Export folder** — write the designed assets as plain files for manual
  import with other tooling, without touching the archive.
- **FR9 Drag and drop** — image files drop onto asset slots.
- **FR10 Revert** — every asset slot can revert to the state imported from the
  archive.
- **FR11 Modern studio UI** — English-only, dark theme, asset grid with live
  thumbnails, docked preview, status bar. WPF with hand-rolled MVVM (no
  external NuGet packages in v1).

## Asset inventory (v1 edit targets)

Preloaded by the launcher (`kLauncherAssets`, 24) plus the division-window set:

| Asset | Role |
|---|---|
| `bg_1/2/3.dat` | main window background variants |
| `homepage_1/2/3.dat` | HOME button frames (paired with the bg variant) |
| `start.dat`, `option.dat`, `exit.dat`, `guide.dat`, `movie.dat` | main buttons |
| `patch.dat`, `window_update.dat`, `window_option.dat`, `window_close.dat` | patch plate and window chrome |
| `gauge.dat`, `bitmap_g.dat` | download progress gauges and strip |
| `update_focus.dat`, `update_select.dat` | article row hover/selection plates |
| `soundbox.dat`, `config_box.dat`, `config_graphic.dat`, `config_resolution.dat`, `config_bright.dat` | option dialog |
| `scroll_up/down/move.dat`, `scroll_back.dat`, `new_scroll_down.dat` | scrollbars |
| `bg_division_1/2/3.dat`, `division_select.dat` | division window |

Preview geometry comes from the committed fixture
`tools/re/fixtures/refresources.txt` (66 spec rows); the studio embeds a copy as
a fallback so it never depends on the repo checkout.

## Architecture boundaries

- **Packing** goes through P/Invoke on the shipped `GFXFileManager.dll`
  (`GFXDllCreateObject` / `GFXDllReleaseObject`, interface `0x1007`, password
  `169841`). The pk2 format is never re-implemented; the DLL is resolved beside
  the archive first, beside the executable second, and a post-build step copies
  the interface next to the studio binary.
- **Asset codec** (BMP read/write, frame slicing) is pure C# and unit-tested
  against golden bytes extracted from the shipped archive.
- **Preview renderer** is a pure function of (assets, spec table) so it can be
  tested headlessly.
- The studio never writes `SV.T`, `GATEPORT.TXT`, `DIVISIONINFO.TXT` or anything
  outside `Launcher\*.dat`.

## Non-goals (v1)

- No server-entry editing (that is `PK2ipinput`).
- No patch-pipeline, `Replace.pk` or gateway changes.
- No bilingual/RTL studio UI.
- No launcher executable changes: the C++ launcher consumes the assets as is.

## Edge and unhappy cases

1. Asset missing from the archive — placeholder slot, skipped at pack, listed in
   the pack report.
2. Imported image size differs from the native asset — explicit scale/crop/
   letterbox choice; gauges must keep native size because the launcher stretches
   them per percentage.
3. 8bpp palette asset — import converts to the asset's bpp; the original palette
   is kept when the size is unchanged.
4. Malformed BMP (bad `pixelOffset`, truncated pixels) — rejected with the
   reason, never written.
5. Archive locked by a running launcher/client — write fails with a message that
   names the cause; read-only opening still works.
6. Backup already exists — it is overwritten on the next pack (same policy as
   `PK2ipinput`).
7. Backup with `null` entries — restore skips them.
8. Disk full or crash mid-pack — the verify step fails and names the entry; the
   backup restores the previous state.
9. Read-only attribute on `Media.pk2` — clear error before any write.
10. PNG with alpha — the studio's BMP export has no alpha channel, so it
    flattens PNG transparency onto the target background and warns. The native
    launcher itself reads PNG skins with premultiplied-alpha compositing (see
    `README.md`), so alpha designs ship as loose or archived PNG instead.
11. Frame count changed after import — the project recomputes strip layout and
    refuses exports that would not slice evenly.
12. `refresources.txt` missing — the embedded fallback copy is used and the
    status bar says so.
13. Two studio instances packing one archive — the second gets the share
    violation from case 5.
14. Non-ASCII archive paths — P/Invoke uses the ANSI entry points with the same
    `CP_ACP` conversion `PK2ipinput` uses; the project file stores UTF-8.
15. Pack cancelled mid-way — nothing is written until every entry has been
    encoded; the write loop is the only mutating phase.
16. Preview at DPI above 100% — the mock renders 1:1 inside a `ScrollViewer`,
    never scaled.
17. Archive opened from a different client version with extra assets — unknown
    `Launcher\*.dat` names are listed but not editable in v1.

## Success criteria

- Pack a designed skin into a copy of `Media.pk2`, start the real client, and
  the new skin shows (manual visual check, screenshotted for evidence).
- `PK2ipinput --dump`-style verification: after a pack, re-reading the archive
  returns byte-identical assets for every changed entry.
- The preview mock matches a live launcher screenshot pixel-for-pixel when the
  stock assets are loaded (the same bar `verify_download.py` applies to the C++
  launcher).

## Milestones

- **M1 Asset pipeline** — BMP codec, archive import, asset browser with
  thumbnails, golden-vector selftest.
- **M2 Editor** — image import/conversion, frame strips, project save/load,
  drag and drop, revert.
- **M3 Preview** — spec-driven pixel-true mock with variant selection.
- **M4 Pack** — backup, write, verify, restore, export folder.
- **M5 Polish and proof** — studio styling, `tools/re/verify_launcher_studio.py`,
  end-to-end skin pack onto a client copy.
