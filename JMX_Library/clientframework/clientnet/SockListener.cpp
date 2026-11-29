// Native File: JMX_Library/NetEngine/SockListener.cpp
// RTTI Class: CSockListener (0x00E1A9A8)
// VAs: 0x004B24D0..0x004B2C50

#include "SockListener.h"
#include "NetEngine.h"
#include "ServiceObject.h"
#include "SockStream.h"

// VA: 0x004B24D0
CSockListener::CSockListener() {
    m_acceptEvent = WSACreateEvent();
    m_backlog     = 0x7FFFFFFF;
    m_state       = 2;
}

// VA: 0x004B2560 / 0x004B2580
CSockListener::~CSockListener() {
    Close();
    if (m_acceptEvent) {
        WSACloseEvent(m_acceptEvent);
        m_acceptEvent = nullptr;
    }
}

// VA: 0x004B2680
int32_t CSockListener::Close() {
    CAutoLock guard(m_cs);
    if (m_socket != INVALID_SOCKET) {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }
    return 0;
}

// VA: 0x004B2610
bool CSockListener::Bind(const sockaddr* addr) {
    if (!addr || !CreateSocketHandle(0, SOCK_STREAM, true)) {
        return false;
    }
    const BOOL reuse = TRUE;
    setsockopt(m_socket, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
    if (bind(m_socket, addr, sizeof(sockaddr_in)) == SOCKET_ERROR) {
        return false;
    }
    m_backlog = 0x7FFFFFFF;
    return true;
}

// VA: 0x004B2730
bool CSockListener::Listen(CServiceObjectSock* proactor) {
    if (!proactor) {
        return false;
    }
    if (listen(m_socket, m_backlog) == SOCKET_ERROR) {
        return false;
    }
    if (!BindProactor(proactor, 0)) {
        return false;
    }
    CNetEngine* engine = CNetEngine::Global();
    if (engine && !engine->IsWin9xPlatform()) {
        CAutoLock guard(m_cs);
        uint32_t targetAccepts = engine->GetPreAcceptCount();
        if (targetAccepts < 10) {
            targetAccepts = 10;
        }
        for (uint32_t i = 0; i < targetAccepts; ++i) {
            if (!engine->PostAcceptForListener(this)) {
                return false;
            }
            ++m_pendingAccepts;
        }
    }
    return true;
}

// VA: 0x004B2C50
int32_t CSockListener::BindProactor(CServiceObjectSock* proactor, int32_t param) {
    if (!proactor) {
        return 0;
    }
    return proactor->AttachSocket(m_socket, reinterpret_cast<ULONG_PTR>(this), this, param) ? 1 : 0;
}

// VA: 0x004B2860
int32_t CSockListener::CompleteAccept(CSockStream* stream) {
    CNetEngine* engine = CNetEngine::Global();
    if (!stream || !engine) {
        return 0x800E;
    }
    if (!engine->CreateSessionForAcceptedStream(stream)) {
        return 0x800E;
    }
    return (stream->AcceptSyncOrComplete(m_socket) != 0) ? 0x800E : 0;
}

// VA: 0x004B2C00
bool CSockListener::ReturnAcceptStream(CSockStream* stream) {
    if (!stream) {
        return false;
    }
    CNetEngine* engine = CNetEngine::Global();
    if (!engine) {
        return false;
    }
    return engine->PostAcceptStreamReuse(this, stream);
}

// VA: 0x004B2990
int32_t CSockListener::OnIOComplete(uint32_t /*bytesTransferred*/, IoOverlappedHeader* overlapped) {
    CAutoLock   guard(m_cs);
    CNetEngine* engine = CNetEngine::Global();
    if (m_socket == INVALID_SOCKET || !engine) {
        return 0;
    }
    if (engine->IsWin9xPlatform()) {
        CSockStream* stream = engine->AcquireStreamSocket();
        if (stream && stream->AcceptAsync(m_socket)) {
            return CompleteAccept(stream);
        }
        if (stream) {
            engine->ReleaseStreamSocket(stream);
        }
        return 0x800E;
    }

    auto* stream = overlapped ? static_cast<CSockStream*>(overlapped->ownerSocket) : nullptr;
    engine->PostAcceptForListener(this);
    const int32_t rc = CompleteAccept(stream);
    if (rc == 0x800E && stream && !stream->RequestGracefulClose(6)) {
        engine->NotifySessionClosedByStream(stream);
    }
    return rc;
}
