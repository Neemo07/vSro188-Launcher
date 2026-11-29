// Native File: JMX_Library/NetEngine/System.cpp
// VAs: 0x004BFCD0, 0x004BFDB0, 0x004BFDD0, 0x004BFE30

#include "System.h"

// VA: 0x004BFCD0
CSystem::CSystem()
    : m_sockSystem(std::make_unique<CSockSystem>())
    , m_taskManager(std::make_unique<CTaskManager>())
    , m_threadManager(std::make_unique<CThreadManager>()) {}

// VA: 0x004BFDD0
CSystem::~CSystem() {
    ShutdownAll();
}

// VA: 0x004BFE30
void CSystem::ShutdownAll() {
    if (m_sockSystem) {
        m_sockSystem->Shutdown();
    }
    if (m_taskManager) {
        m_taskManager->ShutdownAll();
    }
    m_threadManager.reset();
    m_taskManager.reset();
    m_sockSystem.reset();
}
