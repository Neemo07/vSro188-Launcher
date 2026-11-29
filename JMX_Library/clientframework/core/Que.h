#pragma once

// Native File: JMX_Library/NetEngine/Que.h
// RTTI Classes:
//   CQue<T>     (VTable VAs: 0x00E1A200, 0x00E1A2B4, 0x00E1A2BC, 0x00E1A2C4, 0x00E1B4D8, 0x00E1B544)
//   IQue<T>     (VTable VA: 0x00E1A93C, 10 methods)
//   CQueMT<T>   (VTable VA: 0x00E1A9C0, 11 methods, IOCP pointer-queue at VA: 0x004B2D80..0x004B3200)
//   CQueMT9x<T> (VTable VA: 0x00E1A9F0, 10 methods)

#include "SynchObject.h"

#include <cstdint>
#include <deque>

template <typename T>
class CQue {
public:
    virtual ~CQue() = default;

    void Push(const T& item) { m_items.push_back(item); }
    bool Pop(T& outItem) {
        if (m_items.empty()) {
            return false;
        }
        outItem = m_items.front();
        m_items.pop_front();
        return true;
    }
    void Clear() noexcept { m_items.clear(); }
    [[nodiscard]] size_t Count() const noexcept { return m_items.size(); }
    [[nodiscard]] bool   Empty() const noexcept { return m_items.empty(); }

protected:
    std::deque<T> m_items;
};

// VA: 0x00E1A93C (10 virtual methods matching CQueMT / CQueMT9x slot layout)
template <typename T>
class IQue {
public:
    virtual ~IQue() = default;
    virtual int32_t Close() = 0;
    virtual int32_t Count() = 0;
    virtual int32_t IsEmpty() = 0;
    virtual int32_t WaitCount() = 0;
    virtual int32_t Post(T item) = 0;
    virtual int32_t Pop(T* outItem, uint32_t timeoutMs, int32_t allowAfterStop) = 0;
    virtual int32_t Shutdown(int32_t waiterCount) = 0;
    virtual void    Activate() = 0;
    virtual void    OnQueueEvent() = 0;
};

// VA: 0x004B2D80..0x004B3200, 0x004B3960
template <typename T>
class CQueMT : public IQue<T> {
public:
    static_assert(sizeof(T) <= sizeof(void*), "CQueMT transports pointer/word payload via IOCP LPOVERLAPPED");

    explicit CQueMT(uint32_t concurrentThreads = 0) noexcept {
        InitIOCP(concurrentThreads);
    }

    ~CQueMT() override {
        Close();
    }

    bool InitIOCP(uint32_t concurrentThreads = 0) noexcept {
        if (m_hIOCP) {
            CloseHandle(m_hIOCP);
            m_hIOCP = nullptr;
        }
        m_hIOCP = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 1u, concurrentThreads);
        return m_hIOCP != nullptr;
    }

    // VA: 0x004B2DC0
    int32_t Close() override {
        CAutoLock guard(m_cs);
        Shutdown(m_maxWaiters);
        if (m_hIOCP) {
            CloseHandle(m_hIOCP);
            m_hIOCP = nullptr;
        }
        return 1;
    }

    // VA: 0x004B2E70
    int32_t Count() override {
        return InterlockedCompareExchange(&m_pendingCount, 0, 0);
    }

    // VA: 0x004B2E90
    int32_t IsEmpty() override {
        return (Count() == 0) ? 1 : 0;
    }

    // VA: 0x004B2EC0
    int32_t WaitCount() override {
        return InterlockedCompareExchange(&m_waiterCount, 0, 0);
    }

    // VA: 0x004B2ED0
    int32_t Post(T item) override {
        CAutoLock guard(m_cs);
        if (m_active && PostQueuedCompletionStatus(
                            m_hIOCP,
                            static_cast<DWORD>(sizeof(T)),
                            1u,
                            reinterpret_cast<LPOVERLAPPED>(item))) {
            InterlockedIncrement(&m_pendingCount);
            return 1;
        }
        return 0;
    }

    // VA: 0x004B2FC0
    int32_t Pop(T* outItem, uint32_t timeoutMs, int32_t allowAfterStop) override {
        if (!outItem) {
            return 0;
        }
        *outItem = T{};
        {
            CAutoLock guard(m_cs);
            if (m_active) {
                InterlockedIncrement(&m_waiterCount);
            } else if (!allowAfterStop) {
                return 0;
            }
        }

        DWORD        bytesTransferred = 0;
        ULONG_PTR    completionKey    = 0;
        LPOVERLAPPED overlapped       = nullptr;
        const BOOL   ok = GetQueuedCompletionStatus(m_hIOCP, &bytesTransferred, &completionKey, &overlapped, timeoutMs);

        {
            CAutoLock guard(m_cs);
            if (m_waiterCount > 0) {
                InterlockedDecrement(&m_waiterCount);
            }
            if (!ok) {
                return m_active ? 1 : 0; // timeout returns 1 with *outItem == nullptr when active
            }
            if (completionKey == 0) {
                return 0; // Shutdown sentinel posted by Shutdown()
            }
            if (m_pendingCount > 0) {
                InterlockedDecrement(&m_pendingCount);
            }
            *outItem = reinterpret_cast<T>(overlapped);
            return m_active ? 1 : (allowAfterStop ? 1 : 0);
        }
    }

    // VA: 0x004B3140
    int32_t Shutdown(int32_t waiterCount) override {
        CAutoLock guard(m_cs);
        if (m_active) {
            m_active = 0;
            const int32_t wakeCount = (waiterCount > 0) ? waiterCount : m_maxWaiters;
            for (int32_t i = 0; i < wakeCount; ++i) {
                PostQueuedCompletionStatus(m_hIOCP, 0, 0, nullptr);
            }
        }
        return 1;
    }

    // VA: 0x004B3200
    void Activate() override {
        InterlockedExchange(&m_active, 1);
    }

    // VA: 0x004B3210
    void OnQueueEvent() override {}

