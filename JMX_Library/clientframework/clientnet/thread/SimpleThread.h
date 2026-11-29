#pragma once

// Native File: JMX_Library/NetEngine/thread/SimpleThread.cpp (header companion)
// RTTI Classes:
//   CSimpleThread  (VTable VA: 0x00E1B20C, 2 methods)
//   CThreadControl (VTable VA: 0x00E1B218, 2 methods)

#include "../SynchObject.h"
#include "AuxStdThunk.h"

#include <cstdint>

struct ThreadRunConfig {
    void*       userData{nullptr};
    uint32_t    stackSize{0};
    int32_t     priority{0};
    const char* threadName{nullptr};
    int32_t     initialFlags{0};
};

class CThreadControl;

class CThreadRunnable {
public:
    virtual ~CThreadRunnable() = default;
    virtual const char* GetThreadName() const noexcept { return "Worker"; }
    virtual int32_t     OnThreadStart(void* arg) { (void)arg; return 1; }
    virtual int32_t     OnThreadTick(void* arg) { (void)arg; return 0; }
    virtual uint32_t    RunThread(void** argSlot, int32_t userFlags) = 0;
    virtual void        RequestStop() = 0;
};

// VA: 0x004C70E0, 0x004C7140, 0x004C7150, 0x004C7540, 0x004C7560, 0x004C75A0, 0x004C75E0, 0x004C7630
class CSimpleThread : public CAuxStdThunk<CSimpleThread> {
public:
    // VA: 0x004C70E0
    CSimpleThread() noexcept = default;

    // VA: 0x004C7150
    virtual ~CSimpleThread();

    // VA: 0x004C7540 -> calls vtable[1]
    static unsigned __stdcall ThreadThunkCallback(CSimpleThread* self);

    // VA: 0x004C7140
    virtual void ExecuteThread(void* arg);

    // VA: 0x004C75A0
    int32_t CreateWorker(void* argList, uint32_t stackSize, int32_t priority) noexcept;

    // VA: 0x004C75E0
    int32_t Resume() noexcept;

    // VA: 0x004C7630
    int32_t Suspend() noexcept;

    // VA: 0x004C7560
    int32_t WaitAndClose(bool isAssertActive = false) noexcept;

    [[nodiscard]] HANDLE   NativeHandle() const noexcept { return m_hThread; }
    [[nodiscard]] uint32_t ThreadId() const noexcept { return m_threadId; }
    [[nodiscard]] bool     IsSuspended() const noexcept { return m_suspended != 0; }

protected:
    HANDLE   m_hThread{nullptr};
    int32_t  m_suspended{1};
    uint32_t m_threadId{0};
};

class CThreadManager;

// VA: 0x004C71F0, 0x004C7290, 0x004C72B0, 0x004C7320, 0x004C7370, 0x004C74A0
class CThreadControl : public CSimpleThread {
public:
    // VA: 0x004C71F0
    CThreadControl() noexcept = default;

    // VA: 0x004C7290 / 0x004C72B0
    ~CThreadControl() override;

    // VA: 0x004C74A0
    void ExecuteThread(void* arg) override;

    // VA: 0x004C7320
    bool StartManaged(CThreadRunnable* runnable, CThreadManager* mgr, uint32_t id,
                      uint32_t stackSize, int32_t priority, void* userArg, int32_t userFlags) noexcept;

    // VA: 0x004C7370
    int32_t StopAndJoin() noexcept;

    [[nodiscard]] uint32_t GetControlId() const noexcept { return m_controlId; }
    [[nodiscard]] uint32_t GetExitCode() const noexcept { return m_exitCode; }
    [[nodiscard]] bool     IsStopping() const noexcept { return m_stopping != 0; }

private:
    CThreadRunnable*   m_runnable{nullptr};
    CThreadManager*    m_manager{nullptr};
    uint32_t           m_controlId{0};
    int32_t            m_userFlags{1};
    void*              m_userArg{nullptr};
    uint32_t           m_exitCode{0};
    volatile int32_t   m_stopping{0};
    CCriticalSectionBS m_cs;
};
