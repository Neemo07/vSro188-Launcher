#pragma once

// Native File: JMX_Library/bslib/ClassLink.h
// RTTI Class: CClassLink<T> (VTable VAs: 0x00D8709C, 0x00D9B244, 0x00DE1EFC, 0x00E1A49C, ...)
// Methods verified at VA: 0x004A20E0, 0x004ADD20, 0x009C43C0, 0x009C46F0

#include <cstddef>
#include <cstdint>

template <typename T>
class CClassLink {
public:
    CClassLink() noexcept = default;

    // VA: 0x004ADD20 / 0x009C46F0
    virtual ~CClassLink() {
        Unlink();
    }

    void Link() noexcept {
        if (m_linked) {
            return;
        }
        m_linked = 1;
        m_prev   = s_tail;
        m_next   = nullptr;
        if (s_tail) {
            s_tail->m_next = this;
        } else {
            s_head = this;
        }
        s_tail = this;
        ++s_count;
    }

    // VA: 0x004A20E0 / 0x009C43C0
    void Unlink() noexcept {
        if (!m_linked) {
            return;
        }
        m_linked = 0;
        if (this == s_iterCur) {
            s_iterFlags |= 1u;
            s_iterCur    = m_next;
        }
        --s_count;
        if (m_prev) {
            m_prev->m_next = m_next;
        } else {
            s_head = m_next;
        }
        if (m_next) {
            m_next->m_prev = m_prev;
        } else {
            s_tail = m_prev;
        }
        m_next = nullptr;
        m_prev = nullptr;
    }

    [[nodiscard]] T* NextObject() const noexcept {
        return static_cast<T*>(m_next);
    }

    [[nodiscard]] T* PrevObject() const noexcept {
        return static_cast<T*>(m_prev);
    }

    [[nodiscard]] static T* HeadObject() noexcept { return static_cast<T*>(s_head); }
    [[nodiscard]] static T* TailObject() noexcept { return static_cast<T*>(s_tail); }
    [[nodiscard]] static size_t ActiveCount() noexcept { return s_count; }

    static void ResetIteration() noexcept {
        s_iterCur    = s_head;
        s_iterFlags &= ~1u;
    }

    static T* NextIteration() noexcept {
        CClassLink<T>* cur = s_iterCur;
        if (!cur) {
            return nullptr;
        }
        if (s_iterFlags & 1u) {
            s_iterFlags &= ~1u;
        } else {
            cur       = cur->m_next;
            s_iterCur = cur;
        }
        return static_cast<T*>(cur);
    }

protected:
    uintptr_t      m_linked{0};
    CClassLink<T>* m_prev{nullptr};
    CClassLink<T>* m_next{nullptr};

    inline static size_t         s_count{0};
    inline static CClassLink<T>* s_head{nullptr};
    inline static CClassLink<T>* s_tail{nullptr};
    inline static CClassLink<T>* s_iterCur{nullptr};
    inline static uint32_t       s_iterFlags{0};
};
