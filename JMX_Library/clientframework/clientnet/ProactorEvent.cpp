// Native File: JMX_Library/NetEngine/ProactorEvent.cpp
// RTTI Class: CProactorEvent (0x00E1AEB8)
// VAs: 0x004C1100..0x004C1A30

#include "ProactorEvent.h"
#include "NetEngine.h"
#include "SockStream.h"

// VA: 0x004C1140
CProactorEvent::CProactorEvent() {
    m_events[0]  = WSACreateEvent(); // stop signal
    m_events[1]  = WSACreateEvent(); // table updated signal
    m_eventCount = 2;
}

// VA: 0x004C1200
CProactorEvent::~CProactorEvent() {
    Stop();
    for (size_t i = 0; i < 2; ++i) {
        if (m_events[i]) {
            WSACloseEvent(m_events[i]);
            m_events[i] = nullptr;
        }
    }
}

// VA: 0x004C1480
void CProactorEvent::CompactEventHandles() noexcept {
    uint32_t cnt = 0;
    for (size_t i = 0; i < kMaxEventSlots; ++i) {
        if (m_events[i]) {
            ++cnt;
        }
    }
    m_eventCount = cnt;
    if (m_events[1]) {
        WSASetEvent(m_events[1]);
    }
}

// VA: 0x004C1640
IoOverlappedBuffer* CProactorEvent::ResolveEventOverlapped(size_t eventIndex) noexcept {
    CAutoLock guard(m_cs);
    if (eventIndex >= kMaxEventSlots) {
        return nullptr;
    }
    return m_overlappeds[eventIndex];
}

// VA: 0x004C14F0
bool CProactorEvent::AttachSocket(SOCKET /*sock*/, ULONG_PTR /*completionKey*/, CBaseSocket* baseSocket, int32_t /*param*/) {
    auto* stream = dynamic_cast<CSockStream*>(baseSocket);
    if (!stream) {
        return false;
    }
    CAutoLock guard(m_cs);
    size_t    slot = 2;
    while (slot + 1 < kMaxEventSlots && m_overlappeds[slot] != nullptr) {
        slot += 2;
    }
    if (slot + 1 >= kMaxEventSlots) {
        return false;
    }
    m_overlappeds[slot]     = stream->GetRecvBuffer();
    m_overlappeds[slot + 1] = stream->GetSendBuffer();
    m_events[slot]          = stream->GetRecvBuffer()->overlapped.hEvent;
    m_events[slot + 1]      = stream->GetSendBuffer()->overlapped.hEvent;
    CompactEventHandles();
    return true;
}

// VA: 0x004C1710
int32_t CProactorEvent::DetachSocket(CBaseSocket* baseSocket, int32_t eventIdx) {
    CAutoLock guard(m_cs);
    const size_t baseSlot = static_cast<size_t>(eventIdx) & ~size_t{1};
    if (baseSlot >= 2 && baseSlot + 1 < kMaxEventSlots) {
        m_overlappeds[baseSlot]     = nullptr;
        m_overlappeds[baseSlot + 1] = nullptr;
        m_events[baseSlot]          = nullptr;
        m_events[baseSlot + 1]      = nullptr;
        CompactEventHandles();
    }
    if (auto* stream = dynamic_cast<CSockStream*>(baseSocket)) {
        CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
        if (engine) {
            engine->DestroySession(stream->GetSessionID(), 3);
        }
    }
    return 1;
}

// VA: 0x004C1940
int32_t CProactorEvent::Stop() {
    if (m_events[0]) {
        WSASetEvent(m_events[0]);
    }
    return 1;
}

int32_t CProactorEvent::ProcessCompletions(uint32_t timeoutMs) {
    CAutoLock guard(m_cs);
    const DWORD cnt = m_eventCount;
    if (cnt == 0) {
        return 0;
    }
    const DWORD idx = WSAWaitForMultipleEvents(cnt, m_events.data(), FALSE, timeoutMs, FALSE);
    if (idx == WSA_WAIT_FAILED || idx == WSA_WAIT_EVENT_0) {
        return 0;
    }
    if (idx == WSA_WAIT_TIMEOUT) {
        return 1;
    }
    if (idx == WSA_WAIT_EVENT_0 + 1) {
        WSAResetEvent(m_events[1]);
        return 1;
    }
    const size_t slot = static_cast<size_t>(idx - WSA_WAIT_EVENT_0);
    WSAResetEvent(m_events[slot]);
    IoOverlappedBuffer* ov = ResolveEventOverlapped(slot);
    if (!ov || !ov->ownerSocket) {
        return 1;
    }
    auto* sock        = static_cast<CBaseSocket*>(ov->ownerSocket);
    DWORD transferred = 0;
    DWORD flags       = 0;
    if (WSAGetOverlappedResult(sock->GetSocket(), &ov->overlapped, &transferred, FALSE, &flags)) {
        if (transferred > 0) {
            const int32_t rc = sock->OnIOComplete(transferred, ov);
            if (rc != 0 && (rc & 0x8000) != 0) {
                DetachSocket(sock, static_cast<int32_t>(slot));
            }
            return 1;
        }
        DetachSocket(sock, static_cast<int32_t>(slot));
    } else if (WSAGetLastError() != WSA_IO_INCOMPLETE) {
        DetachSocket(sock, static_cast<int32_t>(slot));
    }
    return 1;
}

// VA: 0x004C17F0
uint32_t CProactorEvent::RunWorker(const volatile int32_t* stopFlag, int32_t /*param*/) {
    if (stopFlag && *stopFlag) {
        return 0;
    }
    InterlockedIncrement(&m_activeWorkers);
    while (!stopFlag || !*stopFlag) {
        if (m_eventCount == 0) {
            break;
        }
        const DWORD idx = WSAWaitForMultipleEvents(m_eventCount, m_events.data(), FALSE, INFINITE, FALSE);
        if (idx == WSA_WAIT_FAILED || idx == WSA_WAIT_EVENT_0) {
            break;
        }
        if (idx == WSA_WAIT_TIMEOUT) {
            continue;
        }
        if (idx == WSA_WAIT_EVENT_0 + 1) {
            WSAResetEvent(m_events[1]);
            continue;
        }
        const size_t slot = static_cast<size_t>(idx - WSA_WAIT_EVENT_0);
        WSAResetEvent(m_events[slot]);
        IoOverlappedBuffer* ov = ResolveEventOverlapped(slot);
        if (!ov || !ov->ownerSocket) {
            continue;
        }
        auto* sock        = static_cast<CBaseSocket*>(ov->ownerSocket);
        DWORD transferred = 0;
        DWORD flags       = 0;
        if (WSAGetOverlappedResult(sock->GetSocket(), &ov->overlapped, &transferred, FALSE, &flags)) {
            if (transferred > 0) {
                const int32_t rc = sock->OnIOComplete(transferred, ov);
                if (rc == 0 || (rc & 0x8000) == 0) {
                    continue;
                }
            }
            DetachSocket(sock, static_cast<int32_t>(slot));
        } else if (WSAGetLastError() != WSA_IO_INCOMPLETE) {
            DetachSocket(sock, static_cast<int32_t>(slot));
        }
    }
    InterlockedDecrement(&m_activeWorkers);
    return 0;
}
