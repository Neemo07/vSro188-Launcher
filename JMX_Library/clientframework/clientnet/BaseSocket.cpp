// Native File: JMX_Library/NetEngine/BaseSocket.cpp
// RTTI Classes: CEventHandler (0x00E1A928), CBaseSocket (0x00E1A968)
// VAs: 0x004AF890, 0x004AF8B0, 0x004AFD20, 0x004AFDE0, 0x004AFE60, 0x004AFE80, 0x004AFEF0, 0x004AFF10

#include "BaseSocket.h"

// VA: 0x004AFE60 / 0x004AFE80
CBaseSocket::~CBaseSocket() {
    if (m_socket != INVALID_SOCKET) {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }
}

// VA: 0x004AFEF0
int32_t CBaseSocket::Close() {
    if (m_socket != INVALID_SOCKET) {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }
    return 0;
}

// VA: 0x004AFF10
bool CBaseSocket::CreateSocketHandle(int32_t directionFlag, int32_t protocolType, bool overlappedFlag) noexcept {
    CAutoLock guard(m_cs);
    if (m_socket != INVALID_SOCKET) {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }
    const DWORD flags = overlappedFlag ? WSA_FLAG_OVERLAPPED : 0u;
    const int   proto = (protocolType == SOCK_DGRAM) ? IPPROTO_UDP : IPPROTO_TCP;
    m_socket = WSASocketW(AF_INET, protocolType, proto, nullptr, 0, flags);
    if (m_socket == INVALID_SOCKET) {
        return false;
    }
    m_direction = directionFlag;
    m_state     = 1;
    return true;
}
