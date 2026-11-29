#pragma once

// Native File: JMX_Library/NetEngine/SynchObject.cpp (header companion)
// RTTI Classes:
//   CSynchObject       (VTable VA: 0x00E1AD2C, 5 methods)
//   CCriticalSectionBS (VTable VA: 0x00E1A2CC, 5 methods)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <string>

class CSynchObject {
public:
    // VA: 0x004BECD0
    CSynchObject() noexcept = default;

    // VA: 0x004BED50
    virtual ~CSynchObject();

    // Pure / default slots (VTable VA: 0x00E1AD2C)
    virtual int32_t Lock(uint32_t timeoutMs = INFINITE) = 0;
    virtual int32_t UnlockCount(int32_t count, int32_t* prevCount) { (void)count; (void)prevCount; return 0; }
    virtual int32_t Unlock() = 0;
    virtual int32_t IsValid() const noexcept { return 1; }

protected:
    HANDLE      m_handle{nullptr};
    int32_t     m_reserved{0};
    std::string m_name;
};

class CCriticalSectionBS : public CSynchObject {
public:
    // VA: 0x004BEE40
    CCriticalSectionBS() noexcept;

    // VA: 0x004A9C10 / 0x004A9C70
    ~CCriticalSectionBS() override;

    // VA: 0x004A9C90
    int32_t Lock(uint32_t timeoutMs = INFINITE) override;

    // VA: 0x004BEE00
    int32_t UnlockCount(int32_t count, int32_t* prevCount) override;

    // VA: 0x004A9CB0
    int32_t Unlock() override;

    // VA: 0x004A9CC0
    int32_t IsValid() const noexcept override;

private:
    CRITICAL_SECTION m_cs{};
};

class CAutoLock {
public:
    explicit CAutoLock(CSynchObject& sync, uint32_t timeoutMs = INFINITE) noexcept
        : m_sync(&sync), m_locked(sync.Lock(timeoutMs) != 0) {}

    ~CAutoLock() {
        if (m_sync && m_locked) {
            m_sync->Unlock();
        }
    }

    CAutoLock(const CAutoLock&)            = delete;
    CAutoLock& operator=(const CAutoLock&) = delete;

private:
    CSynchObject* m_sync{nullptr};
    bool          m_locked{false};
};
