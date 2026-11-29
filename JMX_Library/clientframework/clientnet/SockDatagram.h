#pragma once

// Native File: JMX_Library/NetEngine/SockDatagram.cpp (header companion)
// RTTI Class: CSockDatagram (VTable VA: 0x00E1AF30, 7 methods)

#include "BaseSocket.h"
#include "BlowFish.h"
#include "Msg.h"
#include "Que.h"

#include <cstdint>

class CClientProcess;
class CPeerProcessOverlapped;

// VA: 0x004A6F40, 0x004C3320..0x004C40E0
class CSockDatagram : public CBaseSocket {
public:
    // VA: 0x004C3330
    CSockDatagram();

    // VA: 0x004A6F40 / 0x004C3430
    ~CSockDatagram() override;

    // VA: 0x004C4090
    int32_t BindProactor(CServiceObjectSock* proactor, int32_t param) override;

    // VA: 0x004C3F50
    int32_t OnIOComplete(uint32_t bytesTransferred, IoOverlappedHeader* overlapped) override;

    // VA: 0x004AFD20
    void OnTimerTick() override {}

    // VA: 0x004C3590
    int32_t Close() override;

    // VA: 0x004C40E0
    virtual IoOverlappedBuffer* GetOverlappedIfMatch(int32_t kind) noexcept;

    // VA: 0x004C3320
    virtual IoOverlappedBuffer* GetRecvOverlapped() noexcept { return &m_recvBuf; }

    // VA: 0x004C36C0
    void ResetState();

    // VA: 0x004C39F0
    int32_t SendTo(const sockaddr* to, CMsg* msg);

    // VA: 0x004C3E90
    int32_t PostRecvFrom();

    bool Bind(const sockaddr* localAddr);
    void SetPeerOwner(CClientProcess* proc) noexcept { m_clientProcess = proc; }

private:
    int32_t WrapDatagramMsg(CMsg*& msg);
    int32_t UnwrapDatagramMsg(uint16_t& outDataSize);
    int32_t OnRecvFromCompleted(uint32_t bytesTransferred, IoOverlappedHeader* overlapped);
    int32_t OnSendCompleted(uint32_t bytesTransferred, IoOverlappedHeader* overlapped);
    int32_t DispatchReceivedMsg(CMsg* msg);

    IoOverlappedBuffer m_recvBuf{};             // +80
    CMsg*              m_partialRecvMsg{nullptr}; // +148
    CClientProcess*    m_clientProcess{nullptr};  // +152
    IQue<CMsg*>*       m_sendQueue{nullptr};      // +156
    uint32_t           m_recvBytesCopied{0};      // +160
    volatile LONG      m_outstandingSends{0};     // +164
    uint8_t            m_reservedFlag{0};         // +168
    CBlowFish          m_blowfish;                // +172
    sockaddr_in        m_fromAddr{};              // +184
    int32_t            m_fromAddrLen{sizeof(sockaddr_in)}; // +200
};
