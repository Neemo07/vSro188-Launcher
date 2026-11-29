// Native File: JMX_Library/NetEngine/PeerProcessIOCP.cpp
// RTTI Class: CPeerProcessIOCP (0x00E1B198)
// VAs: 0x004C6A70..0x004C6DE0

#include "PeerProcessIOCP.h"
#include "BaseSocket.h"
#include "NetEngine.h"

// VA: 0x004C6AF0 / 0x004C6B10
CPeerProcessIOCP::~CPeerProcessIOCP() {
    Stop();
    if (m_hIOCP) {
        CloseHandle(m_hIOCP);
        m_hIOCP = nullptr;
    }
}

bool CPeerProcessIOCP::InitializePort(uint32_t concurrencyHint) noexcept {
    CAutoLock guard(m_cs);
    m_workerCount = concurrencyHint;
    if (m_hIOCP) {
        CloseHandle(m_hIOCP);
        m_hIOCP = nullptr;
    }
    m_hIOCP = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, concurrencyHint);
    return m_hIOCP != nullptr;
}

// VA: 0x004C6DC0 / 0x004C6DE0
bool CPeerProcessIOCP::PostShutdownSentinels(int32_t count) noexcept {
    if (!m_hIOCP) {
        return true;
    }
    for (int32_t i = 0; i < count; ++i) {
        if (!PostQueuedCompletionStatus(m_hIOCP, 0x44u, 0, nullptr)) {
            return false;
        }
    }
    return true;
}

// VA: 0x004C6CA0
int32_t CPeerProcessIOCP::Start(int32_t threadCount, int32_t /*param2*/) {
    CAutoLock guard(m_cs);
    if (!m_hIOCP) {
        InitializePort(m_workerCount);
    }
    if (threadCount > 0) {
        InterlockedExchange(&m_activeWorkers, threadCount);
    }
    return m_hIOCP ? 1 : 0;
}

// VA: 0x004C6B90
int32_t CPeerProcessIOCP::Stop() {
    CAutoLock     guard(m_cs);
    const int32_t workers = static_cast<int32_t>(InterlockedCompareExchange(&m_activeWorkers, 0, 0));
    if (workers > 0) {
        PostShutdownSentinels(workers);
    }
    if (m_hIOCP) {
        CloseHandle(m_hIOCP);
        m_hIOCP = nullptr;
    }
    return 1;
}

// VA: 0x004C6D70
bool CPeerProcessIOCP::AttachSocket(SOCKET sock, ULONG_PTR completionKey, CBaseSocket* /*baseSocket*/, int32_t /*param*/) {
    if (!m_hIOCP && !InitializePort(m_workerCount)) {
        return false;
    }
    return CreateIoCompletionPort(reinterpret_cast<HANDLE>(sock), m_hIOCP, completionKey, m_workerCount) != nullptr ||
           GetLastError() == ERROR_INVALID_PARAMETER;
}

int32_t CPeerProcessIOCP::ProcessCompletions(uint32_t timeoutMs) {
    if (!m_hIOCP) {
        return 0;
    }
    DWORD        bytesTransferred = 0;
    ULONG_PTR    completionKey    = 0;
    LPOVERLAPPED rawOverlapped    = nullptr;
    const BOOL   ok               = GetQueuedCompletionStatus(m_hIOCP, &bytesTransferred, &completionKey, &rawOverlapped, timeoutMs);
    if (completionKey == 0) {
        return 0;
    }
    auto*       socket = reinterpret_cast<CBaseSocket*>(completionKey);
    auto*       hdr    = reinterpret_cast<IoOverlappedHeader*>(rawOverlapped);
    CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
    if (!ok && hdr && hdr->isStreamBuffer == 0 && engine) {
        engine->FreeMsg(static_cast<CMsg*>(hdr));
    }
    if (socket->OnIOComplete(bytesTransferred, hdr) != 0 && hdr && hdr->isStreamBuffer == 0 && engine) {
        engine->FreeMsg(static_cast<CMsg*>(hdr));
    }
    return 1;
}

// VA: 0x004C6BC0
uint32_t CPeerProcessIOCP::RunWorker(const volatile int32_t* stopFlag, int32_t /*param*/) {
    if (stopFlag && *stopFlag) {
        return 0;
    }
    InterlockedIncrement(&m_activeWorkers);
    while (!stopFlag || !*stopFlag) {
        if (!m_hIOCP) {
            break;
        }
        DWORD        bytesTransferred = 0;
        ULONG_PTR    completionKey    = 0;
        LPOVERLAPPED rawOverlapped    = nullptr;
        const BOOL   ok               = GetQueuedCompletionStatus(m_hIOCP, &bytesTransferred, &completionKey, &rawOverlapped, INFINITE);
        if (completionKey == 0) {
            break;
        }
        auto*       socket = reinterpret_cast<CBaseSocket*>(completionKey);
        auto*       hdr    = reinterpret_cast<IoOverlappedHeader*>(rawOverlapped);
        CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
        if (!ok && hdr && hdr->isStreamBuffer == 0 && engine) {
            engine->FreeMsg(static_cast<CMsg*>(hdr));
        }
        if (socket->OnIOComplete(bytesTransferred, hdr) != 0 && hdr && hdr->isStreamBuffer == 0 && engine) {
            engine->FreeMsg(static_cast<CMsg*>(hdr));
        }
    }
    InterlockedDecrement(&m_activeWorkers);
    return 0;
}
