// Native File: JMX_Library/NetEngine/UdpPing.cpp
// RTTI Classes: CUdpPingBase (0x00E1A370), CUdpPingServer (0x00E1A378), CUdpPingClient (0x00E1A380)
// VAs: 0x004AAC40..0x004AB380

#include "UdpPing.h"

#include <ws2tcpip.h>

// VA: 0x004AACB0 / 0x004AAD00
bool CUdpPingBase::BuildSockAddr(const std::string& host, uint16_t port, sockaddr_in& outAddr) noexcept {
    outAddr            = {};
    outAddr.sin_family = AF_INET;
    outAddr.sin_port   = htons(port);
    if (host.empty()) {
        outAddr.sin_addr.s_addr = INADDR_ANY;
        return true;
    }
    in_addr addr{};
    if (inet_pton(AF_INET, host.c_str(), &addr) == 1) {
        outAddr.sin_addr = addr;
        return true;
    }
    addrinfo hints{};
    hints.ai_family = AF_INET;
    addrinfo* res   = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) == 0 && res) {
        outAddr.sin_addr = reinterpret_cast<const sockaddr_in*>(res->ai_addr)->sin_addr;
        freeaddrinfo(res);
        return true;
    }
    return false;
}

// VA: 0x004AAE40 / 0x004AAE60
CUdpPingServer::~CUdpPingServer() {
    Stop();
    if (m_wsaActive) {
        WSACleanup();
        m_wsaActive = false;
    }
}

// VA: 0x004AAFB0
void CUdpPingServer::Resume() noexcept {
    if (m_hThread && InterlockedCompareExchange(&m_suspended, 0, 0) != 0) {
        DWORD prev = ResumeThread(m_hThread);
        while (prev > 1 && prev != static_cast<DWORD>(-1)) {
            prev = ResumeThread(m_hThread);
        }
        InterlockedExchange(&m_suspended, 0);
    }
}

// VA: 0x004AAF60
void CUdpPingServer::Stop() noexcept {
    if (m_hThread) {
        Resume();
        if (m_socket != INVALID_SOCKET) {
            closesocket(m_socket);
            m_socket = INVALID_SOCKET;
        }
        WaitForSingleObject(m_hThread, INFINITE);
        CloseHandle(m_hThread);
        m_hThread = nullptr;
    } else if (m_socket != INVALID_SOCKET) {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }
}

bool CUdpPingServer::Start(uint16_t port) {
    Stop();
    if (!m_wsaActive) {
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            return false;
        }
        m_wsaActive = true;
    }
    m_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_socket == INVALID_SOCKET) {
        return false;
    }
    sockaddr_in bindAddr{};
    BuildSockAddr("", port, bindAddr);
    if (bind(m_socket, reinterpret_cast<const sockaddr*>(&bindAddr), sizeof(bindAddr)) == SOCKET_ERROR) {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
        return false;
    }
    DWORD tid = 0;
    m_hThread = CreateThread(nullptr, 0, &CUdpPingServer::ServerThreadProc, this, 0, &tid);
    return m_hThread != nullptr;
}

DWORD WINAPI CUdpPingServer::ServerThreadProc(LPVOID param) {
    auto* self = static_cast<CUdpPingServer*>(param);
    while (self && self->m_socket != INVALID_SOCKET) {
        UdpPingPacket pkt{};
        sockaddr_in   from{};
        int           fromLen = sizeof(from);
        const int     n       = recvfrom(
            self->m_socket,
            reinterpret_cast<char*>(&pkt),
            sizeof(pkt),
            0,
            reinterpret_cast<sockaddr*>(&from),
            &fromLen);
        if (n <= 0) {
            break;
        }
        pkt.serverTick = GetTickCount();
        sendto(
            self->m_socket,
            reinterpret_cast<const char*>(&pkt),
            sizeof(pkt),
            0,
            reinterpret_cast<const sockaddr*>(&from),
            fromLen);
    }
    return 0;
}

// VA: 0x004AB260 / 0x004AB2D0
CUdpPingClient::~CUdpPingClient() {
    Stop();
    if (m_wsaActive) {
        WSACleanup();
        m_wsaActive = false;
    }
}

// VA: 0x004AB380
void CUdpPingClient::Stop() noexcept {
    if (m_socket != INVALID_SOCKET) {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }
    if (m_hThread) {
        WaitForSingleObject(m_hThread, INFINITE);
        CloseHandle(m_hThread);
        m_hThread = nullptr;
    }
    m_history.clear();
}

bool CUdpPingClient::Start() {
    Stop();
    if (!m_wsaActive) {
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            return false;
        }
        m_wsaActive = true;
    }
    m_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_socket == INVALID_SOCKET) {
        return false;
    }
    DWORD tid = 0;
    m_hThread = CreateThread(nullptr, 0, &CUdpPingClient::ClientThreadProc, this, 0, &tid);
    return m_hThread != nullptr;
}

bool CUdpPingClient::Ping(const std::string& host, uint16_t port, uint16_t seq) {
    if (m_socket == INVALID_SOCKET) {
        return false;
    }
    sockaddr_in target{};
    if (!BuildSockAddr(host, port, target)) {
        return false;
    }
    UdpPingPacket pkt{};
    pkt.seq        = seq;
    pkt.clientTick = GetTickCount();
    return sendto(
               m_socket,
               reinterpret_cast<const char*>(&pkt),
               sizeof(pkt),
               0,
               reinterpret_cast<const sockaddr*>(&target),
               sizeof(target)) == sizeof(pkt);
}

DWORD WINAPI CUdpPingClient::ClientThreadProc(LPVOID param) {
    auto* self = static_cast<CUdpPingClient*>(param);
    while (self && self->m_socket != INVALID_SOCKET) {
        UdpPingPacket pkt{};
        sockaddr_in   from{};
        int           fromLen = sizeof(from);
        const int     n       = recvfrom(
            self->m_socket,
            reinterpret_cast<char*>(&pkt),
            sizeof(pkt),
            0,
            reinterpret_cast<sockaddr*>(&from),
            &fromLen);
        if (n <= 0) {
            break;
        }
        self->m_history.push_back(pkt);
    }
    return 0;
}
