// Native File: JMX_Library/NetEngine/ProactorIOCP.cpp
// RTTI Class: CProactorIOCP (0x00E1AE7C)
// VAs: 0x004C0A50..0x004C0FB0

#include "ProactorIOCP.h"
#include "BaseSocket.h"
#include "NetEngine.h"

// VA: 0x004C0AF0 / 0x004C0C20
CProactorIOCP::~CProactorIOCP() {
    Stop();
    if (m_hIOCP) {
        CloseHandle(m_hIOCP);
        m_hIOCP = nullptr;
    }
}

bool CProactorIOCP::InitializePort(uint32_t concurrencyHint) noexcept {
    CAutoLock guard(m_cs);
    m_concurrencyHint = concurrencyHint;
    if (m_hIOCP) {
        CloseHandle(m_hIOCP);
        m_hIOCP = nullptr;
    }
    m_hIOCP = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, concurrencyHint);
    return m_hIOCP != nullptr;
}

// VA: 0x004C0F60 / 0x004C0F40
bool CProactorIOCP::PostShutdownSentinels(int32_t count) noexcept {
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

// VA: 0x004C0E40
int32_t CProactorIOCP::Start(int32_t threadCount, int32_t /*param2*/) {
    CAutoLock guard(m_cs);
    if (!m_hIOCP) {
        InitializePort(m_concurrencyHint);
    }
    if (threadCount > 0) {
        InterlockedExchange(&m_activeWorkers, threadCount);
    }
    return m_hIOCP ? 1 : 0;
}

// VA: 0x004C0C80
int32_t CProactorIOCP::Stop() {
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

// VA: 0x004C0CB0
bool CProactorIOCP::AttachSocket(SOCKET sock, ULONG_PTR completionKey, CBaseSocket* /*baseSocket*/, int32_t /*param*/) {
    if (!m_hIOCP) {
        if (!InitializePort(m_concurrencyHint)) {
            return false;
        }
    }
    if (CreateIoCompletionPort(reinterpret_cast<HANDLE>(sock), m_hIOCP, completionKey, m_concurrencyHint) != nullptr) {
        return true;
    }
    return GetLastError() == ERROR_INVALID_PARAMETER; // Already associated
}

// VA: 0x004C0FB0
int32_t CProactorIOCP::DetachSocket(CBaseSocket* baseSocket, int32_t /*param*/) {
    CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
    if (engine) {
        engine->ReleaseSocketFromProactor(baseSocket);
    }
    return 1;
}

int32_t CProactorIOCP::ProcessCompletions(uint32_t timeoutMs) {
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
    auto* socket = reinterpret_cast<CBaseSocket*>(completionKey);
    auto* hdr    = reinterpret_cast<IoOverlappedHeader*>(rawOverlapped);
    if (hdr && hdr->opType == IoOpType::Disconnect) {
        DetachSocket(socket, 6);
        return 1;
    }
    CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
    if (!ok) {
        if (hdr && hdr->isStreamBuffer == 0 && engine) {
            engine->FreeMsg(static_cast<CMsg*>(hdr));
        }
        if (socket->GetAsyncMode() == 0) {
            DetachSocket(socket, 3);
            return 1;
        }
    }
    const int32_t rc = socket->OnIOComplete(bytesTransferred, hdr);
    if (rc != 0) {
        if (hdr && hdr->isStreamBuffer == 0 && engine) {
            engine->FreeMsg(static_cast<CMsg*>(hdr));
        }
        if ((rc & 0x8000) != 0) {
            DetachSocket(socket, static_cast<int32_t>((static_cast<uint16_t>(rc)) << 16));
        }
    }
    return 1;
}

// VA: 0x004C0D20
uint32_t CProactorIOCP::RunWorker(const volatile int32_t* stopFlag, int32_t /*param*/) {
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
        if (hdr && hdr->opType == IoOpType::Disconnect) {
            DetachSocket(socket, 6);
            continue;
        }
        if (!ok) {
            if (hdr && hdr->isStreamBuffer == 0 && engine) {
                engine->FreeMsg(static_cast<CMsg*>(hdr));
            }
            if (socket->GetAsyncMode() == 0) {
                DetachSocket(socket, 3);
                continue;
            }
        }
        const int32_t rc = socket->OnIOComplete(bytesTransferred, hdr);
        if (rc != 0) {
            if (hdr && hdr->isStreamBuffer == 0 && engine) {
                engine->FreeMsg(static_cast<CMsg*>(hdr));
            }
            if ((rc & 0x8000) != 0) {
                DetachSocket(socket, static_cast<int32_t>((static_cast<uint16_t>(rc)) << 16));
            }
        }
    }
    InterlockedDecrement(&m_activeWorkers);
    return 0;
}
