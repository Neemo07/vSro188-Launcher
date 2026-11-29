#pragma once

// Native File: JMX_Library/NetEngine/BlowFish.cpp (header companion)
// RTTI Class: CBlowFish (VTable VA: 0x00E1A2E4)

#include <cstddef>
#include <cstdint>

class CBlowFish {
public:
    static constexpr size_t kPBoxWords  = 18;
    static constexpr size_t kSBoxCount  = 4;
    static constexpr size_t kSBoxWords  = 256;

    // VA: 0x004A9CD0
    CBlowFish();

    // VA: 0x004A9D00 / 0x004A9D20
    virtual ~CBlowFish();

    // VA: 0x004AA4C0
    void Initialize(const uint8_t* key, size_t keyLen) noexcept;

    // VA: 0x004AA8C0
    static size_t GetOutputLength(size_t inputLen) noexcept;

    // VA: 0x004AA8D0
    size_t Encode(const uint8_t* input, uint8_t* output, size_t len) const noexcept;

    // VA: 0x004AAA20
    void Decode(const uint8_t* input, uint8_t* output, size_t len) const noexcept;

private:
    // VA: 0x004A9D40
    void Encipher(uint32_t* xl, uint32_t* xr) const noexcept;

    // VA: 0x004AA100
    void Decipher(uint32_t* xl, uint32_t* xr) const noexcept;

    uint32_t* m_pBox{nullptr}; // 18 * 4 = 0x48 bytes
    uint32_t* m_sBox{nullptr}; // 4 * 256 * 4 = 0x1000 bytes
};
