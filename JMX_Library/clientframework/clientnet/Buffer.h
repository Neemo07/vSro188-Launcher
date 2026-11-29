#pragma once

// Native File: JMX_Library/NetEngine/Buffer.cpp (header companion)
// RTTI Class: CBuffer (VTable VA: 0x00E1A388)

#include <cstddef>
#include <cstdint>

class CBuffer {
public:
    static constexpr size_t kInlineSize = 128;

    // VA: 0x004ACAA0
    CBuffer() noexcept;

    // VA: 0x004ACAC0 / 0x004ACAE0
    virtual ~CBuffer();

    // VA: 0x004ACB00
    uint8_t* ReserveWrite(size_t extraBytes);

    // VA: 0x004ACBA0
    void Reset() noexcept;

    // VA: 0x004ACC20
    void Compact() noexcept;

    // VA: 0x004ACC50
    void ShrinkToFit();

    void Write(const void* data, size_t len);
    void Consume(size_t len) noexcept;

    // VA: 0x004ACDA0
    [[nodiscard]] const uint8_t* ReadPtr() const noexcept { return m_pReadPtr; }
    [[nodiscard]] uint8_t*       ReadPtrMutable() noexcept { return m_pReadPtr; }

    // VA: 0x004ACF10
    [[nodiscard]] uint8_t*       WritePtr() noexcept { return m_pWritePtr; }
    [[nodiscard]] size_t         ReadableBytes() const noexcept { return static_cast<size_t>(m_pWritePtr - m_pReadPtr); }
    [[nodiscard]] size_t         Capacity() const noexcept { return static_cast<size_t>(m_pBufEnd - m_pBufStart); }

private:
    uint8_t* m_pBufStart{m_inlineBuf};
    uint8_t* m_pBufEnd{m_inlineBuf + kInlineSize};
    uint8_t* m_pReadPtr{m_inlineBuf};
    uint8_t* m_pWritePtr{m_inlineBuf};
    uint8_t  m_inlineBuf[kInlineSize]{};
};
