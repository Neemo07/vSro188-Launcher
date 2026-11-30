#include "ReplacerVersion.h"

#include "BlowFish.h"
#include "GFXFileManager/IFileManager.hpp"
#include "ReplacerTexts.h"
#include "ReplacerUi.h"

#include <cstdint>
#include <cstring>
#include <string>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace replacer {
namespace {

using CreateObjectFn = std::int32_t(__stdcall*)(std::int32_t, IFileManager**, std::int32_t);
using ReleaseObjectFn = std::int32_t(__stdcall*)(IFileManager*);

template <typename T>
T LoadProc(HMODULE module, const char* name) {
    const FARPROC proc = ::GetProcAddress(module, name);
    T fn = nullptr;
    static_assert(sizeof(fn) == sizeof(proc));
    std::memcpy(&fn, &proc, sizeof(fn));
    return fn;
}

// CAutoFileManager::LoadDll / CreateObject (sub_402D70 / sub_402E20).
class GfxFileManager {
public:
    GfxFileManager() = default;
    ~GfxFileManager() { Close(); }

    GfxFileManager(const GfxFileManager&) = delete;
    GfxFileManager& operator=(const GfxFileManager&) = delete;

    bool Load(const std::string& path) {
        module_ = ::LoadLibraryA(path.c_str());
        if (!module_) {
            return false;
        }
        create_ = LoadProc<CreateObjectFn>(module_, "GFXDllCreateObject");
        release_ = LoadProc<ReleaseObjectFn>(module_, "GFXDllReleaseObject");
        return create_ != nullptr;
    }

    IFileManager* CreateObject() {
        if (!create_) {
            return nullptr;
        }
        IFileManager* object = nullptr;
        create_(1, &object, 0x1007);
        object_ = object;
        return object_;
    }

    void Close() {
        if (object_ && release_) {
            release_(object_);
        }
        object_ = nullptr;
        if (module_) {
            ::FreeLibrary(module_);
        }
        module_ = nullptr;
        create_ = nullptr;
        release_ = nullptr;
    }

private:
    HMODULE module_{nullptr};
    CreateObjectFn create_{nullptr};
    ReleaseObjectFn release_{nullptr};
    IFileManager* object_{nullptr};
};

} // namespace

bool BuildClientVersionBlob(std::uint16_t version,
                            std::array<std::uint8_t, kVersionEntryBytes>& blob) {
    blob.fill(0);
    const std::string text = std::to_string(static_cast<unsigned>(version));
    const std::size_t cipherBytes = CBlowFish::GetOutputLength(text.size());
    if (cipherBytes == 0 || cipherBytes > kVersionEntryBytes - sizeof(std::uint32_t)) {
        return false;
    }

    const std::uint32_t header = static_cast<std::uint32_t>(cipherBytes);
    std::memcpy(blob.data(), &header, sizeof(header));

    CBlowFish cipher;
    cipher.Initialize(reinterpret_cast<const std::uint8_t*>("SILKROAD"), 8);
    cipher.Encode(reinterpret_cast<const std::uint8_t*>(text.data()),
                 blob.data() + sizeof(header), text.size());
    return true;
}

bool WriteClientVersion(const std::string& clientDir, std::uint16_t version, IReplacerUi& ui) {
    GfxFileManager gfx;
    const std::string dllPath = clientDir + "\\GFXFileManager.dll";
    if (!gfx.Load(dllPath)) {
        ui.Message(texts::kLoadGfx, texts::kCaption, EMessageIcon::Error);
        return false;
    }

    IFileManager* files = gfx.CreateObject();
    if (!files) {
        ui.Message(texts::kDamagedMedia, texts::kCaption, EMessageIcon::Error);
        return false;
    }

    const std::string archivePath = clientDir + "\\Media.pk2";
    if (!files->OpenContainer(archivePath.c_str(), "169841", 1)) {
        ui.Message(texts::kDamagedMedia, texts::kCaption, EMessageIcon::Error);
        return false;
    }

    std::array<std::uint8_t, kVersionEntryBytes> blob{};
    if (!BuildClientVersionBlob(version, blob)) {
        return false;
    }

    const std::int32_t handle = files->Create("SV.T", static_cast<std::uint32_t>(kVersionEntryBytes));
    if (handle < 0) {
        return false;
    }

    std::uint32_t written = 0;
    const bool ok = files->Write(handle, blob.data(), static_cast<std::uint32_t>(blob.size()), &written) != 0;
    files->Close(handle);
    return ok;
}

} // namespace replacer
