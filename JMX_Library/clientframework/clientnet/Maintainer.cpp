// Native File: JMX_Library/NetEngine/Maintainer.cpp
// RTTI Classes: CMaintainer (0x00E1AEEC), CScheduledCallbacker<CMaintainer, unsigned long> (0x00E1AF08)
// VAs: 0x004C2150..0x004C26A0

#include "Maintainer.h"
#include "NetEngine.h"

// VA: 0x004C21F0 / 0x004C2210
CMaintainer::~CMaintainer() {
    Stop();
    if (m_stopEvent) {
        CloseHandle(m_stopEvent);
        m_stopEvent = nullptr;
    }
}

bool CMaintainer::StartWithConfig(CNetEngine* engine, const MaintainerConfig& cfg) {
    m_pNetEngine = engine;
    m_config     = cfg;
    m_scheduler.Clear();
    if (!m_stopEvent) {
        m_stopEvent = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    }
    if ((cfg.flags & 1u) != 0 && cfg.sessionIdleIntervalMs > 0) {
        m_scheduler.Schedule(cfg.sessionIdleIntervalMs, this, &CMaintainer::OnCheckSessionTimeouts);
    }
    if ((cfg.flags & 4u) != 0 && cfg.keepAliveIntervalMs > 0) {
        m_scheduler.Schedule(cfg.keepAliveIntervalMs, this, &CMaintainer::OnKeepAliveTick);
    }
    return true;
}

// VA: 0x004C2290
int32_t CMaintainer::Start(int32_t param1, int32_t param2) {
    m_pNetEngine = reinterpret_cast<CNetEngine*>(static_cast<uintptr_t>(static_cast<uint32_t>(param1)));
    m_serviceId  = param2;
    if (!m_stopEvent) {
        m_stopEvent = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    }
    return m_stopEvent ? 1 : 0;
}

// VA: 0x004C23A0
void CMaintainer::OnCheckSessionTimeouts() {
    CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
    if (engine) {
        engine->DisconnectIdleSessions();
    }
}

// VA: 0x004C23D0
void CMaintainer::OnKeepAliveTick() {
    CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
    if (engine) {
        engine->OnKeepAlivePulse();
    }
}

// VA: 0x004C2320
uint32_t CMaintainer::RunWorker(const volatile int32_t* stopFlag, int32_t /*param*/) {
    if (stopFlag && *stopFlag) {
        return 0;
    }
    InterlockedIncrement(&m_activeWorkers);
    while (!stopFlag || !*stopFlag) {
        const DWORD startTick = GetTickCount();
        if (m_stopEvent && WaitForSingleObject(m_stopEvent, m_pollIntervalMs) != WAIT_TIMEOUT) {
            break;
        }
        const DWORD endTick = GetTickCount();
        m_scheduler.Tick(endTick - startTick);
    }
    InterlockedDecrement(&m_activeWorkers);
    return 0;
}

// VA: 0x004C23E0
int32_t CMaintainer::Stop() {
    CAutoLock guard(m_cs);
    if (m_stopEvent) {
        SetEvent(m_stopEvent);
    }
    return 1;
}
