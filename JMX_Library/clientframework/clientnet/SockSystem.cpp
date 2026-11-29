// Native File: JMX_Library/NetEngine/SockSystem.cpp
// VAs: 0x004C0290, 0x004C02A0, 0x004C02C0, 0x004C02D0, 0x004C02F0, 0x004C0380, 0x004C0410, 0x004C0460, 0x004C0650, 0x004C06F0

#include "SockSystem.h"

#include <cstring>

// VA: 0x004C02C0
CSockSystem::~CSockSystem() {
    Shutdown();
}

// VA: 0x004C0650 + 0x004C02D0
bool CSockSystem::Initialize(uint8_t minorVer, uint8_t majorVer) noexcept {
    if (!m_initialized) {
        WSADATA wsa{};
        const WORD reqVer = MAKEWORD(minorVer, majorVer);
        if (WSAStartup(reqVer, &wsa) != 0) {
            return false;
        }
        if (LOBYTE(wsa.wVersion) != minorVer || HIBYTE(wsa.wVersion) != majorVer) {
            WSACleanup();
            return false;
        }
        m_initialized = 1;
    }
    return LoadWinsockExtensions();
}

// VA: 0x004C06F0
void CSockSystem::Shutdown() noexcept {
    if (m_initialized) {
        WSACleanup();
        m_initialized = 0;
    }
}

// VA: 0x004C0460 (Phase 2 fix: use sizeof(LPFN_*) instead of 4 for x64 WSAIoctl output size)
bool CSockSystem::LoadWinsockExtensions() noexcept {
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET) {
        return false;
    }

    DWORD bytesReturned = 0;
    GUID  guidAccept    = WSAID_ACCEPTEX;
    GUID  guidGetAddrs  = WSAID_GETACCEPTEXSOCKADDRS;
    GUID  guidTransmit  = WSAID_TRANSMITFILE;

    const bool okAccept = WSAIoctl(s, SIO_GET_EXTENSION_FUNCTION_POINTER,
                                   &guidAccept, sizeof(guidAccept),
                                   &s_pfnAcceptEx, sizeof(s_pfnAcceptEx),
                                   &bytesReturned, nullptr, nullptr) != SOCKET_ERROR;
    const bool okAddrs  = WSAIoctl(s, SIO_GET_EXTENSION_FUNCTION_POINTER,
                                   &guidGetAddrs, sizeof(guidGetAddrs),
                                   &s_pfnGetAcceptExSockaddrs, sizeof(s_pfnGetAcceptExSockaddrs),
                                   &bytesReturned, nullptr, nullptr) != SOCKET_ERROR;
    const bool okXmit   = WSAIoctl(s, SIO_GET_EXTENSION_FUNCTION_POINTER,
                                   &guidTransmit, sizeof(guidTransmit),
                                   &s_pfnTransmitFile, sizeof(s_pfnTransmitFile),
                                   &bytesReturned, nullptr, nullptr) != SOCKET_ERROR;

    closesocket(s);
    return okAccept && okAddrs && okXmit;
}

// VA: 0x004C02F0
bool CSockSystem::GetLocalAddress(in_addr* outAddr, char* outText, size_t outTextChars) noexcept {
#pragma warning(push)
#pragma warning(disable : 4996) // gethostbyname / inet_ntoa preserved for parity with VA: 0x004C02F0
    hostent* h1 = gethostbyname("localhost");
    if (!h1) {
        return false;
    }
    hostent* h2 = gethostbyname(h1->h_name);
    if (!h2 || !h2->h_addr_list || !h2->h_addr_list[0]) {
        return false;
    }
    in_addr addr{};
    std::memcpy(&addr, h2->h_addr_list[0], static_cast<size_t>(h2->h_length));
    if (outAddr) {
        *outAddr = addr;
    }
    if (!outText) {
        return true;
    }
    const char* txt = inet_ntoa(addr);
    return txt && strcpy_s(outText, outTextChars, txt) == 0;
#pragma warning(pop)
}

// VA: 0x004C0380
bool CSockSystem::GetPeerAddress(SOCKET sock, uint32_t* outAddrBe, char* outText, size_t outTextChars) noexcept {
    sockaddr_in sa{};
    int namelen = sizeof(sa);
    if (getpeername(sock, reinterpret_cast<sockaddr*>(&sa), &namelen) == SOCKET_ERROR) {
        return false;
    }
    if (outAddrBe) {
        *outAddrBe = sa.sin_addr.s_addr;
    }
    if (!outText) {
        return true;
    }
#pragma warning(push)
#pragma warning(disable : 4996)
    const char* txt = inet_ntoa(sa.sin_addr);
#pragma warning(pop)
    return txt && strcpy_s(outText, outTextChars, txt) == 0;
}

// VA: 0x004C0410
uint32_t CSockSystem::ResolveHostIPv4(const char* hostOrIp) noexcept {
    if (!hostOrIp) {
        return INADDR_NONE;
    }
#pragma warning(push)
#pragma warning(disable : 4996)
    const unsigned long direct = inet_addr(hostOrIp);
    if (direct != INADDR_NONE) {
        return static_cast<uint32_t>(direct);
    }
    hostent* h = gethostbyname(hostOrIp);
    if (!h || !h->h_addr_list || !h->h_addr_list[0]) {
        return INADDR_NONE;
    }
    uint32_t addr = 0;
    std::memcpy(&addr, h->h_addr_list[0], sizeof(addr));
    return addr;
#pragma warning(pop)
}
