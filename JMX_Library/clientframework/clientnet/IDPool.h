#pragma once

// Native File: JMX_Library/NetEngine/IDPool.cpp (header companion)
// RTTI Class: CIDPool (VTable VA: 0x00E1A1F8)

#include <cstdint>
#include <deque>

class CIDPool {
public:
    // VA: 0x0049ED80
    CIDPool() noexcept;

    // VA: 0x0049EDF0
    virtual ~CIDPool();

    // VA: 0x0049EE60 (vtable[0] in original)
    virtual uint32_t ExpandPool();

    [[nodiscard]] uint32_t AcquireID();
    void ReleaseID(uint32_t id);
    [[nodiscard]] size_t AvailableCount() const noexcept { return m_freeIds.size(); }

protected:
    uint32_t             m_growStep{5000};
    uint32_t             m_nextId{1};
    std::deque<uint32_t> m_freeIds;
};
