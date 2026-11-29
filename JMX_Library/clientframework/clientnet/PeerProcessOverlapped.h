#pragma once

// Native File: JMX_Library/NetEngine/PeerProcessOverlapped.cpp (header companion)
// RTTI Class: CPeerProcessOverlapped (VTable VA: 0x00E1B170, 9 methods)

#include "Msg.h"
#include "Que.h"
#include "ServiceObject.h"

#include <array>
#include <cstdint>

class CSockDatagram;

// VA: 0x004C6250..0x004C6980
class CPeerProcessOverlapped : public CServiceObjectSock {
public:
    static constexpr size_t      kMaxEventSlots = 64;
    static constexpr const char* kClassName     = "CPeerProcessOverlapped";

    CPeerProcessOverlapped();

    // VA: 0x004C63A0 / 0x004C63C0
    ~CPeerProcessOverlapped() override;

    // VA: 0x004C62F0
    const char* GetClassNameStr() const noexcept { return kClassName; }

    // VA: 0x004C6490
    int32_t BindEngine(CNetEngine* engine, int32_t serviceId) noexcept override;

    // VA: 0x004C6560
    uint32_t RunWorker(const volatile int32_t* stopFlag, int32_t param) override;

    int32_t Start(int32_t param1 = 0, int32_t param2 = 0) override { (void)param1; (void)param2; return 1; }

    // VA: 0x004C6760
    int32_t Stop() override;

    int32_t AttachSession(CSession* /*session*/) override { return 1; }
    int32_t DetachSession(CSession* /*session*/) override { return 1; }
    int32_t ProcessCompletions(uint32_t timeoutMs) override;

    // VA: 0x004C67E0
    bool AttachSocket(SOCKET sock, ULONG_PTR completionKey, CBaseSocket* baseSocket, int32_t param) override;

    // VA: 0x004C68A0
    int32_t DetachSocket(CBaseSocket* /*baseSocket*/, int32_t /*param*/) override { return 1; }

    // VA: 0x004C6250
    IQue<CMsg*>* GetOutboundQueue() const noexcept override { return m_sendQueue; }

private:
    // VA: 0x004C6980
    void RefreshEventCount() noexcept;
    // VA: 0x004C68B0
    IoOverlappedBuffer* GetEventOverlapped(size_t index) noexcept;

    IQue<CMsg*>*                                    m_sendQueue{nullptr}; // +76
    std::array<HANDLE, kMaxEventSlots>              m_events{};           // +80
    std::array<IoOverlappedBuffer*, kMaxEventSlots> m_overlappeds{};      // +336
    uint32_t                                        m_eventCount{2};      // +592
    CSockDatagram*                                  m_primaryDgram{nullptr};
};
