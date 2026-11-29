#pragma once

// Native File: JMX_Library/NetEngine/SockListener.cpp (header companion)
// RTTI Class: CSockListener (VTable VA: 0x00E1A9A8, 5 methods)

#include "BaseSocket.h"
#include "SynchObject.h"

#include <cstdint>

class CSockStream;

// VA: 0x004B24D0..0x004B2C50
class CSockListener : public CBaseSocket {
public:
    // VA: 0x004B24D0
    CSockListener();

    // VA: 0x004B2560 / 0x004B2580
    ~CSockListener() override;

    // VA: 0x004B2C50
    int32_t BindProactor(CServiceObjectSock* proactor, int32_t param) override;

    // VA: 0x004B2990
    int32_t OnIOComplete(uint32_t bytesTransferred, IoOverlappedHeader* overlapped) override;

    // VA: 0x004AFD20
    void OnTimerTick() override {}

    // VA: 0x004B2680
    int32_t Close() override;

    // VA: 0x004B2610
    bool Bind(const sockaddr* addr);

    // VA: 0x004B2730
    bool Listen(CServiceObjectSock* proactor);

    // VA: 0x004B2860
    int32_t CompleteAccept(CSockStream* stream);

    // VA: 0x004B2C00
    bool ReturnAcceptStream(CSockStream* stream);

    [[nodiscard]] HANDLE GetAcceptEvent() const noexcept { return m_acceptEvent; }

private:
    int32_t            m_backlog{0x7FFFFFFF}; // +80
    HANDLE             m_acceptEvent{nullptr}; // +88
    uint32_t           m_pendingAccepts{0};   // +92
    CCriticalSectionBS m_listenCs;            // +96
};
