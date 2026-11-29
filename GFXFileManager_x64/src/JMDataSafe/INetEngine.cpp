#include "GFXFileManager/JMDataSafe/INetEngine.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

INetEngine::INetEngine() = default;

INetEngine::~INetEngine() {
    Shutdown();
}

bool INetEngine::Initialize() {
#ifdef _WIN32
    WSADATA wsaData{};
    const int rc = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (rc != 0) {
        m_lastError = static_cast<uint32_t>(rc);
        return false;
    }
#endif
    return true;
}

void INetEngine::Shutdown() {
    Disconnect();
#ifdef _WIN32
    WSACleanup();
#endif
}

bool INetEngine::Connect(const char* host, uint16_t port) {
    Disconnect();
    if (!host || port == 0) return false;

#ifdef _WIN32
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    char portStr[16]{};
    std::snprintf(portStr, sizeof(portStr), "%u", static_cast<unsigned int>(port));

    addrinfo* result = nullptr;
    if (getaddrinfo(host, portStr, &hints, &result) != 0 || !result) {
        m_lastError = static_cast<uint32_t>(WSAGetLastError());
        return false;
    }

    SOCKET s = socket(result->ai_family, result->ai_socktype, result->ai_protocol);
    if (s == INVALID_SOCKET) {
        m_lastError = static_cast<uint32_t>(WSAGetLastError());
        freeaddrinfo(result);
        return false;
    }

    if (connect(s, result->ai_addr, static_cast<int>(result->ai_addrlen)) == SOCKET_ERROR) {
        m_lastError = static_cast<uint32_t>(WSAGetLastError());
        closesocket(s);
        freeaddrinfo(result);
        return false;
    }

    freeaddrinfo(result);
    m_socket = static_cast<uintptr_t>(s);
    m_connected.store(true);
    OnConnected();
    return true;
#else
    (void)host;
    (void)port;
    return false;
#endif
}

void INetEngine::Disconnect() {
    m_worker.StopThread();
#ifdef _WIN32
    if (m_socket != static_cast<uintptr_t>(INVALID_SOCKET)) {
        closesocket(static_cast<SOCKET>(m_socket));
        m_socket = static_cast<uintptr_t>(INVALID_SOCKET);
    }
#endif
    if (m_connected.exchange(false)) {
        OnDisconnected();
    }
}

bool INetEngine::IsConnected() const noexcept {
    return m_connected.load();
}

int32_t INetEngine::Send(const void* data, size_t size) {
#ifdef _WIN32
    if (!m_connected.load() || !data || size == 0) return -1;
    const int sent = send(static_cast<SOCKET>(m_socket), static_cast<const char*>(data), static_cast<int>(size), 0);
    if (sent == SOCKET_ERROR) {
        m_lastError = static_cast<uint32_t>(WSAGetLastError());
        return -1;
    }
    return static_cast<int32_t>(sent);
#else
    (void)data;
    (void)size;
    return -1;
#endif
}

int32_t INetEngine::Receive(void* buffer, size_t maxSize) {
#ifdef _WIN32
    if (!m_connected.load() || !buffer || maxSize == 0) return -1;
    const int recvd = recv(static_cast<SOCKET>(m_socket), static_cast<char*>(buffer), static_cast<int>(maxSize), 0);
    if (recvd == SOCKET_ERROR) {
        m_lastError = static_cast<uint32_t>(WSAGetLastError());
        return -1;
    }
    return static_cast<int32_t>(recvd);
#else
    (void)buffer;
    (void)maxSize;
    return -1;
#endif
}

void INetEngine::OnThreadRun() {}
void INetEngine::OnConnected() {}
void INetEngine::OnDisconnected() {}

uint32_t INetEngine::GetLastErrorCode() const noexcept {
    return m_lastError;
}