private:
    CCriticalSectionBS m_cs;
    int32_t            m_maxWaiters{1};
    volatile LONG      m_waiterCount{0};
    volatile LONG      m_pendingCount{0};
    volatile LONG      m_active{1};
    HANDLE             m_hIOCP{nullptr};
};

// VA: 0x004B3220..0x004B3990 (Win9x critical-section + Event fallback queue)
template <typename T>
class CQueMT9x : public IQue<T> {
public:
    CQueMT9x() noexcept {
        m_event = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    }

    ~CQueMT9x() override {
        Close();
    }

    int32_t Close() override {
        CAutoLock guard(m_cs);
        m_items.clear();
        m_active = 0;
        if (m_event) {
            SetEvent(m_event);
            CloseHandle(m_event);
            m_event = nullptr;
        }
        return 1;
    }

    int32_t Count() override {
        CAutoLock guard(m_cs);
        return static_cast<int32_t>(m_items.size());
    }

    int32_t IsEmpty() override {
        return (Count() == 0) ? 1 : 0;
    }

    int32_t WaitCount() override { return 0; }

    int32_t Post(T item) override {
        CAutoLock guard(m_cs);
        if (!m_active) {
            return 0;
        }
        m_items.push_back(item);
        if (m_event) {
            SetEvent(m_event);
        }
        return 1;
    }

    // VA: 0x004B3690
    int32_t Pop(T* outItem, uint32_t timeoutMs, int32_t allowAfterStop) override {
        if (!outItem) {
            return 0;
        }
        *outItem = T{};
        if (!m_event || WaitForSingleObject(m_event, timeoutMs) != WAIT_OBJECT_0) {
            return m_active ? 1 : 0;
        }
        CAutoLock guard(m_cs);
        if (m_active) {
            if (!m_items.empty()) {
                if (m_items.size() == 1 && m_event) {
                    ResetEvent(m_event);
                }
                *outItem = m_items.front();
                m_items.pop_front();
            } else if (m_event) {
                ResetEvent(m_event);
            }
            return 1;
        }
        if (!allowAfterStop) {
            return 0;
        }
        if (!m_items.empty()) {
            *outItem = m_items.front();
            m_items.pop_front();
        }
        return 0;
    }

    int32_t Shutdown(int32_t /*waiterCount*/) override {
        CAutoLock guard(m_cs);
        m_active = 0;
        if (m_event) {
            SetEvent(m_event);
        }
        return 1;
    }

    void Activate() override {
        CAutoLock guard(m_cs);
        m_active = 1;
    }

    void OnQueueEvent() override {}

private:
    CCriticalSectionBS m_cs;
    std::deque<T>      m_items;
    HANDLE             m_event{nullptr};
    int32_t            m_active{1};
};
