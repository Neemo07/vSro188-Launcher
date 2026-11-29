#pragma once

// Native File: JMX_Library/NetEngine/FileSystem.cpp (header companion)
// RTTI Classes:
//   IFile       (VTable VA: 0x00E1AC54, 12 methods)
//   CFileMem    (VTable VA: 0x00E1AC90, 12 methods)
//   CFileLegacy (VTable VA: 0x00E1ACC4, 12 methods)
//   CFileMM     (VTable VA: 0x00E1ACF8, 12 methods)
//   CFileSystem (VTable VA: 0x00E1AC88, 1 method)

#include "IDPool.h"
#include "JMX_Library/bslib/Singleton.h"
#include "SynchObject.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

// VA: 0x004B4DC0..0x004B5CB0
class IFile {
public:
    enum class OpenMode : int32_t {
        Read  = 0,
        Write = 1,
    };

    // VA: 0x004B4DC0
    IFile() noexcept = default;

    // VA: 0x004B4E50 / 0x004B5010
    virtual ~IFile();

    virtual uint32_t ReadRaw(size_t* cursor, void* dst, uint32_t bytes) = 0;
    virtual uint32_t WriteRaw(size_t* cursor, const void* src, uint32_t bytes) = 0;

    // VA: 0x004B52F0
    virtual int32_t RemoveUserContext(uint32_t userId);

    virtual int32_t Close() = 0;
    virtual int32_t Flush() = 0;
    virtual void*   GetBackingPointer() const noexcept = 0;
    virtual bool    IsValid() const noexcept = 0;

    // VA: 0x004B58D0
    virtual int32_t PrepareOpen(const std::string& path, size_t size, uint32_t initialUserId);

    // VA: 0x004B4F30
    virtual uint32_t ReadSpecial() { return 0; }
    // VA: 0x004B4F40
    virtual int32_t SetBackingBuffer(void* /*buf*/, size_t /*size*/) { return 0; }
    // VA: 0x004B4F50
    virtual int32_t GetFileKind() const noexcept { return -1; }

    // Copies the backing bytes of an in-memory file while holding the file's
    // own lock, so a decoder never reads a buffer another thread can free.
    bool     CopyBacking(std::vector<uint8_t>& out);

    // Non-virtual user-context I/O (VAs: 0x004B5170, 0x004B5390, 0x004B5470, 0x004B55D0, 0x004B5A30, 0x004B5B70, 0x004B5CB0)
    int32_t  AddUserContext(uint32_t userId);
    size_t*  FindUserCursor(uint32_t userId);
    uint32_t RemainingBytes(const size_t* cursor);
    uint32_t ReadChunk(uint32_t userId, void* dst, uint32_t maxBytes = 4090);
    uint32_t Write(uint32_t userId, const void* src, uint32_t bytes);
    int32_t  Seek(uint32_t userId, size_t offset);
    void     ClearUsers();

    [[nodiscard]] int32_t            GetOpenMode() const noexcept { return m_mode; }
    [[nodiscard]] size_t             GetFileSize() const noexcept { return m_size; }
    [[nodiscard]] uint32_t           GetFileID() const noexcept { return m_fileId; }
    void                             SetFileID(uint32_t fid) noexcept { m_fileId = fid; }
    [[nodiscard]] const std::string& GetNormalizedPath() const noexcept { return m_path; }
    [[nodiscard]] bool               HasActiveUsers() noexcept;

protected:
    int32_t                              m_mode{-1};      // 0=read, 1=write
    int32_t                              m_reserved{-1};
    uint32_t                             m_fileId{0};
    size_t                               m_size{0};
    std::string                          m_path;
    std::unordered_map<uint32_t, size_t> m_userCursors;
    CCriticalSectionBS                   m_cs;
    int32_t                              m_userCount{0};
};

// VA: 0x004B5DA0, 0x004B5E00..0x004B6020
class CFileMem : public IFile {
public:
    CFileMem() noexcept = default;
    ~CFileMem() override;

