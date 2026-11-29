// Native File: JMX_Library/NetEngine/IDPool.cpp
// VAs: 0x0049ED80, 0x0049EDF0, 0x0049EE60

#include "IDPool.h"

// VA: 0x0049ED80
CIDPool::CIDPool() noexcept
    : m_growStep(5000), m_nextId(1) {}

// VA: 0x0049EDF0
CIDPool::~CIDPool() {
    m_freeIds.clear();
}

// VA: 0x0049EE60
uint32_t CIDPool::ExpandPool() {
    const uint32_t start = m_nextId;
    const uint32_t end   = start + m_growStep;
    for (uint32_t id = start; id < end; ++id) {
        if (id != 0) {
            m_freeIds.push_back(id);
        }
    }
    m_nextId = end;
    return (start >= end) ? end : m_growStep;
}

uint32_t CIDPool::AcquireID() {
    if (m_freeIds.empty()) {
        ExpandPool();
    }
    if (m_freeIds.empty()) {
        return 0;
    }
    const uint32_t id = m_freeIds.front();
    m_freeIds.pop_front();
    return id;
}

void CIDPool::ReleaseID(uint32_t id) {
    if (id != 0) {
        m_freeIds.push_back(id);
    }
}
