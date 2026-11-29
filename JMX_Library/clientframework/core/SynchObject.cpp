// Native File: JMX_Library/NetEngine/SynchObject.cpp
// VAs: 0x004BECD0, 0x004BED50, 0x004BEE00, 0x004BEE40, 0x004A9C10, 0x004A9C70, 0x004A9C90, 0x004A9CB0, 0x004A9CC0

#include "SynchObject.h"

// VA: 0x004BED50
CSynchObject::~CSynchObject() {
    if (m_handle != nullptr) {
        CloseHandle(m_handle);
        m_handle = nullptr;
    }
    m_name.clear();
}

// VA: 0x004BEE40
CCriticalSectionBS::CCriticalSectionBS() noexcept {
    InitializeCriticalSection(&m_cs);
}

// VA: 0x004A9C10
CCriticalSectionBS::~CCriticalSectionBS() {
    DeleteCriticalSection(&m_cs);
}

// VA: 0x004A9C90
int32_t CCriticalSectionBS::Lock(uint32_t /*timeoutMs*/) {
    EnterCriticalSection(&m_cs);
    return 1;
}

// VA: 0x004BEE00
int32_t CCriticalSectionBS::UnlockCount(int32_t /*count*/, int32_t* /*prevCount*/) {
    return 1;
}

// VA: 0x004A9CB0
int32_t CCriticalSectionBS::Unlock() {
    LeaveCriticalSection(&m_cs);
    return 1;
}

// VA: 0x004A9CC0
int32_t CCriticalSectionBS::IsValid() const noexcept {
    return 1;
}
