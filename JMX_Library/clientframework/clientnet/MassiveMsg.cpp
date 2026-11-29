// Native File: JMX_Library/NetEngine/massivemsg.cpp
// RTTI Class: CMassiveMsg (VTable VA: 0x00E1B53C)
// VAs: 0x004D5F20, 0x004D5F90, 0x004D6030, 0x004D60F0, 0x004D63B0, 0x004D6430, 0x004D6440, 0x004D7E80

#include "massivemsg.h"
#include "NetEngine.h"

#include <cassert>

// VA: 0x004D5F90 / 0x004D7E80
CMassiveMsg::~CMassiveMsg() {
    ReleaseChunks();
}

// VA: 0x004D6430
void CMassiveMsg::BeginReceive(uint16_t msgId, uint16_t chunkCount) noexcept {
    ReleaseChunks();
    m_wMsgID        = msgId;
    m_wRemainChunks = chunkCount;
    m_nCurrentReadMsg = 0;
    m_pCurrentReadMsg = nullptr;
}

// VA: 0x004D6440
bool CMassiveMsg::AppendChunk(CMsg* chunk) {
    if (!chunk) {
        return false;
    }
    InterlockedIncrement(&chunk->m_refCount);
    m_MsgList.push_back(chunk);
    m_nCurrentReadMsg = 0;
    if (!m_MsgList.empty()) {
        m_pCurrentReadMsg = m_MsgList[0];
    }
    if (m_wRemainChunks > 0) {
        --m_wRemainChunks;
    }
    return m_wRemainChunks == 0;
}

// VA: 0x004D6030 / 0x004D63B0
void CMassiveMsg::ReleaseChunks() {
    for (CMsg* msg : m_MsgList) {
        if (msg) {
            msg->FlushReadToWrite();
            if (CNetEngine::Global()) {
                CNetEngine::Global()->FreeMsg(msg);
            }
        }
    }
    m_MsgList.clear();
    m_pCurrentReadMsg = nullptr;
    m_nCurrentReadMsg = 0;
}

size_t CMassiveMsg::TotalDataBytes() const noexcept {
    size_t total = 0;
    for (size_t i = m_nCurrentReadMsg; i < m_MsgList.size(); ++i) {
        if (m_MsgList[i]) {
            total += m_MsgList[i]->RemainingRead();
        }
    }
    return total;
}

// VA: 0x004D60F0
void CMassiveMsg::ReadBytes(void* dst, size_t len) {
    auto* out = static_cast<uint8_t*>(dst);
    size_t remaining = len;

    while (remaining > 0) {
        if (!m_pCurrentReadMsg) {
            throw 0;
        }
        const uint16_t avail = m_pCurrentReadMsg->RemainingRead();
        if (remaining <= avail) {
            m_pCurrentReadMsg->ReadBytes(out, remaining);
            return;
        }
        if (avail == 0) {
            ++m_nCurrentReadMsg;
            // Preserves assertion: "(size_t)m_nCurrentReadMsg < m_MsgList.size()" at line 89/99 of .\massivemsg.cpp
            assert(m_nCurrentReadMsg < m_MsgList.size());
            if (m_nCurrentReadMsg >= m_MsgList.size()) {
                throw 0;
            }
            m_pCurrentReadMsg = m_MsgList[m_nCurrentReadMsg];
        } else {
            m_pCurrentReadMsg->ReadBytes(out, avail);
            out += avail;
            remaining -= avail;
            ++m_nCurrentReadMsg;
            assert(m_nCurrentReadMsg < m_MsgList.size());
            if (m_nCurrentReadMsg >= m_MsgList.size()) {
                throw 0;
            }
            m_pCurrentReadMsg = m_MsgList[m_nCurrentReadMsg];
        }
    }
}

// VA: 0x004D3750
CMassiveMsg& CMassiveMsg::ReadAnsiString(std::string& out) {
    uint16_t strLen = 0;
    ReadBytes(&strLen, sizeof(strLen));
    if (strLen == 0) {
        out.clear();
        return *this;
    }
    out.resize(strLen);
    ReadBytes(out.data(), strLen);
    return *this;
}
