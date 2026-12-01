#include "Pk2Import.h"

#include "GFXFileManager/IFileManager.hpp"

namespace {

// Unlikely to collide with a patch payload; removed again before returning.
constexpr char kGrowProbe[] = "__sro_grow__.tmp";

} // namespace

int32_t CreatePk2File(IFileManager* files, const std::string& path, uint32_t createFlags) {
    if (files == nullptr || path.empty()) {
        return -1;
    }

    const std::size_t separator = path.find_last_of("\\/");
    const std::string folder =
        separator == std::string::npos ? std::string() : path.substr(0, separator + 1);
    const std::string probe = folder + kGrowProbe;

    // A probe left behind by an interrupted run still occupies a slot; delete
    // it before the zero-byte create so the folder is grown only when needed.
    files->Delete(probe.c_str());
    const int32_t probeHandle = files->Create(probe.c_str(), 0u);
    if (probeHandle < 0) {
        return files->Create(path.c_str(), createFlags);
    }
    files->Close(probeHandle);
    files->Delete(probe.c_str());

    return files->Create(path.c_str(), createFlags);
}
