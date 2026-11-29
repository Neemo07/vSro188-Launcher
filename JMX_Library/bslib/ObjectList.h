#pragma once

// Native File: JMX_Library/bslib/ObjectList.h
// RTTI Tag: .?AVCObjectList@@ (VA: 0x00EE3208, N/A (No COL))

#include <cstddef>
#include <vector>

class CObjectList {
public:
    CObjectList() = default;
    ~CObjectList() = default;

    void Clear() noexcept { m_items.clear(); }
    void Add(void* obj) { m_items.push_back(obj); }
    [[nodiscard]] size_t Count() const noexcept { return m_items.size(); }
    [[nodiscard]] void* GetAt(size_t index) const noexcept {
        return (index < m_items.size()) ? m_items[index] : nullptr;
    }

private:
    std::vector<void*> m_items;
};
