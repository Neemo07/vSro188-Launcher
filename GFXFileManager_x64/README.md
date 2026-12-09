# GFXFileManager (C++20 x64 Port)

Clean-room C++20 x64 reconstruction and port of `GFXFileManager.dll` (original Joymax PE32 x86 build, version `0x1007`).

## Two builds from one source set

- **`GFXFileManager` (STATIC)** — linked into the native executables
  (launcher/replacer phase, `PK2ipinput`, tests). Consumers compile with
  `GFX_FM_STATIC`, so the API header emits plain functions instead of
  `dllimport`; no `GFXFileManager.dll` is needed beside any of them, and
  none is deployed to the game directory.
- **`GFXFileManagerDll` (SHARED)** — the same sources as
  `GFXFileManager.dll`, still built for the .NET LauncherStudio (P/Invoke)
  and the Python tools/verifiers, which load a copy beside themselves.
  Its import library goes to `importlib/` so it cannot overwrite the
  static `GFXFileManager.lib`.

## Export Table (Exact Match)

| Ordinal | Export Name | Signature |
| :---: | :--- | :--- |
| `1` | `GFXDllCreateObject` | `int32_t __stdcall GFXDllCreateObject(int32_t mode, IFileManager** ppOut, int32_t version)` |
| `2` | `GFXDllReleaseObject` | `int32_t __stdcall GFXDllReleaseObject(IFileManager* pObj)` |
| `3` | `GFXFMInfo` | `int32_t __stdcall GFXFMInfo(gfx::fm::GFXFMInfoEntry* pOut, int32_t index)` |

- **Version Constant**: `0x1007`
- **Modes**:
  - `1` — `CPFileManager` (Joymax PK2 packed archive engine with 16-round Blowfish ECB and `03 F8 E4 44 88 99 3F 64 FE 35` base key)
  - `2` — `CWFileManager` (Native Win32 filesystem backend)
  - `3` — `CNFileManager` (JMDataSafe / Winsock2 network backend)

## Source Tree

```text
GFXFileManager_x64/
├── CMakeLists.txt
├── GFXFileManager.def
├── README.md
├── bin/x64/
│   ├── GFXFileManager.dll
│   └── libGFXFileManager.dll.a
├── include/GFXFileManager/
│   ├── GFXFileManagerAPI.hpp
│   ├── IFileManager.hpp          # 56-slot vtable matching original ABI
│   ├── CBlowFish.hpp
│   ├── PK2Format.hpp             # SPK2Header (256B), SPackObj (128B), SPK2Block (2560B)
│   ├── CPFileManager.hpp
│   ├── CWFileManager.hpp
│   ├── CNFileManager.hpp
│   ├── CFMFile.hpp
│   └── JMDataSafe/
│       ├── IIO.hpp
│       ├── MsgStreamBuffer.hpp
│       ├── CStringProcess.hpp
│       ├── INetEngine.hpp
│       ├── IDataSafe.hpp
│       └── CDataSafeBody.hpp
├── src/
│   ├── DllMain.cpp
│   ├── IFileManager.cpp
│   ├── CBlowFish.cpp
│   ├── CPFileManager.cpp
│   ├── CWFileManager.cpp
│   ├── CNFileManager.cpp
│   ├── CFMFile.cpp
│   ├── InternalShared.hpp
│   └── JMDataSafe/
│       ├── IIO.cpp
│       ├── MsgStreamBuffer.cpp
│       ├── CStringProcess.cpp
│       ├── INetEngine.cpp
│       └── CDataSafeBody.cpp
└── tests/
    └── test_gfx_fm.cpp
```

## Building from Source (x64 C++20)

### Visual Studio 2022 (MSVC x64)
```powershell
cmake -B build -A x64
cmake --build build --config Release
```

### MinGW-w64 x64
```bash
x86_64-w64-mingw32-g++ -std=c++20 -O2 -shared -DGFXFILEMANAGER_EXPORTS \
  -Iinclude -Isrc src/*.cpp src/JMDataSafe/*.cpp GFXFileManager.def \
  -o bin/x64/GFXFileManager.dll -Wl,--out-implib,bin/x64/libGFXFileManager.dll.a \
  -static-libgcc -static-libstdc++ -luser32 -lgdi32 -ladvapi32 -lws2_32
```
