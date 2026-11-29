// Native File: JMX_Library/NetEngine/thread/threadmanager.cpp
// VAs: 0x004C4980, 0x004C4A30, 0x004C4AA0, 0x004C4B20, 0x004C4B40, 0x004C4C30, 0x004C4CC0, 0x004C4F10

#include "threadmanager.h"

#include <cstdlib>

// VA: 0x004C4980
CThreadManager::CThreadManager() {
    if (IsNtPlatform()) {
        HMODULE k32 = GetModuleHandleA("kernel32.dll");
        if (k32) {
            m_pfnSetThreadIdealProcessor = reinterpret_cast<FnSetThreadIdealProcessor>(
                GetProcAddress(k32, "SetThreadIdealProcessor"));
        }
    }
}

// VA: 0x004C4AA0
CThreadManager::~CThreadManager() {
    StopAll();
}

// VA: 0x004C4C30
bool CThreadManager::IsNtPlatform() noexcept {
    OSVERSIONINFOEXA osv{};
    osv.dwOSVersionInfoSize = sizeof(OSVERSIONINFOEXA);
#pragma warning(push)
#pragma warning(disable : 4996) // GetVersionExA preserved per VA: 0x004C4C6C
    if (GetVersionExA(reinterpret_cast<LPOSVERSIONINFOA>(&osv))) {
        return osv.dwPlatformId == VER_PLATFORM_WIN32_NT;
    }
    osv.dwOSVersionInfoSize = sizeof(OSVERSIONINFOA);
    if (GetVersionExA(reinterpret_cast<LPOSVERSIONINFOA>(&osv))) {
        return osv.dwPlatformId == VER_PLATFORM_WIN32_NT;
    }
#pragma warning(pop)
    return true;
}

// VA: 0x004C4B20
uint32_t CThreadManager::NextControlId() noexcept {
    if (++m_nextId == static_cast<uint32_t>(-1)) {
        m_nextId = 1;
    }
    return m_nextId;
}

// VA: 0x004C4B40
void CThreadManager::StopAll() {
    CAutoLock guard(m_cs);
    for (auto& [id, ctrl] : m_threads) {
        if (ctrl) {
            ctrl->StopAndJoin();
        }
    }
    m_threads.clear();
}

// VA: 0x004C4F10
CThreadControl* CThreadManager::SpawnOne(uint32_t* outThreadId, CThreadRunnable* runnable, int32_t startSuspended) {
    if (!runnable) {
        return nullptr;
    }
    const uint32_t id   = NextControlId();
    auto           ctrl = std::make_unique<CThreadControl>();
    if (!ctrl->StartManaged(runnable, this, id, 0, THREAD_PRIORITY_NORMAL, nullptr, 1)) {
        return nullptr;
    }
    if (outThreadId) {
        *outThreadId = ctrl->ThreadId();
    }
    CThreadControl* raw = ctrl.get();
    m_threads.emplace(id, std::move(ctrl));
    if (startSuspended == 4) {
        raw->Suspend();
    } else {
        raw->Resume();
    }
    return raw;
}

// VA: 0x004C4CC0
int32_t CThreadManager::SpawnThreads(const ThreadAffinityPolicy* affinity, int32_t count,
                                     uint32_t* outThreadIds, CThreadRunnable* runnable, int32_t startSuspended) {
    CAutoLock guard(m_cs);
    ThreadAffinityPolicy localPolicy{};
    const ThreadAffinityPolicy* activePolicy = nullptr;
    int32_t curCpu = -1;

    if (affinity && IsNtPlatform()) {
        localPolicy = *affinity;
        SYSTEM_INFO sys{};
        GetSystemInfo(&sys);
        const int32_t maxIndex = static_cast<int32_t>(sys.dwNumberOfProcessors) - 1;
        if (localPolicy.minCpu < 0) {
            localPolicy.minCpu = 0;
        } else if (localPolicy.minCpu > maxIndex) {
            localPolicy.minCpu = maxIndex;
        }
        if (localPolicy.maxCpu < 0) {
            localPolicy.maxCpu = 0;
        } else if (localPolicy.maxCpu > maxIndex) {
            localPolicy.maxCpu = maxIndex;
        }
        curCpu       = localPolicy.minCpu;
        activePolicy = &localPolicy;
    }

    for (int32_t i = 0; i < count; ++i) {
        uint32_t* tidSlot = outThreadIds ? (outThreadIds + i) : nullptr;
        CThreadControl* ctrl = SpawnOne(tidSlot, runnable, startSuspended);
        if (!ctrl) {
            return 0;
        }
        if (activePolicy && m_pfnSetThreadIdealProcessor) {
            int32_t targetCpu = 0;
            if (activePolicy->randomize) {
                const int32_t span = activePolicy->maxCpu - activePolicy->minCpu + 1;
                targetCpu = (span > 0) ? (std::rand() % span + activePolicy->minCpu) : activePolicy->minCpu;
            } else {
                targetCpu = (curCpu >= 32) ? 31 : ((curCpu < 0) ? 0 : curCpu);
            }
            if (targetCpu >= 0) {
                m_pfnSetThreadIdealProcessor(ctrl->NativeHandle(), static_cast<DWORD>(targetCpu));
                curCpu = targetCpu;
            }
        }
    }
    return 1;
}
