#pragma once

// Launcher entries inside Media.pk2:
//
//     SV.T              client version (Blowfish, key "SILKROAD")
//     GATEPORT.TXT      gateway port
//     DIVISIONINFO.TXT  service type byte, then divisions and their addresses
//
// The codecs mirror tools/pk2/pk2io.py byte for byte, including the SV.T
// entry size the client ships with (1024 bytes, zero padded).

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pk2tool {

inline constexpr char kSvtEntry[] = "SV.T";
inline constexpr char kPortEntry[] = "GATEPORT.TXT";
inline constexpr char kDivisionEntry[] = "DIVISIONINFO.TXT";
inline constexpr char kBackupSuffix[] = ".launcher_entries.json";
inline constexpr size_t kSvtEntryBytes = 1024;
inline constexpr std::array<const char*, 3> kEntryNames = {
    kSvtEntry, kPortEntry, kDivisionEntry};

struct Division {
    std::string name;
    std::vector<std::string> addresses;

    bool operator==(const Division&) const = default;
};

struct LauncherEntries {
    std::array<bool, 3> present{};
    std::array<std::string, 3> raw;
    std::optional<uint32_t> version;
    std::optional<uint16_t> port;
    std::optional<uint8_t> contentId;
    std::vector<Division> divisions;
};

// Raw entry codecs.  All strings are bytes as stored in the archive.
bool DecodeSvt(std::string_view blob, uint32_t& version, std::string& error);
std::string EncodeSvt(uint32_t version);

bool DecodePort(std::string_view blob, uint16_t& port, std::string& error);
std::string EncodePort(uint16_t port);

bool DecodeDivisionInfo(std::string_view blob, uint8_t& contentId,
                        std::vector<Division>& divisions, std::string& error);
std::string EncodeDivisionInfo(uint8_t contentId, const std::vector<Division>& divisions);

// JSON string literal (with quotes) for the --dump report and the backup file.
std::string JsonQuote(std::string_view text);

// Archive operations.
bool LoadEntries(const std::filesystem::path& archive, LauncherEntries& out,
                 std::string& error);
bool SaveEntries(const std::filesystem::path& archive, uint32_t version, uint16_t port,
                 uint8_t contentId, const std::vector<Division>& divisions,
                 std::string& error);
bool RestoreEntries(const std::filesystem::path& archive, std::string& error);

} // namespace pk2tool
