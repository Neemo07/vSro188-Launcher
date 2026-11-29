#pragma once

// Native File: JMX_Library/NetEngine/massivemsg.cpp (header companion)
// RTTI Class: CMassiveMsg (VTable VA: 0x00E1B53C, 1 method)

#include "Msg.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// VA: 0x004D5F20, 0x004D5F90, 0x004D6030, 0x004D60F0, 0x004D63B0, 0x004D6430, 0x004D6440, 0x004D7E80
class CMassiveMsg {
public:
    // VA: 0x004D5F20
    CMassiveMsg() noexcept = default;

    // VA: 0x004D5F90 / 0x004D7E80
    virtual ~CMassiveMsg();

    // VA: 0x004D6430
    void BeginReceive(uint16_t msgId, uint16_t chunkCount) noexcept;

    // VA: 0x004D6440
    bool AppendChunk(CMsg* chunk);

    // VA: 0x004D6030 / 0x004D63B0
    void ReleaseChunks();

    // VA: 0x004D60F0
    void ReadBytes(void* dst, size_t len);

    template <typename T>
    CMassiveMsg& operator>>(T& val) {
        ReadBytes(&val, sizeof(T));
        return *this;
    }

    CMassiveMsg& ReadAnsiString(std::string& out);

    [[nodiscard]] uint16_t GetMsgID() const noexcept { return m_wMsgID; }
    [[nodiscard]] uint16_t RemainingCount() const noexcept { return m_wRemainChunks; }
    [[nodiscard]] uint32_t GetSessionID() const noexcept { return m_nSessionID; }
    [[nodiscard]] size_t   TotalDataBytes() const noexcept;
    void                   SetSessionID(uint32_t sid) noexcept { m_nSessionID = sid; }

private:
    std::vector<CMsg*> m_MsgList;                // +4  (vector begin/end/cap)
    size_t             m_nCurrentReadMsg{0};     // +20
    int32_t            m_reservedMode{2};        // +24
    uint8_t            m_flags{0};               // +28
    uint16_t           m_wMsgID{0};              // +30
    uint16_t           m_wRemainChunks{0};       // +32
    uint32_t           m_nSessionID{0};          // +36
    CMsg*              m_pCurrentReadMsg{nullptr}; // +40
};
