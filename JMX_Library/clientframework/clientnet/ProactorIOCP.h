#pragma once

// Native File: JMX_Library/NetEngine/ProactorIOCP.cpp (header companion)
// RTTI Class: CProactorIOCP (VTable VA: 0x00E1AE7C, 10 methods)

#include "ServiceObject.h"

#include <cstdint>

// VA: 0x004C09C0, 0x004C0A50..0x004C0FB0
class CProactorIOCP : public CServiceObjectSock {
public:
    static constexpr const char* kClassName = "CProactorIOCP";

    // VA: 0x004C09E0 / 0x004C0B10
    CProactorIOCP() noexcept = default;

    // VA: 0x004C0AF0 / 0x004C0C20
    ~CProactorIOCP() override;

    // VA: 0x004C0A50
    const char* GetClassNameStr() const noexcept { return kClassName; }

    // VA: 0x004C0E40
    int32_t Start(int32_t threadCount = 0, int32_t param2 = 0) override;

    // VA: 0x004C0C80
    int32_t Stop() override;

    // VA: 0x004C0D20
    uint32_t RunWorker(const volatile int32_t* stopFlag, int32_t param) override;

    int32_t AttachSession(CSession* /*session*/) override { return 1; }
    int32_t DetachSession(CSession* /*session*/) override { return 1; }
    int32_t ProcessCompletions(uint32_t timeoutMs) override;

    // VA: 0x004C0CB0
    bool AttachSocket(SOCKET sock, ULONG_PTR completionKey, CBaseSocket* baseSocket, int32_t param) override;

    // VA: 0x004C0FB0
    int32_t DetachSocket(CBaseSocket* baseSocket, int32_t param) override;

    bool InitializePort(uint32_t concurrencyHint = 0) noexcept;

private:
    bool PostShutdownSentinels(int32_t count) noexcept;

    HANDLE   m_hIOCP{nullptr};       // +76
    uint32_t m_concurrencyHint{0};   // +80
};
