#pragma once

// Native File: JMX_Library/NetEngine/BaseSocket.cpp (header companion)
// RTTI Classes:
//   CEventHandler (VTable VA: 0x00E1A928, 4 methods)
//   CBaseSocket   (VTable VA: 0x00E1A968, 5 methods)

#include "Msg.h"
#include "SynchObject.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>

#include <cstdint>

class CServiceObjectSock;

// VA: 0x004AF890, 0x004AF8B0 (VTable VA: 0x00E1A928)
class CEventHandler {
public:
    CEventHandler() noexcept = default;
    virtual ~CEventHandler() = default;

    virtual int32_t BindProactor(CServiceObjectSock* proactor, int32_t param) = 0;
    virtual int32_t OnIOComplete(uint32_t bytesTransferred, IoOverlappedHeader* overlapped) = 0;
    virtual void    OnTimerTick() = 0;

protected:
    SOCKET m_socket{INVALID_SOCKET}; // +4
};

// VA: 0x004AFDE0, 0x004AFE60, 0x004AFE80, 0x004AFEF0, 0x004AFF10 (VTable VA: 0x00E1A968)
class CBaseSocket : public CEventHandler {
public:
    CBaseSocket() noexcept = default;
    ~CBaseSocket() override;

    // VA: 0x004AFD20
    void OnTimerTick() override {}

    // VA: 0x004AFEF0
    virtual int32_t Close();

    // VA: 0x004AFF10
    bool CreateSocketHandle(int32_t directionFlag, int32_t protocolType = SOCK_STREAM, bool overlappedFlag = true) noexcept;

    [[nodiscard]] SOCKET  GetSocket() const noexcept { return m_socket; }
    [[nodiscard]] int32_t GetDirection() const noexcept { return m_direction; }
    [[nodiscard]] int32_t GetState() const noexcept { return m_state; }
    [[nodiscard]] int32_t GetAsyncMode() const noexcept { return m_asyncMode; }

protected:
    int32_t            m_state{-1};       // +8 (2=recv-mode, 1=open, -1=closed)
    int32_t            m_direction{0};    // +12 (0=inbound, 1=outbound)
    CCriticalSectionBS m_cs;              // +16
    int32_t            m_asyncMode{-1};   // +76 (1=nonblocking/overlapped)
};
