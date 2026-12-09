# AGENTS.md — Silkroad/LauncherStudio

Conventions for the C# / .NET 8 WPF studio. The repo-level rules (Horus harness,
evidence gates) apply on top of this file.

## Stack

- .NET 8 WPF (`net8.0-windows`, `UseWPF`), x64.
- **No external NuGet packages in v1.** MVVM base classes are hand-rolled in
  `ViewModels/Core`. `System.Text.Json` (in-box) for project files.
- Solution: `Silkroad/LauncherStudio/LauncherStudio.slnx` with
  `LauncherStudio` (app) and `StudioSelftest` (console self-test). Build with
  `dotnet build Silkroad\LauncherStudio -c Release -warnaserror`; zero warnings
  is the gate.
- `Nullable=enable`, `ImplicitUsings=enable`, file-scoped namespaces, one type
  per file where natural, functions target <= 30 lines.

## Structure

- `Models/` — BMP codec, frame slicing, project file, pack report. No WPF types
  here; everything must be testable from a console.
- `Interop/` — the only place with `DllImport`. Two exports only:
  `GFXDllCreateObject(int mode, void** out, int version)` and
  `GFXDllReleaseObject`. The vtable slot table mirrors
  `GFXFileManager_x64/include/GFXFileManager/IFileManager.hpp` and each slot
  used carries its index in a comment. Strings cross the boundary as ANSI
  (`CP_ACP` conversion for archive paths, same as `PK2ipinput`).
- `ViewModels/`, `Views/` — MVVM. Code-behind only wires drag-drop and focus;
  no logic there.
- `Assets/Specs/` — embedded copy of `tools/re/fixtures/refresources.txt`.

## Hard rules

- The pk2 format is never re-implemented. All archive access goes through the
  shared-build `GFXFileManager.dll` resolved beside the studio executable
  only (never beside the archive: the native exes link the same sources in
  statically and need no DLL in the game folder).
- Never write entries outside `Launcher\*.dat`. Never touch `SV.T`,
  `GATEPORT.TXT`, `DIVISIONINFO.TXT`.
- Never overwrite the `GFXFileManager.dll` in the client folder; the studio
  does not load that copy at all.
- Every write path backs up first (`<archive>.launcher_assets.json`), writes,
  then verifies through a fresh handle before reporting success.
- BMP codec round-trips must be byte-exact against golden vectors extracted from
  the shipped archive; a conversion that cannot preserve the native size/bpp/
  palette fails loudly instead of writing a best effort.

## Testing

- `StudioSelftest` is a plain console program with `CHECK` macros (mirrors
  `pk2tool_selftest`): golden BMP vectors, frame slicing, project JSON
  round-trip, throwaway-archive pack/backup/restore through the real DLL.
- Python verifiers live in `tools/re/` (`verify_launcher_studio.py`) and must be
  listed in the README run table.
