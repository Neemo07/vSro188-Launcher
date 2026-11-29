// Native File: JMX_Library/NetEngine/thread/SimpleThread.cpp
// VAs: 0x004C70E0, 0x004C7140, 0x004C7150, 0x004C71F0, 0x004C7290, 0x004C72B0, 0x004C7320,
//      0x004C7370, 0x004C74A0, 0x004C7540, 0x004C7560, 0x004C75A0, 0x004C75E0, 0x004C7630

#include "SimpleThread.h"

#include <cstdlib>
#include <ctime>
#include <process.h>

// VA: 0x004C7540
unsigned __stdcall CSimpleThread::ThreadThunkCallback(CSimpleThread* self) {
    if (self) {
        self->ExecuteThread(self);
    }
    return 0;
}

// VA: 0x004C7150
CSimpleThread::~CSimpleThread() {
    WaitAndClose(false);
}

// VA: 0x004C7140
void CSimpleThread::ExecuteThread(void* /*arg*/) {}

// VA: 0x004C75A0
int32_t CSimpleThread::CreateWorker(void* argList, uint32_t stackSize, int32_t priority) noexcept {
    if (m_hThread != nullptr) {
        return 1;
    }
    unsigned tid = 0;
    const uintptr_t handle = _beginthreadex(
        nullptr,
        stackSize,
        GetThunkProc(),
        argList,
        CREATE_SUSPENDED,
        &tid);
    m_hThread  = reinterpret_cast<HANDLE>(handle);
    m_threadId = tid;
    if (m_hThread != nullptr) {
        SetThreadPriority(m_hThread, priority);
        return 1;
    }
    return 0;
}

// VA: 0x004C75E0
int32_t CSimpleThread::Resume() noexcept {
    if (m_hThread && m_suspended == 1) {
        const DWORD prevCount = ResumeThread(m_hThread);
        if (prevCount == static_cast<DWORD>(-1)) {
            return 0;
        }
        if (prevCount > 1) {
            for (DWORD i = prevCount - 1; i > 0; --i) {
                ResumeThread(m_hThread);
            }
        }
        m_suspended = 0;
    }
    return 1;
}

// VA: 0x004C7630
int32_t CSimpleThread::Suspend() noexcept {
    if (m_hThread && m_suspended == 0) {
        const DWORD prevCount = SuspendThread(m_hThread);
        if (prevCount == static_cast<DWORD>(-1)) {
            m_suspended = 0;
            return 0;
        }
        if (prevCount > 0) {
            for (DWORD i = prevCount; i > 0; --i) {
                ResumeThread(m_hThread);
            }
        }
        m_suspended = 1;
    }
    return 1;
}

// VA: 0x004C7560
int32_t CSimpleThread::WaitAndClose(bool isAssertActive) noexcept {
    if (!m_hThread) {
        return 0;
    }
    WaitForSingleObject(m_hThread, isAssertActive ? 100u : INFINITE);
    CloseHandle(m_hThread);
    m_hThread   = nullptr;
    m_suspended = 1;
    return 1;
}

// VA: 0x004C72B0
CThreadControl::~CThreadControl() {
    StopAndJoin();
}

// VA: 0x004C74A0
void CThreadControl::ExecuteThread(void* arg) {
    if (!arg || !m_runnable) {
        return;
    }
    m_exitCode = static_cast<uint32_t>(-1);
    std::srand(1u);
    std::srand(static_cast<unsigned int>(std::time(nullptr)));
    const uint32_t code = m_runnable->RunThread(&m_userArg, m_userFlags - 1);
    m_exitCode          = code;
    _endthreadex(code);
}

// VA: 0x004C7320
bool CThreadControl::StartManaged(CThreadRunnable* runnable, CThreadManager* mgr, uint32_t id,
                                  uint32_t stackSize, int32_t priority, void* userArg, int32_t userFlags) noexcept {
    m_manager   = mgr;
    m_runnable  = runnable;
    m_controlId = id;
    m_userArg   = userArg;
    m_userFlags = (userFlags != 0) ? userFlags : 1;
    return CreateWorker(this, stackSize, priority) != 0;
}

// VA: 0x004C7370
int32_t CThreadControl::StopAndJoin() noexcept {
    CAutoLock guard(m_cs);
    if (!m_hThread) {
        return 0;
    }
    Resume();
    m_stopping = 1;
    if (m_runnable) {
        m_runnable->RequestStop();
    }
    WaitAndClose(false);
    m_runnable = nullptr;
    return 1;
}
