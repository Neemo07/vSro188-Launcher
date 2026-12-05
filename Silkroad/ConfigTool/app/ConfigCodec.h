#pragma once

// silkcfg.dat codec.  The authoritative reader/writer lives in
// Silkroad/Launcher/app/ConfigModel.cpp (sub_43B5C0 / sub_43B850); this copy is
// kept byte-compatible so the standalone tool does not need the launcher
// libraries.
//
// Format 1: [u32 1][16 raw bytes]                (20 bytes read)
// Format 2: [u32 2][version][w][h][5 tail bytes] (21 bytes read)
// Format 3: [u32 3][version][w][h][7 tail bytes] (23 bytes read)
// The launcher writer always emits the 23-byte format-3 layout.

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

struct LauncherConfig {
    uint32_t format{3};
    uint32_t version{1};
    uint32_t width{1024};
    uint32_t height{768};
    uint8_t graphic{0};
    uint8_t brightness{2};
    uint8_t changed{1};
    uint8_t sound{1};
    uint8_t language{0};
    uint8_t graphic2{1};
    uint8_t graphic1Check{1};

    [[nodiscard]] std::array<uint8_t, 7> Tail() const noexcept {
        return {graphic, brightness, changed, sound, language, graphic2, graphic1Check};
    }

    void SetTail(const std::array<uint8_t, 7>& tail) noexcept {
        graphic = tail[0];
        brightness = tail[1];
        changed = tail[2];
        sound = tail[3];
        language = tail[4];
        graphic2 = tail[5];
        graphic1Check = tail[6];
    }
};

// Decodes a file image.  Extra bytes past the format's read size are ignored,
// exactly like the client.  Returns false only when the image is too short or
// carries an unsupported format.
bool DecodeLauncherConfig(std::span<const uint8_t> bytes, LauncherConfig& out, std::string& error);

// Serializes the canonical 23-byte image.
std::vector<uint8_t> EncodeLauncherConfig(const LauncherConfig& config);

// Applies the client's save-time normalization (changed = 1 and the tail fields
// the reader ignores are reset to their effective defaults), then validates.
bool PrepareLauncherConfigForSave(LauncherConfig& config, std::string& error);

// Validates the editable fields without mutating them.
bool ValidateLauncherConfig(const LauncherConfig& config, std::string& error);

// File helpers.  Save makes a <path>.bak copy of the previous contents, writes
// atomically, re-reads the file and restores the backup if the bytes differ.
bool LoadConfigFile(const std::filesystem::path& path, LauncherConfig& config, std::string& error);
bool SaveConfigFile(const std::filesystem::path& path, LauncherConfig config, std::string& error);
bool RestoreConfigFile(const std::filesystem::path& path, std::string& error);
