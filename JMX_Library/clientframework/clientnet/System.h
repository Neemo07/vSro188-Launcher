#pragma once

// Native File: JMX_Library/NetEngine/System.cpp (header companion)
// RTTI Class: CSystem (VTable VA: 0x00E1AD4C; inherits CSingletonT<CSystem>)

#include "JMX_Library/bslib/Singleton.h"
#include "SockSystem.h"
#include "TaskManager.h"
#include "thread/threadmanager.h"

#include <memory>

// VA: 0x004BFCD0, 0x004BFDB0, 0x004BFDD0, 0x004BFE30
class CSystem : public CSingletonT<CSystem> {
public:
    // VA: 0x004BFCD0
    CSystem();

    // VA: 0x004BFDB0 / 0x004BFDD0
    virtual ~CSystem();

    // VA: 0x004BFE30
    void ShutdownAll();

    [[nodiscard]] CSockSystem*    SockSystem() const noexcept { return m_sockSystem.get(); }
    [[nodiscard]] CTaskManager*   TaskManager() const noexcept { return m_taskManager.get(); }
    [[nodiscard]] CThreadManager* ThreadManager() const noexcept { return m_threadManager.get(); }

private:
    std::unique_ptr<CSockSystem>    m_sockSystem;
    std::unique_ptr<CTaskManager>   m_taskManager;
    std::unique_ptr<CThreadManager> m_threadManager;
};
