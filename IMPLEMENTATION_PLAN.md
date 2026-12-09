# IMPLEMENTATION_PLAN — Silkroad Launcher Studio

Source of truth for building `Silkroad/LauncherStudio` per `PRD.md`. Desktop
app, so the web pillars (SSR/DB/auth) do not apply; the equivalent boundaries
are archive access, asset codecs and the preview renderer.

## 1. Architecture and state boundaries

```
LauncherStudio.sln
  LauncherStudio/            WPF app (net8.0-windows, UseWPF, x64)
    Models/                  pure C#, no WPF types
      BmpImage               decode/encode BMP (BITMAPFILEHEADER + INFOHEADER [+ palette])
      FrameStrip             horizontal/vertical slicing like CDIB::LoadFrameFromMemory
      AssetCatalog           archive import, per-asset state (original / edited)
      StudioProject          .lstudio.json read/write (System.Text.Json)
      Pk2Pack                backup -> write -> verify, restore, export folder
    Interop/                 the only DllImport surface
      GfxFileManager         GFXDllCreateObject/GFXDllReleaseObject, vtable slot table
                             (slot index documented per method, mirrors IFileManager.hpp)
    ViewModels/              hand-rolled ObservableObject/RelayCommand
    Views/                   XAML only; code-behind wires drag-drop and focus
    Assets/Specs/            embedded refresources.txt copy
  StudioSelftest/            console CHECK-style self-test (mirrors pk2tool_selftest)
```

- **State model:** `AssetCatalog` is the single mutable state; views bind to
  snapshots. The preview renderer is a pure function `(assets, spec table) ->
  pixels`, so it runs headlessly in the selftest.
- **Threading:** archive I/O and image conversion run on a worker
  (`Task.Run`); the UI thread only receives results. The DLL container is used
  from one thread at a time (the shipped manager locks internally, but the
  studio serializes anyway).
- **Performance tier S:** one 1.1 GB archive opened through the DLL, assets
  read once into memory (all `Launcher\*.dat` together are a few MB). No
  caching layer beyond that.

## 2. Security and input controls

- The studio is a local tool; no network, no secrets, no auth surface.
- Write guards (the "server-side validation" equivalent, enforced in
  `Pk2Pack`, not in the UI): entry-name allow-list (`Launcher\*.dat` only),
  backup-before-write, fresh-handle read-back compare, share-violation and
  read-only detection with actionable errors.
- Import validation happens in the codec, not the UI: malformed BMPs, size
  mismatches and alpha loss are rejected or require an explicit choice.

## 3. Dependency and asset policy

- **Zero external NuGet packages.** WPF, `System.Text.Json` and the BMP codec
  cover everything; a package would add supply-chain surface for no capability
  the repo does not already hand-roll in C++.
- The shared-build `GFXFileManager.dll` is copied next to the studio app at
  build time and loaded from beside the studio executable only; the copy in
  the client folder is never loaded or modified by the studio.
- Fonts/icons: Segoe UI + Segoe MDL2 (in-box), no bundled assets.

## 4. Vertical slices (phases 34-38)

| Phase | Slice | Proof |
|---|---|---|
| 34 | M1 asset pipeline: skeleton, BMP codec, archive import, browser + `--check` | selftest golden vectors, `--check` JSON inventory |
| 35 | M2 editor: import/conversion, frame strips, project files, drag-drop, revert | selftest conversion matrix, project round-trip |
| 36 | M3 preview: spec-driven pixel-true mock, variant pairing | headless render selftest, screenshot evidence |
| 37 | M4 pack: backup/write/verify/restore/export | selftest round-trip + `verify_launcher_studio.py` on a client copy |
| 38 | M5 polish: dark studio styling, docs, end-to-end skin proof | verifier sweep, README, commit |

Frozen invariants (copied into `.horus/STATE.md` when wave 1 starts):

- Archive access only through the shipped DLL; pk2 format never re-implemented.
- Write allow-list: `Launcher\*.dat` only; backup before every write; verify
  after every write.
- Golden BMP vectors come from the shipped archive and must round-trip
  byte-exactly.
- Zero-warning `dotnet build -warnaserror` gate on every phase.
