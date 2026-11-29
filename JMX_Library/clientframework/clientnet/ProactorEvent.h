#pragma once

// Native File: JMX_Library/NetEngine/ProactorEvent.cpp (header companion)
// RTTI Class: CProactorEvent (VTable VA: 0x00E1AEB8, 9 methods)

#include "Msg.h"
#include "ServiceObject.h"

#include <array>
#include <cstdint>

class CSockStream;

// VA: 0x004C1100..0x004C1A30
class CProactorEvent : public CServiceObjectSock {
public:
    static constexpr size_t      kMaxEventSlots = 64;
    static constexpr const char* kClassName     = "CProactorEvent";

    // VA: 0x004C1140
    CProactorEvent();

    // VA: 0x004C1200
    ~CProactorEvent() override;

    const char* GetClassNameStr() const noexcept { return kClassName; }

    int32_t Start(int32_t param1 = 0, int32_t param2 = 0) override { (void)param1; (void)param2; return 1; }
    // VA: 0x004C1940
    int32_t Stop() override;

    // VA: 0x004C17F0
    uint32_t RunWorker(const volatile int32_t* stopFlag, int32_t param) override;

    int32_t AttachSession(CSession* /*session*/) override { return 1; }
    int32_t DetachSession(CSession* /*session*/) override { return 1; }
    int32_t ProcessCompletions(uint32_t timeoutMs) override;

    // VA: 0x004C14F0
    bool AttachSocket(SOCKET sock, ULONG_PTR completionKey, CBaseSocket* baseSocket, int32_t param) override;

    // VA: 0x004C1710
    int32_t DetachSocket(CBaseSocket* baseSocket, int32_t param) override;

private:
    void                 CompactEventHandles() noexcept;
    IoOverlappedBuffer*  ResolveEventOverlapped(size_t eventIndex) noexcept;

    std::array<IoOverlappedBuffer*, kMaxEventSlots> m_overlappeds{}; // +84
    std::array<HANDLE, kMaxEventSlots>              m_events{};      // +332
    uint32_t                                        m_eventCount{2}; // +588 ([0]=stop, [1]=wake)
};
