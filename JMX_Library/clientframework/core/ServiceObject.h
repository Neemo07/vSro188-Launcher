#pragma once

// Native File: JMX_Library/NetEngine/ServiceObject.cpp (header companion)
// RTTI Classes:
//   CBase              (VTable VA: 0x00E1AE2C, 2 methods)
//   CServiceObject     (VTable VA: 0x00E1AE38, 6 methods)
//   CServiceObjectSock (VTable VA: 0x00E1AE54, 9 methods)

#include "Que.h"
#include "SynchObject.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>

#include <cstdint>

class CBaseSocket;
class CMsg;
class CNetEngine;
class CSession;

// VA: 0x004C0880, 0x004C48C0
class CBase {
public:
    virtual ~CBase() = default;
    virtual int32_t GetTypeID() const noexcept { return 0; }
};

// VA: 0x004C08A0, 0x004C0910, 0x004C0930, 0x004C0940, 0x004C0960, 0x004C48F0
class CServiceObject : public CBase {
public:
    // VA: 0x004C08A0
    CServiceObject() noexcept = default;

    // VA: 0x004C0940 / 0x004C0960
    ~CServiceObject() override = default;

    // VA: 0x004C48F0
    virtual int32_t IsValid() const noexcept { return 1; }

    // VA: 0x004C0910
    virtual int32_t BindEngine(CNetEngine* engine, int32_t serviceId) noexcept;

    virtual int32_t Start(int32_t param1 = 0, int32_t param2 = 0) = 0;
    virtual int32_t Stop() = 0;

    // VA: 0x004C0930
    virtual CNetEngine* GetEngine() const noexcept { return m_pNetEngine; }

    // Worker dispatch invoked by CTask worker threads
    virtual uint32_t RunWorker(const volatile int32_t* stopFlag, int32_t param) {
        (void)stopFlag;
        (void)param;
        return 0;
    }

protected:
    volatile LONG      m_activeWorkers{0};
    CNetEngine*        m_pNetEngine{nullptr};
    int32_t            m_serviceId{0};
    CCriticalSectionBS m_cs;
};

// VA: 0x004C0B10, 0x004C0BC0, 0x004C4900
class CServiceObjectSock : public CServiceObject {
public:
    // VA: 0x004C0B10
    CServiceObjectSock() noexcept = default;

    // VA: 0x004C0BC0
    ~CServiceObjectSock() override = default;

    // VA: 0x004C4900
    virtual int32_t SupportsAsyncSockets() const noexcept { return 1; }

    virtual int32_t AttachSession(CSession* session) = 0;
    virtual int32_t DetachSession(CSession* session) = 0;
    virtual int32_t ProcessCompletions(uint32_t timeoutMs) = 0;

    virtual bool AttachSocket(
        SOCKET sock, ULONG_PTR completionKey, CBaseSocket* baseSocket, int32_t param) = 0;
    virtual int32_t DetachSocket(CBaseSocket* baseSocket, int32_t param) = 0;
    virtual IQue<CMsg*>* GetOutboundQueue() const noexcept { return nullptr; }
};
