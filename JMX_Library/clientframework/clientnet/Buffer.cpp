// Native File: JMX_Library/NetEngine/Buffer.cpp
// VAs: 0x004ACAA0, 0x004ACAC0, 0x004ACAE0, 0x004ACB00, 0x004ACBA0, 0x004ACC20, 0x004ACC50

#include "Buffer.h"

#include <cstring>

// VA: 0x004ACAA0
CBuffer::CBuffer() noexcept = default;

// VA: 0x004ACAC0 / 0x004ACAE0
CBuffer::~CBuffer() {
    if (m_pBufStart != m_inlineBuf) {
        delete[] m_pBufStart;
        m_pBufStart = m_inlineBuf;
    }
}

// VA: 0x004ACB00
uint8_t* CBuffer::ReserveWrite(size_t extraBytes) {
    if (extraBytes > static_cast<size_t>(m_pBufEnd - m_pWritePtr)) {
        Compact();
        if (extraBytes > static_cast<size_t>(m_pBufEnd - m_pWritePtr)) {
            size_t newCap = static_cast<size_t>(m_pBufEnd - m_pBufStart);
            const size_t needed = static_cast<size_t>(m_pWritePtr - m_pBufStart) + extraBytes;
            do {
                newCap += (newCap >> 1);
            } while (newCap < needed);

            auto* nextBuf = new uint8_t[newCap];
            const size_t dataLen = static_cast<size_t>(m_pWritePtr - m_pReadPtr);
            if (dataLen > 0) {
                std::memcpy(nextBuf, m_pReadPtr, dataLen);
            }
            if (m_pBufStart != m_inlineBuf) {
                delete[] m_pBufStart;
            }
            m_pBufStart = nextBuf;
            m_pBufEnd   = nextBuf + newCap;
            m_pReadPtr  = nextBuf;
            m_pWritePtr = nextBuf + dataLen;
        }
    }
    return m_pWritePtr;
}

// VA: 0x004ACBA0
void CBuffer::Reset() noexcept {
    m_pReadPtr  = m_pBufStart;
    m_pWritePtr = m_pBufStart;
}

// VA: 0x004ACC20
void CBuffer::Compact() noexcept {
    if (m_pBufStart != m_pReadPtr) {
        const size_t dataLen = static_cast<size_t>(m_pWritePtr - m_pReadPtr);
        if (dataLen > 0) {
            std::memmove(m_pBufStart, m_pReadPtr, dataLen);
        }
        m_pReadPtr  = m_pBufStart;
        m_pWritePtr = m_pBufStart + dataLen;
    }
}

// VA: 0x004ACC50
void CBuffer::ShrinkToFit() {
    if (m_pBufStart != m_inlineBuf && m_pWritePtr != m_pBufEnd) {
        const size_t usedTail = static_cast<size_t>(m_pWritePtr - m_pBufStart);
        const size_t targetCap = (usedTail > kInlineSize) ? usedTail : kInlineSize;
        uint8_t* dst = (usedTail > kInlineSize) ? (new uint8_t[targetCap]) : m_inlineBuf;
        const size_t readOff = static_cast<size_t>(m_pReadPtr - m_pBufStart);
        if (usedTail > 0) {
            std::memcpy(dst, m_pBufStart, usedTail);
        }
        delete[] m_pBufStart;
        m_pBufStart = dst;
        m_pBufEnd   = dst + targetCap;
        m_pReadPtr  = dst + readOff;
        m_pWritePtr = dst + usedTail;
    }
}

void CBuffer::Write(const void* data, size_t len) {
    if (!data || len == 0) {
        return;
    }
    uint8_t* dst = ReserveWrite(len);
    std::memcpy(dst, data, len);
    m_pWritePtr += len;
}

void CBuffer::Consume(size_t len) noexcept {
    const size_t avail = ReadableBytes();
    if (len >= avail) {
        Reset();
    } else {
        m_pReadPtr += len;
    }
}
