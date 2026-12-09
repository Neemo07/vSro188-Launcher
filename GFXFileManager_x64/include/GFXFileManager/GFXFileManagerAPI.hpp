#pragma once

#include <cstdint>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#if defined(_WIN32)
  #if defined(GFX_FM_STATIC)
    // Built into the consuming executable: plain functions, no import/export.
    #define GFX_FM_API
  #elif defined(GFXFILEMANAGER_EXPORTS)
    #define GFX_FM_API __declspec(dllexport)
  #else
    #define GFX_FM_API __declspec(dllimport)
  #endif
  #define GFX_FM_CALL __stdcall
#else
  #define GFX_FM_API
  #define GFX_FM_CALL
#endif

class IFileManager;

namespace gfx::fm {

inline constexpr int32_t kDllVersion = 0x1007;

enum class FileManagerMode : int32_t {
    Packed  = 1, // CPFileManager (PK2 archive)
    Win32   = 2, // CWFileManager (Native Win32 filesystem)
    Network = 3, // CNFileManager (JMDataSafe / Network)
};

// Shared-memory slot entry returned by GFXFMInfo
struct GFXFMInfoEntry {
    char     activeFlag;
    char     projectName[63];
    char     containerPath[240];
    uint32_t openFileCount;
    uint32_t mode;
};

} // namespace gfx::fm

extern "C" {

// Ordinal 1: Creates an IFileManager instance (mode 1=PK2, 2=Win32, 3=DataSafe)
// Validates version == 0x1007; returns 0 on completion, sets *ppOut to nullptr on error.
GFX_FM_API int32_t GFX_FM_CALL GFXDllCreateObject(int32_t mode, IFileManager** ppOut, int32_t version);

// Ordinal 2: Releases an IFileManager instance created by GFXDllCreateObject.
GFX_FM_API int32_t GFX_FM_CALL GFXDllReleaseObject(IFileManager* pObj);

// Ordinal 3: Copies 0x138 bytes of shared FM status info for slot `index` into `pOut`.
GFX_FM_API int32_t GFX_FM_CALL GFXFMInfo(gfx::fm::GFXFMInfoEntry* pOut, int32_t index);

} // extern "C"
