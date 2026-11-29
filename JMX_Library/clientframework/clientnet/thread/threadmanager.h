#pragma once

// Native File: JMX_Library/NetEngine/thread/threadmanager.cpp (header companion)
// Embedded Source Path VA: 0x00E1B098 (.\thread\threadmanager.cpp)
// RTTI Class: CThreadManager (VTable VA: 0x00E1B0EC)

#include "../SynchObject.h"
#include "SimpleThread.h"

#include <cstdint>
#include <map>
#include <memory>

struct ThreadAffinityPolicy {
    int32_t randomize{0};
    int32_t minCpu{0};
    int32_t maxCpu{0};
};

// VA: 0x004C4980, 0x004C4A30, 0x004C4AA0, 0x004C4B20, 0x004C4B40, 0x004C4C30, 0x004C4CC0, 0x004C4F10
class CThreadManager {
public:
    // VA: 0x004C4980
    CThreadManager();

    // VA: 0x004C4AA0
    virtual ~CThreadManager();

    // VA: 0x004C4C30
    static bool IsNtPlatform() noexcept;

    // VA: 0x004C4CC0
    int32_t SpawnThreads(const ThreadAffinityPolicy* affinity, int32_t count,
                         uint32_t* outThreadIds, CThreadRunnable* runnable, int32_t startSuspended);

    // VA: 0x004C4F10
    CThreadControl* SpawnOne(uint32_t* outThreadId, CThreadRunnable* runnable, int32_t startSuspended);

    // VA: 0x004C4B40
    void StopAll();

    [[nodiscard]] size_t ActiveThreadCount() const noexcept { return m_threads.size(); }

private:
    using FnSetThreadIdealProcessor = DWORD(WINAPI*)(HANDLE hThread, DWORD dwIdealProcessor);

    // VA: 0x004C4B20
    uint32_t NextControlId() noexcept;

    uint32_t                                      m_nextId{0};
    std::map<uint32_t, std::unique_ptr<CThreadControl>> m_threads;
    CCriticalSectionBS                            m_cs;
    FnSetThreadIdealProcessor                     m_pfnSetThreadIdealProcessor{nullptr};
};
