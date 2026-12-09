#include "ReplacerVersion.h"

#include "BlowFish.h"
#include "GFXFileManager/GFXFileManagerAPI.hpp"
#include "GFXFileManager/IFileManager.hpp"
#include "Pk2Import.h"
#include "ReplacerTexts.h"
#include "ReplacerUi.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace replacer {
namespace {

std::string FormatText(const char* format, const char* path) {
    char buffer[1024]{};
    std::snprintf(buffer, sizeof(buffer), format, path, 0);
    return buffer;
}

// The vendor Replacer's PackCallback equivalent (sub_401CC0): claim every
// pack-level report so the DLL's own boxes never appear over the updater UI.
int PackCallback(int, const char*, const char*) { return 1; }

// Built-in GFXFileManager (statically linked, no DLL beside the exe):
// creates the packed-archive manager directly and releases it on every exit
// path. The reference's CAutoFileManager LoadDll/FreeDll dance (sub_402D70)
// is gone with the load step it served.
class GfxFileManager {
public:
    GfxFileManager() = default;
    ~GfxFileManager() { Close(); }

    GfxFileManager(const GfxFileManager&) = delete;
    GfxFileManager& operator=(const GfxFileManager&) = delete;

    IFileManager* CreateObject() {
        IFileManager* object = nullptr;
        if (GFXDllCreateObject(1, &object, 0x1007) != 0 || !object) {
            return nullptr;
        }
        object->RegisterErrorHandler(&PackCallback);
        object_ = object;
        return object_;
    }

    void Close() {
        if (object_) {
            GFXDllReleaseObject(object_);
            object_ = nullptr;
        }
    }

private:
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

bool ImportFileIntoArchive(const std::string& clientDir, const std::string& archiveName,
                           const std::string& innerPath, const std::string& sourcePath,
                           IReplacerUi& ui) {
    std::ifstream input(sourcePath, std::ios::binary);
    if (!input) {
        ui.Message(FormatText(texts::kDamagedTemp, sourcePath.c_str()), texts::kCaption,
                   EMessageIcon::Error);
        return false;
    }
    std::vector<char> bytes((std::istreambuf_iterator<char>(input)),
                            std::istreambuf_iterator<char>());

    GfxFileManager gfx;
    IFileManager* files = gfx.CreateObject();
    if (!files) {
        ui.Message(texts::kDamagedMedia, texts::kCaption, EMessageIcon::Error);
        return false;
    }

    const std::string archivePath = clientDir + "\\" + archiveName;
    if (!files->OpenContainer(archivePath.c_str(), "169841", 1)) {
        ui.Message(texts::kDamagedMedia, texts::kCaption, EMessageIcon::Error);
        return false;
    }

    const std::int32_t handle =
        CreatePk2File(files, innerPath, static_cast<std::uint32_t>(bytes.size()));
    if (handle < 0) {
        ui.Message(FormatText(texts::kReplaceFailed, archivePath.c_str()), texts::kCaption,
                   EMessageIcon::Error);
        return false;
    }
    std::uint32_t written = 0;
    const bool ok = files->Write(handle, bytes.data(), static_cast<std::uint32_t>(bytes.size()),
                                 &written) != 0 &&
                    written == bytes.size();
    files->Close(handle);
    if (!ok) {
        ui.Message(FormatText(texts::kReplaceFailed, archivePath.c_str()), texts::kCaption,
                   EMessageIcon::Error);
    }
    return ok;
}

} // namespace replacer
