#include "GFXFileManager/GFXFileManagerAPI.hpp"
#include "GFXFileManager/CNFileManager.hpp"
#include "GFXFileManager/CPFileManager.hpp"
#include "GFXFileManager/CWFileManager.hpp"
#include "InternalShared.hpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace gfx::fm::detail {

namespace {
std::mutex                                         g_sharedMutex;
std::array<GFXFMInfoEntry, kMaxSharedSlots>        g_sharedInfo{};
std::array<char, 512>                              g_cmdLinePath{};
std::array<char, 512>                              g_cmdLineExe{};
} // namespace

#ifdef _WIN32
static void InitCmdLineBuffers() {
    char fullPath[512]{};
    DWORD len = GetModuleFileNameA(nullptr, fullPath, static_cast<DWORD>(sizeof(fullPath) - 1));
    if (len > 0) {
        const char* lastSlash = std::strrchr(fullPath, '\\');
        if (lastSlash) {
            size_t dirLen = static_cast<size_t>(lastSlash - fullPath);
            const size_t copyLen = (dirLen < g_cmdLinePath.size() - 1) ? dirLen : (g_cmdLinePath.size() - 1);
            std::memcpy(g_cmdLinePath.data(), fullPath, copyLen);
            g_cmdLinePath[copyLen] = '\0';
            std::snprintf(g_cmdLineExe.data(), g_cmdLineExe.size(), "%s", lastSlash + 1);
        } else {
            std::snprintf(g_cmdLineExe.data(), g_cmdLineExe.size(), "%s", fullPath);
        }
    }
}

// The static build has no DllMain to fill the buffers, so a static
// initializer does it at process load instead. In the shared build the same
// initializer runs before DllMain, which then repeats the idempotent fill.
struct CmdLineBufferInit {
    CmdLineBufferInit() { InitCmdLineBuffers(); }
};
CmdLineBufferInit g_cmdLineBufferInit;
#endif

int32_t AcquireSharedSlot(uint32_t mode, const char* projectName, const char* containerPath) {
    std::scoped_lock lock(g_sharedMutex);
    for (size_t i = 0; i < g_sharedInfo.size(); ++i) {
        if (g_sharedInfo[i].activeFlag == 0) {
            std::memset(&g_sharedInfo[i], 0, sizeof(GFXFMInfoEntry));
            g_sharedInfo[i].activeFlag = 1;
            g_sharedInfo[i].mode = mode;
            if (projectName) {
                std::snprintf(g_sharedInfo[i].projectName, sizeof(g_sharedInfo[i].projectName), "%s", projectName);
            }
            if (containerPath) {
                std::snprintf(g_sharedInfo[i].containerPath, sizeof(g_sharedInfo[i].containerPath), "%s", containerPath);
            }
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

void UpdateSharedSlotCount(int32_t slot, uint32_t openCount) {
    if (slot < 0 || static_cast<size_t>(slot) >= g_sharedInfo.size()) return;
    std::scoped_lock lock(g_sharedMutex);
    if (g_sharedInfo[slot].activeFlag != 0) {
        g_sharedInfo[slot].openFileCount = openCount;
    }
}

void ReleaseSharedSlot(int32_t slot) {
    if (slot < 0 || static_cast<size_t>(slot) >= g_sharedInfo.size()) return;
    std::scoped_lock lock(g_sharedMutex);
    std::memset(&g_sharedInfo[slot], 0, sizeof(GFXFMInfoEntry));
}

void CopySharedSlot(GFXFMInfoEntry* outEntry, int32_t index) {
    if (!outEntry) return;
    std::scoped_lock lock(g_sharedMutex);
    if (index < 0 || static_cast<size_t>(index) >= g_sharedInfo.size() ||
        g_sharedInfo[index].activeFlag == 0) {
        std::memset(outEntry, 0, sizeof(GFXFMInfoEntry));
        return;
    }
    std::memcpy(outEntry, &g_sharedInfo[index], sizeof(GFXFMInfoEntry));
}

char* GetCmdLinePathBuffer() noexcept { return g_cmdLinePath.data(); }
char* GetCmdLineExeBuffer() noexcept  { return g_cmdLineExe.data(); }

} // namespace gfx::fm::detail

// Only the shared build has a DllMain; the static build relies on the
// CmdLineBufferInit static initializer above.
#if defined(_WIN32) && defined(GFXFILEMANAGER_EXPORTS)
BOOL APIENTRY DllMain(HMODULE hModule, DWORD ulReasonForCall, LPVOID /*lpReserved*/) {
    if (ulReasonForCall == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        gfx::fm::detail::InitCmdLineBuffers();
    }
    return TRUE;
}
#endif

extern "C" {

GFX_FM_API int32_t GFX_FM_CALL GFXDllCreateObject(int32_t mode, IFileManager** ppOut, int32_t version) {
    if (!ppOut) {
        return 0;
    }

    if (version != gfx::fm::kDllVersion) {
        *ppOut = nullptr;
        char msg[256]{};
        std::snprintf(msg, sizeof(msg), "Dll Version(%x)\nNecessary Version(%x)",
                      static_cast<unsigned int>(gfx::fm::kDllVersion),
                      static_cast<unsigned int>(version));
#ifdef _WIN32
        if (GetEnvironmentVariableA("GFXFM_NO_MSGBOX", nullptr, 0) == 0) {
            MessageBoxA(nullptr, msg, "Invalid Version(GFXFileManager.dll)", MB_OK);
        }
#endif
        return 0;
    }

    IFileManager* obj = nullptr;
    switch (static_cast<gfx::fm::FileManagerMode>(mode)) {
        case gfx::fm::FileManagerMode::Packed:
            obj = new (std::nothrow) CPFileManager();
            break;
        case gfx::fm::FileManagerMode::Win32:
            obj = new (std::nothrow) CWFileManager();
            break;
        case gfx::fm::FileManagerMode::Network:
            obj = new (std::nothrow) CNFileManager();
            break;
        default:
            obj = nullptr;
            break;
    }

    *ppOut = obj;
    return 0;
}

GFX_FM_API int32_t GFX_FM_CALL GFXDllReleaseObject(IFileManager* pObj) {
    if (!pObj) {
        return 0;
    }
    const int32_t mode = pObj->Mode();
    if (mode == 1 || mode == 2 || mode == 3) {
        delete pObj;
    }
    return 0;
}

GFX_FM_API int32_t GFX_FM_CALL GFXFMInfo(gfx::fm::GFXFMInfoEntry* pOut, int32_t index) {
    gfx::fm::detail::CopySharedSlot(pOut, index);
    return 0;
}

} // extern "C"
