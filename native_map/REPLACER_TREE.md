# Native Folder Map Tree (`Replacer.exe` helper)

Reconstructed from the MFC RTTI (`CReplacerDlg`, `CAboutDlg`), the `AFX_MSGMAP`
and dialog resources, the Hex-Rays dump and the shipped launcher writer
(`Silkroad.exe` `sub_43F9A0`), which produces the `Replace.pk` records the helper
consumes.

## Build provenance
- **Target**: `Replacer.exe` - PE32 x86, image base `0x00400000`, image size
  `0x76000`, GUI subsystem, 466,944 bytes.
- **Hash**: SHA-256 `B568F2058E8F317E96514FBFC58EE33618C9245B89C350065FF2961D3E52E9BF`.
- **Compiler**: MSVC 2005 (Visual Studio 8), MFC 8.0, static MFC.
- **Coverage**: 1,881 functions, 882 strings, 416 unnamed functions.
- **Embedded MFC paths**: `f:\sp\vctools\vc7libs\ship\atlmfc\src\mfc\*.cpp`
  (framework only; the application translation units are not embedded).

## Module dependency order (bottom-up porting order)
```mermaid
flowchart TD
  GFX["GFXFileManager.dll (mode 1, version 0x1007, password 169841)"]
  GFX --> VER["ReplacerVersion (sub_403980: SV.T blob)"]
  VER --> UPD["ReplacerUpdate (sub_404680: command, Replace.pk, relaunch)"]
  UPD --> UI["ReplacerDlg (sub_402F70 / sub_405070: updater window)"]
  UI --> APP["Replacer (sub_401BE0: WinApp/DoModal)"]
```

### Layers
1. `REPLACER_VERSION` - loads `GFXFileManager.dll`, opens `Media.pk2`, writes the
   `SV.T` entry as `[u32 cipher length][Blowfish ciphertext]` padded to 1024
   bytes with the key `SILKROAD`.
2. `REPLACER_UPDATE` - parses `m_lpCmdLine`, reads `TempPath\Replace.pk`, swaps
   the staged files, deletes `client.exe`, rewrites `SV.T` and relaunches the
   launcher named by the first token.
3. `REPLACER_DLG` - native dialog ID 102 (`0x66`), title `Silkroad Online
   Updater`, progress control 1000, `WM_TIMER` driver, message boxes.
4. `REPLACER_APP` - `CWinApp` equivalent: create the modeless dialog, run the
   message loop and exit when the dialog is destroyed.

## Directory & file tree

### `Silkroad/Replacer/app/`
- `Replacer.cpp` - `WinMain`, `ReplacerUi` lifetime (`sub_401BE0`).
- `ReplacerDlg.h` / `ReplacerDlg.cpp` - `CReplacerDlg` equivalent: updater
  window, progress bar, native message boxes (`sub_402F70`, `sub_405070`,
  `sub_402460`, `sub_402500`).
- `ReplacerUpdate.h` / `ReplacerUpdate.cpp` - `sub_404680`: command-line
  split, `Replace.pk` staging, retries, `client.exe` removal, relaunch.
- `ReplacerVersion.h` / `ReplacerVersion.cpp` - `sub_403980`: GFX boundary and
  the 1024-byte `SV.T` writer.
- `ReplacePackage.h` / `ReplacePackage.cpp` - `Replace.pk` record reader
  (`sub_401AF0` / `sub_403910`).
- `ReplacerTexts.h` - exact native message texts and captions.

### `Silkroad/Replacer/tests/`
- `replacer_selftest.cpp` - command contract, blob golden, package parser,
  retry semantics, archive round-trip and relaunch.

