#include "GFXFileManager/CFMFile.hpp"

#include <cstdlib>

#ifdef _WIN32
#include <commctrl.h>
#endif

void* CAlloc::Allocate(size_t bytes) {
    return std::malloc(bytes);
}

void CAlloc::Free(void* ptr) noexcept {
    std::free(ptr);
}

ILinkedList::~ILinkedList() {
    Clear(false);
}

void ILinkedList::PushBack(ILinkedNode* node) noexcept {
    if (!node) return;
    node->SetPrev(m_tail);
    node->SetNext(nullptr);
    if (m_tail) {
        m_tail->SetNext(node);
    } else {
        m_head = node;
    }
    m_tail = node;
    ++m_count;
}

void ILinkedList::Remove(ILinkedNode* node) noexcept {
    if (!node) return;
    ILinkedNode* prev = node->Prev();
    ILinkedNode* next = node->Next();
    if (prev) prev->SetNext(next);
    else      m_head = next;
    if (next) next->SetPrev(prev);
    else      m_tail = prev;
    node->SetPrev(nullptr);
    node->SetNext(nullptr);
    if (m_count > 0) --m_count;
}

void ILinkedList::Clear(bool deleteNodes) noexcept {
    ILinkedNode* cur = m_head;
    while (cur) {
        ILinkedNode* next = cur->Next();
        cur->SetPrev(nullptr);
        cur->SetNext(nullptr);
        if (deleteNodes) {
            delete cur;
        }
        cur = next;
    }
    m_head = nullptr;
    m_tail = nullptr;
    m_count = 0;
}

#ifdef _WIN32
void CWin32ListCtrl::AddColumn(int index, const char* title, int width) {
    if (!m_hwnd || !title) return;
    LVCOLUMNA col{};
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    col.pszText = const_cast<char*>(title);
    col.cx = width;
    col.iSubItem = index;
    SendMessageA(m_hwnd, LVM_INSERTCOLUMNA, static_cast<WPARAM>(index), reinterpret_cast<LPARAM>(&col));
}

int CWin32ListCtrl::InsertItem(int index, const char* text) {
    if (!m_hwnd || !text) return -1;
    LVITEMA item{};
    item.mask = LVIF_TEXT;
    item.iItem = index;
    item.pszText = const_cast<char*>(text);
    return static_cast<int>(SendMessageA(m_hwnd, LVM_INSERTITEMA, 0, reinterpret_cast<LPARAM>(&item)));
}

void CWin32ListCtrl::SetSubItem(int index, int subItem, const char* text) {
    if (!m_hwnd || !text) return;
    LVITEMA item{};
    item.iSubItem = subItem;
    item.pszText = const_cast<char*>(text);
    SendMessageA(m_hwnd, LVM_SETITEMTEXTA, static_cast<WPARAM>(index), reinterpret_cast<LPARAM>(&item));
}

void CWin32ListCtrl::DeleteAllItems() {
    if (!m_hwnd) return;
    SendMessageA(m_hwnd, LVM_DELETEALLITEMS, 0, 0);
}
#endif
