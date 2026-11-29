#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

// Matches RTTI: CThreadCreater<INetEngine>
template <typename T>
class CThreadCreater {
public:
    CThreadCreater() = default;
    virtual ~CThreadCreater() { StopThread(); }

    bool StartThread(T* owner) {
        if (m_running.exchange(true)) return false;
        m_thread = std::thread([this, owner]() {
            if (owner) {
                owner->OnThreadRun();
            }
            m_running.store(false);
        });
        return true;
    }

    void StopThread() {
        m_running.store(false);
        if (m_thread.joinable()) {
            m_thread.join();
        }
    }

    [[nodiscard]] bool IsRunning() const noexcept { return m_running.load(); }

private:
    std::atomic<bool> m_running{false};
    std::thread       m_thread;
};

class INetEngine {
public:
    INetEngine();
    virtual ~INetEngine();

    virtual bool     Initialize();
    virtual void     Shutdown();
    virtual bool     Connect(const char* host, uint16_t port);
    virtual void     Disconnect();
    virtual bool     IsConnected() const noexcept;
    virtual int32_t  Send(const void* data, size_t size);
    virtual int32_t  Receive(void* buffer, size_t maxSize);
    virtual void     OnThreadRun();
    virtual void     OnConnected();
    virtual void     OnDisconnected();
    virtual uint32_t GetLastErrorCode() const noexcept;

protected:
    uintptr_t                  m_socket{static_cast<uintptr_t>(-1)};
    std::atomic<bool>          m_connected{false};
    uint32_t                   m_lastError{0};
    CThreadCreater<INetEngine> m_worker;
};
