#include "GFXFileManager/JMDataSafe/MsgStreamBuffer.hpp"

CMsgStreamBuffer::CMsgStreamBuffer(uint16_t msgId) : m_msgId(msgId) {}

void CMsgStreamBuffer::Clear() noexcept {
    m_data.clear();
    m_readPos = 0;
}

void CMsgStreamBuffer::WriteBytes(const void* src, size_t count) {
    if (!src || count == 0) return;
    const auto* bytes = static_cast<const uint8_t*>(src);
    m_data.insert(m_data.end(), bytes, bytes + count);
}

bool CMsgStreamBuffer::ReadBytes(void* dst, size_t count) {
    if (!dst || count == 0) return true;
    if (m_readPos + count > m_data.size()) return false;
    std::memcpy(dst, m_data.data() + m_readPos, count);
    m_readPos += count;
    return true;
}

void CMsgStreamBuffer::WriteString(std::string_view str) {
    const auto len = static_cast<uint16_t>(str.size());
    *this << len;
    if (len > 0) {
        WriteBytes(str.data(), len);
    }
}

std::string CMsgStreamBuffer::ReadString() {
    uint16_t len = 0;
    if (!ReadBytes(&len, sizeof(len)) || len == 0) {
        return {};
    }
    std::string out(len, '\0');
    if (!ReadBytes(out.data(), len)) {
        return {};
    }
    return out;
}
