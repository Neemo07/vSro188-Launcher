#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

// In gfx::fm, not the global namespace: clientnet carries its own global
// CBlowFish (network Blowfish, different layout). The two coexisted while
// this class lived in the DLL; statically linking both into one executable
// would collide on every mangled name.
namespace gfx::fm {

class CBlowFish {
public:
    static constexpr size_t kBlockSize = 8;
    static constexpr size_t kMaxKeyLen = 56;

    // Exact Joymax PK2 base XOR key verified from GFXFileManager.dll @ 0x83c70
    static constexpr std::array<uint8_t, 10> kJoymaxBaseKey = {
        0x03, 0xF8, 0xE4, 0x44, 0x88, 0x99, 0x3F, 0x64, 0xFE, 0x35
    };

    CBlowFish();
    virtual ~CBlowFish() = default;

    void Initialize(std::span<const uint8_t> key);
    void Initialize(const uint8_t* key, size_t keyLen);

    // Derives the Joymax PK2 Blowfish key by XORing ASCII password with kJoymaxBaseKey
    static size_t DerivePK2Key(std::string_view password, std::span<uint8_t, kMaxKeyLen> outKey);

    size_t GetOutputLength(size_t inputLen) const noexcept;
    size_t Encode(const uint8_t* pInput, uint8_t* pOutput, size_t lSize) const;
    void   Decode(const uint8_t* pInput, uint8_t* pOutput, size_t lSize) const;

private:
    void Encipher(uint32_t& xl, uint32_t& xr) const noexcept;
    void Decipher(uint32_t& xl, uint32_t& xr) const noexcept;
    [[nodiscard]] uint32_t F(uint32_t x) const noexcept;

    std::array<uint32_t, 18>              m_P{};
    std::array<std::array<uint32_t, 256>, 4> m_S{};
};

} // namespace gfx::fm
