// Native File: Silkroad/Launcher/app/Dialogs.cpp (CConfigWindow state companion)

#include "ConfigModel.h"

#include <windows.h>

#include <cstring>
#include <string>

namespace {

std::string ConfigFilePath() {
    char buffer[MAX_PATH]{};
    GetModuleFileNameA(nullptr, buffer, MAX_PATH);
    std::string base = buffer;
    const size_t slash = base.find_last_of("\\/");
    if (slash != std::string::npos) {
        base.resize(slash);
    } else {
        base.clear();
    }
    return base + "\\silkcfg.dat";
}

bool ReadExact(HANDLE file, void* target, DWORD bytes) {
    DWORD read = 0;
    return ReadFile(file, target, bytes, &read, nullptr) && read == bytes;
}

bool WriteExact(HANDLE file, const void* source, DWORD bytes) {
    DWORD written = 0;
    return WriteFile(file, source, bytes, &written, nullptr) && written == bytes;
}

} // namespace

bool LoadLauncherConfig(SLauncherConfig& config) {
    const std::string path = ConfigFilePath();
    HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    uint32_t format = 0;
    bool ok = ReadExact(file, &format, sizeof(format));
    if (ok && format == 1) {
        // sub_43B5C0 re-reads 16 raw bytes over +392..+407, so the block
        // overwrites format/width/height and the first four trailing bytes.
        std::array<uint8_t, 16> raw{};
        ok = ReadExact(file, raw.data(), static_cast<DWORD>(raw.size()));
        if (ok) {
            std::memcpy(&config.format, raw.data(), sizeof(config.format));
            std::memcpy(&config.width, raw.data() + 4, sizeof(config.width));
            std::memcpy(&config.height, raw.data() + 8, sizeof(config.height));
            config.graphic = raw[12];
            config.brightness = raw[13];
            config.changed = raw[14];
            config.sound = raw[15];
        }
    } else if (ok && format < 4) {
        uint32_t version = 0;
        uint32_t width = 0;
        uint32_t height = 0;
        // +409 and +410 keep their constructor defaults unless format == 3.
        // ConfigWindow.cpp:166,170 in the reference: graphic2 starts at 2.
        std::array<uint8_t, 7> tail{2, 2, 0, 1, 0, 2, 1};
        ok = ReadExact(file, &version, sizeof(version)) &&
             ReadExact(file, &width, sizeof(width)) &&
             ReadExact(file, &height, sizeof(height)) &&
             ReadExact(file, tail.data(), 5);
        if (ok && format == 3) {
            ok = ReadExact(file, tail.data() + 5, 2);
        }
        if (ok) {
            config.format = format;
            config.version = version;
            config.width = width;
            config.height = height;
            config.SetTail(tail);
        }
    } else {
        ok = false;
    }
    CloseHandle(file);
    return ok;
}

bool SaveLauncherConfig(const SLauncherConfig& config) {
    const std::string path = ConfigFilePath();
    HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    const auto tail = config.Tail();
    // sub_43B850 always writes format, version, width, height and all seven
    // trailing bytes regardless of the format value.
    bool ok = WriteExact(file, &config.format, sizeof(config.format)) &&
              WriteExact(file, &config.version, sizeof(config.version)) &&
              WriteExact(file, &config.width, sizeof(config.width)) &&
              WriteExact(file, &config.height, sizeof(config.height)) &&
              WriteExact(file, tail.data(), static_cast<DWORD>(tail.size()));
    CloseHandle(file);
    return ok;
}
