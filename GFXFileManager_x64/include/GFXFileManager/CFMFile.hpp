#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

class CAlloc {
public:
    virtual ~CAlloc() = default;
    static void* Allocate(size_t bytes);
    static void  Free(void* ptr) noexcept;
};

class ILinkedNode {
public:
    ILinkedNode() = default;
    virtual ~ILinkedNode() = default;
    virtual ILinkedNode* Next() const noexcept { return m_next; }
    virtual ILinkedNode* Prev() const noexcept { return m_prev; }

    void SetNext(ILinkedNode* node) noexcept { m_next = node; }
    void SetPrev(ILinkedNode* node) noexcept { m_prev = node; }

protected:
    ILinkedNode* m_prev{nullptr};
    ILinkedNode* m_next{nullptr};
};

class ILinkedList {
public:
    ILinkedList() = default;
    virtual ~ILinkedList();
    virtual size_t Count() const noexcept { return m_count; }

    void PushBack(ILinkedNode* node) noexcept;
    void Remove(ILinkedNode* node) noexcept;
    void Clear(bool deleteNodes = false) noexcept;

    [[nodiscard]] ILinkedNode* Head() const noexcept { return m_head; }
    [[nodiscard]] ILinkedNode* Tail() const noexcept { return m_tail; }

protected:
    ILinkedNode* m_head{nullptr};
    ILinkedNode* m_tail{nullptr};
    size_t       m_count{0};
};

// Native Win32 file handle node (used by CWFileManager)
class CFMFile : public ILinkedNode {
public:
    CFMFile() = default;
    ~CFMFile() override = default;

    int32_t     handleId{-1};
#ifdef _WIN32
    HANDLE      osHandle{INVALID_HANDLE_VALUE};
#else
    void*       osHandle{nullptr};
#endif
    std::string filePath;
    uint32_t    accessMode{0};
};

// Packed PK2 / virtual file handle node (used by CPFileManager & CNFileManager)
class CFMFile2 : public ILinkedNode {
public:
    CFMFile2() = default;
    ~CFMFile2() override = default;

    int32_t     handleId{-1};
    uint64_t    dataOffset{0};
    uint64_t    entryBlockOffset{0};
    uint32_t    entryIndex{0};
    uint32_t    fileSize{0};
    uint32_t    cursor{0};
    uint64_t    createTime{0};
    uint64_t    modifyTime{0};
    uint32_t    accessMode{0};
    bool        dirty{false};
    std::string filePath;
};

class CWin32ListCtrl : public ILinkedNode {
public:
    CWin32ListCtrl() = default;
    ~CWin32ListCtrl() override = default;

#ifdef _WIN32
    void Attach(HWND hwnd) noexcept { m_hwnd = hwnd; }
    HWND GetHwnd() const noexcept { return m_hwnd; }
    void AddColumn(int index, const char* title, int width);
    int  InsertItem(int index, const char* text);
    void SetSubItem(int index, int subItem, const char* text);
    void DeleteAllItems();
private:
    HWND m_hwnd{nullptr};
#endif
};
