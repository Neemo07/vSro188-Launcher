#pragma once

// Native File: JMX_Library/NetEngine/SockSystem.cpp (header companion)
// RTTI Class: CSockSystem (VTable VA: 0x00E1ADCC)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <mswsock.h>
#include <ws2tcpip.h>

#include <cstdint>

class CSockSystem {
public:
    // VA: 0x004C0290
    CSockSystem() noexcept = default;

    // VA: 0x004C02A0 / 0x004C02C0
    virtual ~CSockSystem();

    // VA: 0x004C02D0 / 0x004C0650 / 0x004C0460
    bool Initialize(uint8_t minorVer = 2, uint8_t majorVer = 2) noexcept;

    // VA: 0x004C06F0
    void Shutdown() noexcept;

    // VA: 0x004C02F0
    static bool GetLocalAddress(in_addr* outAddr, char* outText, size_t outTextChars) noexcept;

    // VA: 0x004C0380
    static bool GetPeerAddress(SOCKET sock, uint32_t* outAddrBe, char* outText, size_t outTextChars) noexcept;

    // VA: 0x004C0410
    static uint32_t ResolveHostIPv4(const char* hostOrIp) noexcept;

    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized != 0; }

    inline static LPFN_ACCEPTEX             s_pfnAcceptEx             = nullptr; // VA: 0x0115B0B0
    inline static LPFN_GETACCEPTEXSOCKADDRS s_pfnGetAcceptExSockaddrs = nullptr; // VA: 0x0115B0B4
    inline static LPFN_TRANSMITFILE         s_pfnTransmitFile         = nullptr; // VA: 0x0115B0B8

private:
    bool LoadWinsockExtensions() noexcept;

    int32_t m_initialized{0};
};
