#pragma once

// Native File: JMX_Library/NetEngine/TaskManager.cpp (header companion)
// RTTI Classes:
//   CTask        (VTable VA: 0x00E1AA1C)
//   CTaskManager (VTable VA: 0x00E1AD44)

#include "SynchObject.h"
#include "Que.h"

#include <cstdint>
#include <list>
#include <map>
#include <memory>

class CServiceObject;

// VA: 0x004B4090, 0x004B4120, 0x004B4270, 0x004B4360
class CTask {
public:
    CTask() noexcept;
    virtual ~CTask();

    void CancelTask() noexcept;
    [[nodiscard]] int32_t TaskId() const noexcept { return m_taskId; }
    void SetTaskId(int32_t id) noexcept { m_taskId = id; }

private:
    IQue<void*>*         m_queue{nullptr};
    std::list<void*>     m_pending;
    int32_t              m_running{0};
    void*                m_owner{nullptr};
    CServiceObject*      m_service{nullptr};
    int32_t              m_taskId{-1};
    int32_t              m_flags{0};
    CCriticalSectionBS   m_cs;
};

// VA: 0x004BFA50, 0x004BFAC0, 0x004BFBF0, 0x004BFC60
class CTaskManager {
public:
    CTaskManager() noexcept = default;
    virtual ~CTaskManager();

    void RegisterTask(int32_t id, std::unique_ptr<CTask> task);
    void ShutdownAll();
    [[nodiscard]] size_t TaskCount() const noexcept { return m_tasks.size(); }

private:
    std::map<int32_t, std::unique_ptr<CTask>> m_tasks;
    CCriticalSectionBS                        m_cs;
};
