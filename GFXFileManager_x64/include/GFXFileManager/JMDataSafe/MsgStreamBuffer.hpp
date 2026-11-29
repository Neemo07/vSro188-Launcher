#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

// Matches original path: f:\vss-od\jmx_library\gfx\fm\jmdatasafe\MsgStreamBuffer.h
class CMsgStreamBuffer {
public:
    explicit CMsgStreamBuffer(uint16_t msgId = 0);
    virtual ~CMsgStreamBuffer() = default;

    void     Clear() noexcept;
    void     ResetRead() noexcept { m_readPos = 0; }
    uint16_t GetMsgId() const noexcept { return m_msgId; }
    void     SetMsgId(uint16_t id) noexcept { m_msgId = id; }

    size_t         Size() const noexcept { return m_data.size(); }
    const uint8_t* Data() const noexcept { return m_data.data(); }
    uint8_t*       Data() noexcept { return m_data.data(); }

    void WriteBytes(const void* src, size_t count);
    bool ReadBytes(void* dst, size_t count);

    template <typename T>
        requires std::is_trivially_copyable_v<T>
    CMsgStreamBuffer& operator<<(const T& value) {
        WriteBytes(&value, sizeof(T));
        return *this;
    }

    template <typename T>
        requires std::is_trivially_copyable_v<T>
    CMsgStreamBuffer& operator>>(T& value) {
        ReadBytes(&value, sizeof(T));
        return *this;
    }

    void WriteString(std::string_view str);
    std::string ReadString();

private:
    uint16_t             m_msgId{0};
    std::vector<uint8_t> m_data;
    size_t               m_readPos{0};
};