    uint32_t ReadRaw(size_t* cursor, void* dst, uint32_t bytes) override;
    uint32_t WriteRaw(size_t* cursor, const void* src, uint32_t bytes) override;
    int32_t  Close() override;
    int32_t  Flush() override { return 1; }
    void*    GetBackingPointer() const noexcept override { return m_buffer; }
    bool     IsValid() const noexcept override { return m_buffer != nullptr; }
    int32_t  PrepareOpen(const std::string& path, size_t size, uint32_t initialUserId) override;
    void*    AllocOrGetBuffer() const noexcept { return m_buffer; }
    int32_t  SetBackingBuffer(void* buf, size_t size) override;
    int32_t  GetFileKind() const noexcept override { return 0; }

private:
    void* m_buffer{nullptr};
};

// VA: 0x004B6030, 0x004B60A0..0x004B6550
class CFileLegacy : public IFile {
public:
    CFileLegacy() noexcept = default;
    ~CFileLegacy() override;

    uint32_t ReadRaw(size_t* cursor, void* dst, uint32_t bytes) override;
    uint32_t WriteRaw(size_t* cursor, const void* src, uint32_t bytes) override;
    int32_t  Close() override;
    int32_t  Flush() override;
    void*    GetBackingPointer() const noexcept override { return reinterpret_cast<void*>(m_hFile); }
    bool     IsValid() const noexcept override { return m_hFile != INVALID_HANDLE_VALUE; }
    int32_t  PrepareOpen(const std::string& path, size_t size, uint32_t initialUserId) override;
    int32_t  GetFileKind() const noexcept override { return 1; }

private:
    HANDLE m_hFile{INVALID_HANDLE_VALUE};
};

// VA: 0x004B6560, 0x004B65D0..0x004B6AC0
class CFileMM : public IFile {
public:
    CFileMM() noexcept = default;
    ~CFileMM() override;

    uint32_t ReadRaw(size_t* cursor, void* dst, uint32_t bytes) override;
    uint32_t WriteRaw(size_t* cursor, const void* src, uint32_t bytes) override;
    int32_t  Close() override;
    int32_t  Flush() override;
    void*    GetBackingPointer() const noexcept override { return m_view; }
    bool     IsValid() const noexcept override { return m_hFile != INVALID_HANDLE_VALUE && m_view != nullptr; }
    int32_t  PrepareOpen(const std::string& path, size_t size, uint32_t initialUserId) override;
    int32_t  GetFileKind() const noexcept override { return 2; }

private:
    HANDLE m_hFile{INVALID_HANDLE_VALUE};
    HANDLE m_hMapping{nullptr};
    void*  m_view{nullptr};
};

// VA: 0x004B6B60..0x004B7800
class CFileSystem : public CSingletonT<CFileSystem> {
public:
    // VA: 0x004B6BA0 / 0x004B6C20
    CFileSystem();
    virtual ~CFileSystem();

    // VA: 0x004B6F00
    bool Initialize(size_t cacheLimitBytes) noexcept;

    // VA: 0x004B6CD0
    void Shutdown();

    // VA: 0x004B6F30
    int32_t OpenFile(int32_t kind, std::string& path, size_t size, uint32_t userId, uint32_t* outFileId);

    // VA: 0x004B7200
    int32_t CloseFile(uint32_t fileId, uint32_t userId);

    // VA: 0x004B7370
    IFile* GetFile(uint32_t fileId);

    // VA: 0x004B76E0
    void EvictFile(IFile* file);

    // VA: 0x004B7660
    size_t EvictOneUnused();

    // VA: 0x0049F750
    void QueryStats(uint32_t& openTotal, uint32_t& memCount, uint32_t& cachedCount, uint32_t& activeCacheIds, float& loadRatio);

private:
    IFile*   FindOrCreateFile(uint32_t* outFileId, const std::string& normPath, int32_t kind);
    uint32_t RegisterFile(IFile* file);

    CCriticalSectionBS                    m_cs;
    std::unordered_map<uint32_t, IFile*>  m_filesById;
    std::unordered_map<std::string, uint32_t> m_cacheByPath;
    size_t                                m_cacheLimit{0};
    size_t                                m_cachedBytes{0};
    uint32_t                              m_totalOpened{0};
    uint32_t                              m_memFileCount{0};
    CIDPool                               m_idPool;
    int32_t                               m_initialized{0};
};
