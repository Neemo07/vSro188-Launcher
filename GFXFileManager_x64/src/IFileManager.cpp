#include "GFXFileManager/IFileManager.hpp"
#include "GFXFileManager/GFXFileManagerAPI.hpp"

#include <cstdio>
#include <cstring>
#include <string>

int32_t IFileManager::ShowDialog(gfx::fm::SFileDialogData* data) {
    if (!data) {
        return 0;
    }
    // Base dialog entry point; hosts without custom resource dialogs return 0 cleanly.
    return 0;
}

int32_t IFileManager::ForeachEntry(gfx::fm::ForeachEntryCallback callback, const char* path, void* userData) {
    if (!callback) {
        return 0;
    }

    std::string pattern = (path && path[0] != '\0') ? std::string(path) : "*";
    if (pattern.back() == '\\' || pattern.back() == '/') {
        pattern += "*";
    }

    uint64_t savedPos = 0;
    this->GetDirPosition(&savedPos);

    gfx::fm::SFindFileData findData{};
    void* handle = this->FindFirstFile(nullptr, pattern.c_str(), &findData);
    if (!handle) {
        this->SetDirPosition(savedPos);
        return 0;
    }

    int32_t visited = 0;
    do {
        if (std::strcmp(findData.fileName, ".") != 0 && std::strcmp(findData.fileName, "..") != 0) {
            ++visited;
            if (!callback(static_cast<int>(findData.entryType), findData.fileName, userData)) {
                break;
            }
        }
    } while (this->FindNextFile(handle, &findData) != 0);

    this->FindClose(handle);
    this->SetDirPosition(savedPos);
    return visited;
}

int32_t IFileManager::GetVersion() {
    return gfx::fm::kDllVersion;
}

int32_t IFileManager::CheckVersion(int32_t version) {
    if (version == gfx::fm::kDllVersion) {
        return 1;
    }
    char msg[256]{};
    std::snprintf(msg, sizeof(msg), "Dll Version(%x)\nNecessary Version(%x)",
                  static_cast<unsigned int>(gfx::fm::kDllVersion),
                  static_cast<unsigned int>(version));
#ifdef _WIN32
    if (GetEnvironmentVariableA("GFXFM_NO_MSGBOX", nullptr, 0) == 0) {
        MessageBoxA(nullptr, msg, "Invalid Version(GFXFileManager.dll(Check Version))", MB_OK);
    }
#endif
    return 0;
}
