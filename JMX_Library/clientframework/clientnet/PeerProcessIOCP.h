#pragma once

// Native File: JMX_Library/NetEngine/PeerProcessIOCP.cpp (header companion)
// RTTI Class: CPeerProcessIOCP (VTable VA: 0x00E1B198, 10 methods)

#include "ServiceObject.h"

#include <cstdint>

// VA: 0x004C6A70..0x004C6DE0
class CPeerProcessIOCP : public CServiceObjectSock {
public:
    static constexpr const char* kClassName = "CPeerProcessIOCP";

    CPeerProcessIOCP() noexcept = default;

    // VA: 0x004C6AF0 / 0x004C6B10
    ~CPeerProcessIOCP() override;

    // VA: 0x004C6A70
    const char* GetClassNameStr() const noexcept { return kClassName; }

    // VA: 0x004C6CA0
    int32_t Start(int32_t param1 = 0, int32_t param2 = 0) override;

    // VA: 0x004C6B90
    int32_t Stop() override;

    // VA: 0x004C6BC0
    uint32_t RunWorker(const volatile int32_t* stopFlag, int32_t param) override;

    int32_t AttachSession(CSession* /*session*/) override { return 1; }
    int32_t DetachSession(CSession* /*session*/) override { return 1; }
    int32_t ProcessCompletions(uint32_t timeoutMs) override;

    // VA: 0x004C6D70
    bool AttachSocket(SOCKET sock, ULONG_PTR completionKey, CBaseSocket* baseSocket, int32_t param) override;

    // VA: 0x004C6DB0
    int32_t DetachSocket(CBaseSocket* /*baseSocket*/, int32_t /*param*/) override { return 1; }

    bool InitializePort(uint32_t concurrencyHint = 0) noexcept;

private:
    bool PostShutdownSentinels(int32_t count) noexcept;

    HANDLE   m_hIOCP{nullptr};     // +76
    uint32_t m_workerCount{0};     // +80
};
