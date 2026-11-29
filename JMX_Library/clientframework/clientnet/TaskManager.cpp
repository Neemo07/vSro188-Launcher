// Native File: JMX_Library/NetEngine/TaskManager.cpp
// VAs: 0x004B4090, 0x004B4120, 0x004B4270, 0x004B4360, 0x004BFA50, 0x004BFAC0, 0x004BFBF0, 0x004BFC60

#include "TaskManager.h"
#include "ServiceObject.h"

// VA: 0x004B4090
CTask::CTask() noexcept = default;

// VA: 0x004B4270
CTask::~CTask() {
    m_running = 0;
    if (m_queue) {
        m_queue->Shutdown(1);
    }
    if (m_service) {
        m_service->Stop();
    }
    CancelTask();
    m_pending.clear();
    if (m_queue) {
        m_queue->Close();
        delete m_queue;
        m_queue = nullptr;
    }
}

// VA: 0x004B4360
void CTask::CancelTask() noexcept {
    CAutoLock guard(m_cs);
    m_pending.clear();
    m_running = 0;
}

// VA: 0x004BFAC0
CTaskManager::~CTaskManager() {
    ShutdownAll();
}

void CTaskManager::RegisterTask(int32_t id, std::unique_ptr<CTask> task) {
    CAutoLock guard(m_cs);
    m_tasks[id] = std::move(task);
}

// VA: 0x004BFBF0 + 0x004BFE45
void CTaskManager::ShutdownAll() {
    CAutoLock guard(m_cs);
    for (auto& [id, task] : m_tasks) {
        if (task) {
            task->CancelTask();
        }
    }
    m_tasks.clear();
}
