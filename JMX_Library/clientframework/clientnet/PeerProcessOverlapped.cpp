// Native File: JMX_Library/NetEngine/PeerProcessOverlapped.cpp
// RTTI Class: CPeerProcessOverlapped (0x00E1B170)
// VAs: 0x004C6250..0x004C6980

#include "PeerProcessOverlapped.h"
#include "NetEngine.h"
#include "SockDatagram.h"

CPeerProcessOverlapped::CPeerProcessOverlapped() {
    m_events[0]  = WSACreateEvent();
    m_events[1]  = WSACreateEvent();
    m_eventCount = 2;
}

// VA: 0x004C63A0 / 0x004C63C0
CPeerProcessOverlapped::~CPeerProcessOverlapped() {
    Stop();
    if (m_sendQueue) {
        delete m_sendQueue;
        m_sendQueue = nullptr;
    }
    for (size_t i = 0; i < 2; ++i) {
        if (m_events[i]) {
            WSACloseEvent(m_events[i]);
            m_events[i] = nullptr;
        }
    }
}

// VA: 0x004C6490
int32_t CPeerProcessOverlapped::BindEngine(CNetEngine* engine, int32_t serviceId) noexcept {
    m_pNetEngine = engine;
    m_serviceId  = serviceId;
    if (m_sendQueue) {
        delete m_sendQueue;
        m_sendQueue = nullptr;
    }
    m_sendQueue = new CQueMT9x<CMsg*>();
    m_sendQueue->Activate();
    return 1;
}

// VA: 0x004C6980
void CPeerProcessOverlapped::RefreshEventCount() noexcept {
    uint32_t cnt = 0;
    for (size_t i = 0; i < kMaxEventSlots; ++i) {
        if (m_events[i]) {
            ++cnt;
        }
    }
    m_eventCount = cnt;
    if (m_events[1]) {
        SetEvent(m_events[1]);
    }
}

// VA: 0x004C68B0
IoOverlappedBuffer* CPeerProcessOverlapped::GetEventOverlapped(size_t index) noexcept {
    CAutoLock guard(m_cs);
    if (index >= kMaxEventSlots) {
        return nullptr;
    }
    return m_overlappeds[index];
}

// VA: 0x004C67E0
bool CPeerProcessOverlapped::AttachSocket(SOCKET /*sock*/, ULONG_PTR /*completionKey*/, CBaseSocket* baseSocket, int32_t /*param*/) {
    auto* dgram = dynamic_cast<CSockDatagram*>(baseSocket);
    if (!dgram) {
        return false;
    }
    CAutoLock guard(m_cs);
    IoOverlappedBuffer* recvOv = dgram->GetOverlappedIfMatch(1);
    if (recvOv) {
        m_events[2]      = recvOv->overlapped.hEvent;
        m_overlappeds[2] = recvOv;
    }
    m_primaryDgram = dgram;
    RefreshEventCount();
    return true;
}

// VA: 0x004C6760
int32_t CPeerProcessOverlapped::Stop() {
    if (m_sendQueue) {
        m_sendQueue->Shutdown(1);
    }
    if (m_events[0]) {
        WSASetEvent(m_events[0]);
    }
    CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
    if (m_sendQueue && engine) {
        CMsg* queued = nullptr;
        while (m_sendQueue->Pop(&queued, 1, 1) == 1 && queued) {
            engine->FreeMsg(queued);
            queued = nullptr;
        }
    }
    return 1;
}

int32_t CPeerProcessOverlapped::ProcessCompletions(uint32_t timeoutMs) {
    if (m_eventCount == 0) {
        return 0;
    }
    const DWORD idx = WSAWaitForMultipleEvents(m_eventCount, m_events.data(), FALSE, timeoutMs, FALSE);
    if (idx == WSA_WAIT_FAILED || idx == WSA_WAIT_EVENT_0) {
        return 0;
    }
    if (idx == WSA_WAIT_EVENT_0 + 1) {
        WSAResetEvent(m_events[1]);
    } else if (idx != WSA_WAIT_TIMEOUT) {
        const size_t slot = static_cast<size_t>(idx - WSA_WAIT_EVENT_0);
        WSAResetEvent(m_events[slot]);
        IoOverlappedBuffer* ov = GetEventOverlapped(slot);
        if (ov && ov->ownerSocket) {
            auto* sock        = static_cast<CBaseSocket*>(ov->ownerSocket);
            DWORD transferred = 0;
            DWORD flags       = 0;
            if (WSAGetOverlappedResult(sock->GetSocket(), &ov->overlapped, &transferred, FALSE, &flags)) {
                const int32_t rc = sock->OnIOComplete(transferred, ov);
                if (rc != 0 && (rc & 0x8000) != 0) {
                    DetachSocket(sock, static_cast<int32_t>(slot));
                }
            } else if (WSAGetLastError() != WSA_IO_INCOMPLETE) {
                DetachSocket(sock, static_cast<int32_t>(slot));
            }
        }
    }

    CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
    if (m_sendQueue && m_primaryDgram) {
        CMsg* msg = nullptr;
        while (m_sendQueue->Pop(&msg, 1, 0) == 1 && msg) {
            msg->overlapped.hEvent = reinterpret_cast<HANDLE>(m_primaryDgram);
            msg->wsaBuf.buf        = reinterpret_cast<CHAR*>(msg->Data());
            msg->wsaBuf.len        = msg->WritePos();
            DWORD sent             = 0;
            if (WSASendTo(
                    m_primaryDgram->GetSocket(),
                    &msg->wsaBuf,
                    msg->wsaBufCount,
                    &sent,
                    0,
                    reinterpret_cast<const sockaddr*>(&msg->m_datagramPeerAddr),
                    sizeof(sockaddr_in),
                    &msg->overlapped,
                    nullptr) == SOCKET_ERROR) {
                if (WSAGetLastError() != WSA_IO_PENDING && engine) {
                    engine->FreeMsg(msg);
                }
            }
            msg = nullptr;
        }
    }
    return 1;
}

// VA: 0x004C6560
uint32_t CPeerProcessOverlapped::RunWorker(const volatile int32_t* stopFlag, int32_t /*param*/) {
    SleepEx(1, TRUE);
    while (!stopFlag || !*stopFlag) {
        if (m_eventCount == 0 || ProcessCompletions(1) == 0) {
            break;
        }
        SleepEx(1, TRUE);
    }
    return 0;
}
