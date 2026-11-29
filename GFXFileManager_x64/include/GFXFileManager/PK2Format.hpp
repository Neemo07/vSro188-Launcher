#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace gfx::fm {

inline constexpr char     kPK2Signature[30] = "JoyMax File Manager!\n";
inline constexpr uint32_t kPK2Version       = 0x01000002;
inline constexpr char     kPK2ChecksumSeed[16] = "Joymax Pak File";
inline constexpr size_t   kPK2EntriesPerBlock = 20;
inline constexpr size_t   kPK2PageSize        = 4096;

enum class PK2EntryType : uint8_t {
    Empty  = 0,
    Folder = 1,
    File   = 2,
};

#pragma pack(push, 1)

struct SPK2Header {
    char     name[30];      // "JoyMax File Manager!\n"
    uint32_t version;       // 0x01000002
    uint8_t  encryption;    // 0 = plaintext, 1 = Blowfish ECB
    uint8_t  verify[16];    // Blowfish-encrypted "Joymax Pak File\0" (first 3 bytes checked)
    uint8_t  reserved[205]; // Zero padding to 256 bytes
};
static_assert(std::is_trivially_copyable_v<SPK2Header>);
static_assert(sizeof(SPK2Header) == 256, "SPK2Header must be 256 bytes");

struct SPackObj {
    uint8_t  type;          // 0=Empty, 1=Folder, 2=File (+0x00)
    char     name[89];      // Null-terminated entry name ASCII (+0x01..+0x59, 0x59 bytes per GFXFileManager.dll)
    uint64_t createTime;    // FILETIME (+0x5a)
    uint64_t modifyTime;    // FILETIME (+0x62)
    uint64_t position;      // Offset to data (File) or child SPK2Block (Folder) (+0x6a)
    uint32_t size;          // File size in bytes (0 for Folder) (+0x72)
    uint64_t nextChain;     // Offset to next SPK2Block in chain (0 if none) (+0x76)
    uint8_t  padding[2];    // Padding to 128 bytes (+0x7e)
};
static_assert(std::is_trivially_copyable_v<SPackObj>);
static_assert(std::is_standard_layout_v<SPackObj>);
static_assert(sizeof(SPackObj) == 128, "SPackObj must be 128 bytes");
static_assert(offsetof(SPackObj, createTime) == 0x5a, "SPackObj::createTime offset mismatch");
static_assert(offsetof(SPackObj, modifyTime) == 0x62, "SPackObj::modifyTime offset mismatch");
static_assert(offsetof(SPackObj, position)   == 0x6a, "SPackObj::position offset mismatch");
static_assert(offsetof(SPackObj, size)       == 0x72, "SPackObj::size offset mismatch");
static_assert(offsetof(SPackObj, nextChain)  == 0x76, "SPackObj::nextChain offset mismatch");

struct SPK2Block {
    SPackObj entries[kPK2EntriesPerBlock];
};
static_assert(std::is_trivially_copyable_v<SPK2Block>);
static_assert(sizeof(SPK2Block) == 2560, "SPK2Block must be 2560 bytes");

#pragma pack(pop)

} // namespace gfx::fm