## Native address map
| Native | Address | Port |
|---|---|---|
| `CReplacerDlg::CReplacerDlg` | `0x402240` | `ReplacerDlg.cpp` |
| `CReplacerDlg::OnInitDialog` | `0x402F70` | `ReplacerDlg.cpp` |
| `CReplacerDlg::OnTimer` | `0x405070` | `ReplacerDlg.cpp` |
| `CReplacerDlg::RunUpdate` | `0x404680` | `ReplacerUpdate.cpp` |
| `UpdateSilkroadVersion` | `0x403980` | `ReplacerVersion.cpp` |
| `CAutoFileManager::LoadDll` | `0x402D70` | `ReplacerVersion.cpp` |
| `CAutoFileManager::CreateObject` | `0x402E20` | `ReplacerVersion.cpp` |
| `ReadLengthPrefixedString` | `0x403910` | `ReplacePackage.cpp` |
| `FileExists` | `0x401D20` | `ReplacerUpdate.cpp` |
| `ShowErrorCode` | `0x402500` | `ReplacerDlg.cpp` |
| `ValidateToken` | `0x402460` | `ReplacerDlg.cpp` |
| `WinApp::InitInstance` | `0x401BE0` | `Replacer.cpp` |

## Resources
| ID | Value | Use |
|---|---|---|
| Dialog | 102 (`0x66`) | updater dialog, extended `DLGTEMPLATEEX`, 206x26 units, style `0x900000C0` (popup + modal frame, no caption), 9 pt Gulim |
| Dialog | 100 (`0x64`) | about dialog (`CAboutDlg`), `Replacer 정보`, 235x55 units |
| String | 101 (`0x65`) | about menu entry `Replacer 정보(&A)...` (block 7, index 5) |
| Icon group | 129 | six 32-bit images (IDs 1-6); `LoadIconA(hInstance, (LPCSTR)0x80)` asks for 128, which the vendor does not ship, so the title icon and the About static icon are empty in both binaries |
| Control | 1000 (`0x3E8`) | progress bar (`GetDlgItem`), `PBS_SMOOTH`, rect 16,9,176,9 |
| Manifest | 24/1/1033 | empty assembly manifest (86 bytes) |

The dialog templates, the string block, the icon images and the manifest are
extracted byte for byte by `tools/re/extract_replacer_resources.py` into
`Silkroad/Replacer/app/Replacer.res` (raw `RESOURCEHEADER` stream, cvtres to
`.res.obj`). `tools/re/verify_replacer_resources.py` checks the linked
executable against the vendor.

## Behaviour contract
- `m_lpCmdLine` (MFC field at `CWinApp+0x48`) must read
  `Silkroad.exe <moduleBase> <version> <clientDir>`; the first token is the
  relaunch name, the fourth is the client root.
- Numeric fields use `atol`; `moduleBase == 0` and an empty client directory
  are rejected. The version is truncated to 16 bits when written.
- `Replace.pk` is `[u8 1][u8 2]` followed by records
  `[u32 pathLen][path+NUL][u32 fileLen][file+NUL]` each terminated by the next
  record's `[u8 2]`, with `[u8 3]` after the last record. The NUL is written only
  for a non-empty string (`sub_43F9A0`), and the reader `sub_403910` consumes
  just the length dword when it is zero. The parser consumes
  the terminator as the current record's flag, so the final record is skipped;
  the port keeps that behaviour.
- Replacement source is `<clientDir>\TempPath\<file>`, destination is
  `<clientDir>\<path>\<file>` (or `<clientDir>\<file>` for an empty path).
  `Replacer.exe` records are skipped case-insensitively.
- Destination deletion retries 20 times with `Sleep(500)` after
  `SetFileAttributesA(..., FILE_ATTRIBUTE_ARCHIVE)`; `MoveFileA` retries 20
  times with `Sleep(500)`.
- `client.exe` is deleted, `SV.T` is rewritten, then
  `<clientDir>\<first token>` is started with `CreateProcessA`.
- The helper serialises itself with the named mutex
  `Silkroad Online Launcher` and shows `error_code[3..7]` on the native paths.
- UI flow (`sub_402F70` / `sub_405070`): `WM_SETICON` big and small from
  `LoadIconA(hInstance, (LPCSTR)0x80)`, the About entry appended to the system
  menu (separator + command `0x10`), then `SetTimer(hDlg, 0, 100)`. The first
  `WM_TIMER` for ID 0 runs `KillTimer` and the update, sends `WM_CLOSE`, and the
  process exits when the dialog is destroyed. Command `0x10` opens dialog 100
  with `DialogBoxParamA`.
