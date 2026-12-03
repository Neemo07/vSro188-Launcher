#include "AssetBytes.h"

#include "GFXFileManager/IFileManager.hpp"

#include <filesystem>
#include <fstream>

namespace launcher {

bool ReadAssetBytes(const std::string& clientRoot, IFileManager* files,
                    const char* name, std::vector<std::byte>& out) {
    out.clear();
    if (name == nullptr || *name == '\0') {
        return false;
    }

    std::string stem(name);
    const size_t dot = stem.find_last_of('.');
    if (dot != std::string::npos) {
        stem.resize(dot);
    }

    // Skin override: a loose Launcher\<stem>.png beside the launcher wins over
    // both archives, so an artist can iterate without repacking Media.pk2.
    if (!clientRoot.empty()) {
        const std::filesystem::path local =
            std::filesystem::path(clientRoot) / "Launcher" / (stem + ".png");
        std::ifstream file(local, std::ios::binary | std::ios::ate);
        if (file) {
            const std::streamoff length = file.tellg();
            if (length > 0) {
                out.resize(static_cast<size_t>(length));
                file.seekg(0, std::ios::beg);
                if (file.read(reinterpret_cast<char*>(out.data()),
                              static_cast<std::streamsize>(length))) {
                    return true;
                }
            }
            out.clear();
        }
    }

    if (files == nullptr) {
        return false;
    }
    const auto readArchive = [files, &out](const std::string& path) {
        const int32_t handle = files->Open(path.c_str(), 0, 0);
        if (handle < 0) {
            return false;
        }
        const uint32_t size = files->GetFileSize(handle, nullptr);
        out.resize(size);
        uint32_t read = 0;
        if (size != 0) {
            files->Read(handle, out.data(), size, &read);
        }
        files->Close(handle);
        out.resize(read);
        return read != 0;
    };

    if (readArchive(std::string("Launcher\\") + stem + ".png")) {
        return true;
    }
    return readArchive(std::string("Launcher\\") + name);
}

}  // namespace launcher
