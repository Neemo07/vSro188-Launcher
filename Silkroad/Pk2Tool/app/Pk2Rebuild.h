#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace pk2tool {

inline constexpr char kDefaultPassword[] = "169841";

struct RebuildStats {
    uint32_t files{0};
    uint32_t folders{0};
    uint64_t payloadBytes{0};
    uint64_t sourceBytes{0};
    uint64_t outputBytes{0};
};

// Rebuilds `source` into a compact archive at `output` with the canonical
// layout: header, every directory block, then every file payload. The source
// is only read. `output` must differ from `source`.
bool RebuildArchive(const std::filesystem::path& source,
                    const std::filesystem::path& output,
                    const std::string& password,
                    RebuildStats& stats,
                    std::string& error);

} // namespace pk2tool
