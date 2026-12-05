#include "ConfigCodec.h"

#include "FileUtil.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>

namespace {

uint32_t ReadU32(const uint8_t* p) noexcept {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

void WriteU32(uint8_t* p, uint32_t value) noexcept {
    p[0] = static_cast<uint8_t>(value & 0xFFu);
    p[1] = static_cast<uint8_t>((value >> 8) & 0xFFu);
    p[2] = static_cast<uint8_t>((value >> 16) & 0xFFu);
    p[3] = static_cast<uint8_t>((value >> 24) & 0xFFu);
}

bool SameConfig(const LauncherConfig& a, const LauncherConfig& b) noexcept {
    return a.format == b.format && a.version == b.version && a.width == b.width &&
           a.height == b.height && a.graphic == b.graphic &&
           a.brightness == b.brightness && a.changed == b.changed && a.sound == b.sound &&
           a.language == b.language && a.graphic2 == b.graphic2 &&
           a.graphic1Check == b.graphic1Check;
}

} // namespace

bool DecodeLauncherConfig(std::span<const uint8_t> bytes, LauncherConfig& out,
                          std::string& error) {
    if (bytes.size() < 4) {
        error = "file is shorter than the 4-byte format field";
        return false;
    }

    LauncherConfig config{};
    const uint32_t format = ReadU32(bytes.data());
    if (format == 1) {
        if (bytes.size() < 20) {
            error = "format 1 needs at least 20 bytes, found " + std::to_string(bytes.size());
            return false;
        }
        const uint8_t* raw = bytes.data() + 4;
        const uint32_t rawFormat = ReadU32(raw);
        if (rawFormat != 1) {
            error = "format-1 block starts with " + std::to_string(rawFormat) +
                    " instead of 1";
            return false;
        }
        config.format = 1;
        config.version = 1;
        config.width = ReadU32(raw + 4);
        config.height = ReadU32(raw + 8);
        std::array<uint8_t, 7> tail{1, 2, 0, 1, 0, 1, 1};
        for (size_t i = 0; i < 4; ++i) {
            tail[i] = raw[12 + i];
        }
        config.SetTail(tail);
    } else if (format == 2 || format == 3) {
        const size_t minimum = format == 2 ? 21 : 23;
        if (bytes.size() < minimum) {
            error = "format " + std::to_string(format) + " needs at least " +
                    std::to_string(minimum) + " bytes, found " + std::to_string(bytes.size());
            return false;
        }
        config.format = format;
        config.version = ReadU32(bytes.data() + 4);
        config.width = ReadU32(bytes.data() + 8);
        config.height = ReadU32(bytes.data() + 12);
        std::array<uint8_t, 7> tail{1, 2, 0, 1, 0, 1, 1};
        const size_t tailBytes = format == 2 ? 5 : 7;
        for (size_t i = 0; i < tailBytes; ++i) {
            tail[i] = bytes[16 + i];
        }
        config.SetTail(tail);
    } else {
        error = "unsupported silkcfg format " + std::to_string(format);
        return false;
    }

    out = config;
    return true;
}

std::vector<uint8_t> EncodeLauncherConfig(const LauncherConfig& config) {
    std::vector<uint8_t> bytes(23, 0);
    WriteU32(bytes.data(), config.format);
    WriteU32(bytes.data() + 4, config.version);
    WriteU32(bytes.data() + 8, config.width);
    WriteU32(bytes.data() + 12, config.height);
    const auto tail = config.Tail();
    for (size_t i = 0; i < tail.size(); ++i) {
        bytes[16 + i] = tail[i];
    }
    return bytes;
}

bool ValidateLauncherConfig(const LauncherConfig& config, std::string& error) {
    if (config.format < 1 || config.format > 3) {
        error = "format must be 1, 2 or 3";
        return false;
    }
    if (config.format == 1 && config.version != 1) {
        error = "format 1 requires version 1 (the reader treats version as the format tag)";
        return false;
    }
    if (config.width == 0 || config.width > 16384 || config.height == 0 ||
        config.height > 16384) {
        error = "width and height must be between 1 and 16384";
        return false;
    }
    if (config.graphic > 4 || config.brightness > 4 || config.graphic2 > 4) {
        error = "graphic, brightness and graphic2 must be between 0 and 4";
        return false;
    }
    if (config.sound > 1) {
        error = "sound must be 0 or 1";
        return false;
    }
    if (config.graphic1Check != 1 && config.graphic1Check != 2) {
        error = "graphic1Check must be 1 (checked) or 2 (unchecked)";
        return false;
    }
    return true;
}

bool PrepareLauncherConfigForSave(LauncherConfig& config, std::string& error) {
    // The client's save path always marks the block dirty.  It also resets the
    // tail fields that the format-1/2 readers never load, so the stored file
    // shows the values the client will actually use.
    config.changed = 1;
    if (config.format == 1) {
        config.version = 1;
        config.language = 0;
        config.graphic2 = 1;
        config.graphic1Check = 1;
    } else if (config.format == 2) {
        config.graphic2 = 1;
        config.graphic1Check = 1;
    }
    return ValidateLauncherConfig(config, error);
}

bool LoadConfigFile(const std::filesystem::path& path, LauncherConfig& config,
                    std::string& error) {
    std::vector<uint8_t> bytes;
    if (!ReadAllBytes(path, bytes, error)) {
        return false;
    }
    return DecodeLauncherConfig(bytes, config, error);
}

bool SaveConfigFile(const std::filesystem::path& path, LauncherConfig config,
                    std::string& error) {
    if (!PrepareLauncherConfigForSave(config, error)) {
        return false;
    }

    std::error_code existsError;
    const bool existed = std::filesystem::exists(path, existsError);
    if (existsError) {
        error = "cannot inspect " + PathToUtf8(path) + ": " + existsError.message();
        return false;
    }

    const std::vector<uint8_t> bytes = EncodeLauncherConfig(config);
    if (!SaveBytesVerified(path, bytes, error)) {
        return false;
    }

    LauncherConfig check{};
    std::string readError;
    const bool decoded = LoadConfigFile(path, check, readError);
    if (!decoded || !SameConfig(config, check)) {
        std::string detail = decoded
                                 ? std::string("saved file decoded to different values")
                                 : ("saved file did not decode: " + readError);
        if (existed) {
            std::string restoreError;
            if (!RestoreFromBackup(path, restoreError)) {
                detail += "; restoring the backup failed: " + restoreError;
            }
        } else {
            std::error_code removeError;
            std::filesystem::remove(path, removeError);
            if (removeError) {
                detail += "; removing the new file failed: " + removeError.message();
            }
        }
        error = detail;
        return false;
    }
    return true;
}

bool RestoreConfigFile(const std::filesystem::path& path, std::string& error) {
    if (!RestoreFromBackup(path, error)) {
        return false;
    }
    LauncherConfig check{};
    std::string readError;
    if (!LoadConfigFile(path, check, readError)) {
        error = "restored file did not decode: " + readError;
        return false;
    }
    return true;
}
