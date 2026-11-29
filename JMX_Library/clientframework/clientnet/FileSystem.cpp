// Native File: JMX_Library/NetEngine/FileSystem.cpp
// RTTI Classes: IFile, CFileMem, CFileLegacy, CFileMM, CFileSystem
// VAs: 0x004B4DC0..0x004B7800

#include "FileSystem.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

namespace {

// VA: 0x004BEA10 (path lowercase normalization)
std::string NormalizeLower(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return out;
}

CFileSystem* g_pFileSystem = nullptr; // VA: 0x0115E9BC

} // namespace

// VA: 0x004B4E50
IFile::~IFile() {
    ClearUsers();
}

// VA: 0x004B5170
void IFile::ClearUsers() {
    CAutoLock guard(m_cs);
    m_userCursors.clear();
    m_userCount = 0;
    m_mode      = -1;
    m_size      = 0;
    m_fileId    = 0;
    m_path.clear();
}

// VA: 0x004B52F0
int32_t IFile::RemoveUserContext(uint32_t userId) {
    CAutoLock guard(m_cs);
    m_userCursors.erase(userId);
    m_userCount = static_cast<int32_t>(m_userCursors.size());
    return m_userCount;
}

// VA: 0x004B5470
int32_t IFile::AddUserContext(uint32_t userId) {
    CAutoLock guard(m_cs);
    auto [it, inserted] = m_userCursors.emplace(userId, 0);
    if (!inserted) {
        return -1;
    }
    m_userCount = static_cast<int32_t>(m_userCursors.size());
    return 0;
}

// Copies the backing bytes of an in-memory file under the file lock. The
// transfer manager frees or replaces that buffer from another thread, so a
// decoder that walks the raw pointer can read memory that is already gone; a
// snapshot keeps the decoder on its own storage.
bool IFile::CopyBacking(std::vector<uint8_t>& out) {
    CAutoLock guard(m_cs);
    if (GetFileKind() != 0 || m_size == 0) {
        return false;
    }
    const auto* bytes = static_cast<const uint8_t*>(GetBackingPointer());
    if (!bytes) {
        return false;
    }
    out.assign(bytes, bytes + m_size);
    return true;
}

// VA: 0x004B55D0
size_t* IFile::FindUserCursor(uint32_t userId) {
    CAutoLock guard(m_cs);
    auto it = m_userCursors.find(userId);
    return (it != m_userCursors.end()) ? &it->second : nullptr;
}

// VA: 0x004B5390
uint32_t IFile::RemainingBytes(const size_t* cursor) {
    CAutoLock guard(m_cs);
    if (!cursor || m_size <= *cursor) {
        return 0;
    }
    return static_cast<uint32_t>(m_size - *cursor);
}

// VA: 0x004B58D0
int32_t IFile::PrepareOpen(const std::string& path, size_t size, uint32_t initialUserId) {
    CAutoLock guard(m_cs);
    const int32_t reqMode = (size != 0) ? 1 : 0;
    if (IsValid()) {
        if (m_mode == 1 && initialUserId) {
            return -10;
        }
        if (m_mode != reqMode) {
            return -11;
        }
        if (FindUserCursor(initialUserId)) {
            return -1;
        }
    } else {
        m_mode = reqMode;
        m_path = NormalizeLower(path);
    }
    return 0;
}

// VA: 0x004B5A30
uint32_t IFile::ReadChunk(uint32_t userId, void* dst, uint32_t maxBytes) {
    if (maxBytes == 0 || !dst) {
        return 0;
    }
    CAutoLock guard(m_cs);
    size_t*   cursor = FindUserCursor(userId);
    if (!cursor) {
        return 0;
    }
    const uint32_t remain = RemainingBytes(cursor);
    if (remain == 0) {
        return 0;
    }
    const uint32_t chunkCap = (maxBytes >= 4090u) ? 4090u : maxBytes;
    const uint32_t toRead   = (remain < chunkCap) ? remain : chunkCap;
    const uint32_t readLen  = ReadRaw(cursor, dst, toRead);
    *cursor += readLen;
    return readLen;
}

// VA: 0x004B5B70
uint32_t IFile::Write(uint32_t userId, const void* src, uint32_t bytes) {
    if (bytes == 0 || !src) {
        return 0;
    }
    CAutoLock guard(m_cs);
    size_t*   cursor = FindUserCursor(userId);
    if (!cursor) {
        return 0;
    }
    const uint32_t remain = RemainingBytes(cursor);
    if (remain == 0) {
        return 0;
    }
    const uint32_t toWrite = (bytes > remain) ? remain : bytes;
    const uint32_t written = WriteRaw(cursor, src, toWrite);
    *cursor += written;
    return written;
}

// VA: 0x004B5CB0
int32_t IFile::Seek(uint32_t userId, size_t offset) {
    CAutoLock guard(m_cs);
    size_t*   cursor = FindUserCursor(userId);
    if (!cursor) {
        return -6;
    }
    *cursor = (offset <= m_size) ? offset : m_size;
    return 0;
}

// VA: 0x004B4F80
bool IFile::HasActiveUsers() noexcept {
    CAutoLock guard(m_cs);
    return !m_userCursors.empty();
}

// VA: 0x004B5E00 / 0x004B5E20
CFileMem::~CFileMem() {
    Close();
}

// VA: 0x004B5F90
uint32_t CFileMem::ReadRaw(size_t* cursor, void* dst, uint32_t bytes) {
    if (!m_buffer || !cursor || !dst || *cursor >= m_size) {
        return 0;
    }
    const size_t avail = m_size - *cursor;
    const size_t n     = (bytes > avail) ? avail : bytes;
    std::memcpy(dst, static_cast<const uint8_t*>(m_buffer) + *cursor, n);
    return static_cast<uint32_t>(n);
}

// VA: 0x004B5FE0
uint32_t CFileMem::WriteRaw(size_t* cursor, const void* src, uint32_t bytes) {
    if (!m_buffer || !cursor || !src || *cursor >= m_size) {
        return 0;
    }
    const size_t avail = m_size - *cursor;
    const size_t n     = (bytes > avail) ? avail : bytes;
    std::memcpy(static_cast<uint8_t*>(m_buffer) + *cursor, src, n);
    return static_cast<uint32_t>(n);
}

// VA: 0x004B5E80
int32_t CFileMem::Close() {
    CAutoLock guard(m_cs);
    if (m_buffer) {
        std::free(m_buffer);
        m_buffer = nullptr;
    }
    ClearUsers();
    return 1;
}

// VA: 0x004B5EC0
int32_t CFileMem::PrepareOpen(const std::string& path, size_t size, uint32_t initialUserId) {
    CAutoLock     guard(m_cs);
    const int32_t rc = IFile::PrepareOpen(path, size, initialUserId);
    if (rc != 0) {
        return rc;
    }
    if (initialUserId != 0) {
        if (m_buffer) {
            std::free(m_buffer);
            m_buffer = nullptr;
        }
        m_size   = size;
        m_buffer = std::malloc(size);
        if (!m_buffer) {
            return -1;
        }
    }
    return AddUserContext(initialUserId);
}

// VA: 0x004B50B0
int32_t CFileMem::SetBackingBuffer(void* buf, size_t size) {
    CAutoLock guard(m_cs);
    if (m_buffer && m_buffer != buf) {
        std::free(m_buffer);
    }
    m_buffer = buf;
    m_size   = size;
    return 1;
}

// VA: 0x004B60A0 / 0x004B60C0
CFileLegacy::~CFileLegacy() {
    Close();
}

// VA: 0x004B64D0
uint32_t CFileLegacy::ReadRaw(size_t* cursor, void* dst, uint32_t bytes) {
    if (m_hFile == INVALID_HANDLE_VALUE || !cursor || !dst || bytes == 0) {
        return 0;
    }
    LARGE_INTEGER dist{};
    dist.QuadPart = static_cast<LONGLONG>(*cursor);
    SetFilePointerEx(m_hFile, dist, nullptr, FILE_BEGIN);
    DWORD readBytes = 0;
    ReadFile(m_hFile, dst, bytes, &readBytes, nullptr);
    return readBytes;
}

// VA: 0x004B6530
uint32_t CFileLegacy::WriteRaw(size_t* cursor, const void* src, uint32_t bytes) {
    if (m_hFile == INVALID_HANDLE_VALUE || !cursor || !src || bytes == 0) {
        return 0;
    }
    LARGE_INTEGER dist{};
    dist.QuadPart = static_cast<LONGLONG>(*cursor);
    SetFilePointerEx(m_hFile, dist, nullptr, FILE_BEGIN);
    DWORD written = 0;
    return WriteFile(m_hFile, src, bytes, &written, nullptr) ? written : 0;
}

// VA: 0x004B6120
int32_t CFileLegacy::Close() {
    CAutoLock guard(m_cs);
    Flush();
    if (m_hFile != INVALID_HANDLE_VALUE) {
        CloseHandle(m_hFile);
        m_hFile = INVALID_HANDLE_VALUE;
    }
    ClearUsers();
    return 1;
}

// VA: 0x004B61E0
int32_t CFileLegacy::Flush() {
    CAutoLock guard(m_cs);
    if (IsValid() && m_mode == 1) {
        return FlushFileBuffers(m_hFile) ? 1 : 0;
    }
    return 1;
}

// VA: 0x004B62D0
int32_t CFileLegacy::PrepareOpen(const std::string& path, size_t size, uint32_t initialUserId) {
    CAutoLock     guard(m_cs);
    const int32_t rc = IFile::PrepareOpen(path, size, initialUserId);
    if (rc != 0) {
        return rc;
    }
    if (IsValid()) {
        return AddUserContext(initialUserId);
    }

    const DWORD access = (m_mode == 1) ? GENERIC_WRITE : GENERIC_READ;
    const DWORD disp   = (m_mode == 1) ? CREATE_ALWAYS : OPEN_EXISTING;
    const DWORD flags  = (m_mode == 1) ? FILE_ATTRIBUTE_NORMAL : FILE_FLAG_SEQUENTIAL_SCAN;
    m_hFile = CreateFileA(path.c_str(), access, FILE_SHARE_READ, nullptr, disp, flags, nullptr);
    if (m_hFile == INVALID_HANDLE_VALUE) {
        return -13;
    }

    if (m_mode == 1) {
        m_size = size;
        LARGE_INTEGER dist{};
        dist.QuadPart = static_cast<LONGLONG>(size);
        SetFilePointerEx(m_hFile, dist, nullptr, FILE_BEGIN);
        SetEndOfFile(m_hFile);
        dist.QuadPart = 0;
        SetFilePointerEx(m_hFile, dist, nullptr, FILE_BEGIN);
    } else {
        const DWORD fsz = ::GetFileSize(m_hFile, nullptr);
        m_size          = fsz;
        if (fsz == 0 || fsz == INVALID_FILE_SIZE) {
            CloseHandle(m_hFile);
            m_hFile = INVALID_HANDLE_VALUE;
            return -3;
        }
    }
    return AddUserContext(initialUserId);
}

// VA: 0x004B65D0 / 0x004B65F0
CFileMM::~CFileMM() {
    Close();
}

// VA: 0x004B6A10
uint32_t CFileMM::ReadRaw(size_t* cursor, void* dst, uint32_t bytes) {
    if (!m_view || !cursor || !dst || *cursor >= m_size) {
        return 0;
    }
    const size_t avail = m_size - *cursor;
    const size_t n     = (bytes > avail) ? avail : bytes;
    std::memcpy(dst, static_cast<const uint8_t*>(m_view) + *cursor, n);
    return static_cast<uint32_t>(n);
}

// VA: 0x004B6A60
uint32_t CFileMM::WriteRaw(size_t* cursor, const void* src, uint32_t bytes) {
    if (!m_view || !cursor || !src || *cursor >= m_size) {
        return 0;
    }
    const size_t avail = m_size - *cursor;
    const size_t n     = (bytes > avail) ? avail : bytes;
    std::memcpy(static_cast<uint8_t*>(m_view) + *cursor, src, n);
    return static_cast<uint32_t>(n);
}

// VA: 0x004B6650
int32_t CFileMM::Close() {
    CAutoLock guard(m_cs);
    Flush();
    if (m_view) {
        UnmapViewOfFile(m_view);
        m_view = nullptr;
    }
    if (m_hMapping) {
        CloseHandle(m_hMapping);
        m_hMapping = nullptr;
    }
    if (m_hFile != INVALID_HANDLE_VALUE) {
        CloseHandle(m_hFile);
        m_hFile = INVALID_HANDLE_VALUE;
    }
    ClearUsers();
    return 1;
}

// VA: 0x004B6730
int32_t CFileMM::Flush() {
    CAutoLock guard(m_cs);
    if (m_view && m_mode == 1) {
        return FlushViewOfFile(m_view, 0) ? 1 : 0;
    }
    return 1;
}

// VA: 0x004B6810
int32_t CFileMM::PrepareOpen(const std::string& path, size_t size, uint32_t initialUserId) {
    CAutoLock     guard(m_cs);
    const int32_t rc = IFile::PrepareOpen(path, size, initialUserId);
    if (rc != 0) {
        return rc;
    }
    if (IsValid()) {
        return AddUserContext(initialUserId);
    }

    const DWORD access    = (m_mode == 1) ? (GENERIC_READ | GENERIC_WRITE) : GENERIC_READ;
    const DWORD protect   = (m_mode == 1) ? PAGE_READWRITE : PAGE_READONLY;
    const DWORD mapAccess = (m_mode == 1) ? FILE_MAP_WRITE : FILE_MAP_READ;
    const DWORD flags     = (m_mode == 1) ? FILE_ATTRIBUTE_NORMAL : FILE_FLAG_SEQUENTIAL_SCAN;

    m_hFile = CreateFileA(path.c_str(), access, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, flags, nullptr);
    if (m_hFile == INVALID_HANDLE_VALUE) {
        return -13;
    }
    if (m_mode == 1) {
        m_size = size;
    } else {
        const DWORD fsz = ::GetFileSize(m_hFile, nullptr);
        m_size          = fsz;
        if (fsz == 0 || fsz == INVALID_FILE_SIZE) {
            CloseHandle(m_hFile);
            m_hFile = INVALID_HANDLE_VALUE;
            return -3;
        }
    }
    m_hMapping = CreateFileMappingA(m_hFile, nullptr, protect, 0, static_cast<DWORD>(m_size), nullptr);
    if (!m_hMapping) {
        CloseHandle(m_hFile);
        m_hFile = INVALID_HANDLE_VALUE;
        return -4;
    }
    m_view = MapViewOfFile(m_hMapping, mapAccess, 0, 0, 0);
    if (!m_view) {
        CloseHandle(m_hMapping);
        CloseHandle(m_hFile);
        m_hMapping = nullptr;
        m_hFile    = INVALID_HANDLE_VALUE;
        return -5;
    }
    return AddUserContext(initialUserId);
}

// VA: 0x004B6BA0
CFileSystem::CFileSystem() {
    g_pFileSystem = this;
}

// VA: 0x004B6B60 / 0x004B6C20
CFileSystem::~CFileSystem() {
    Shutdown();
    if (g_pFileSystem == this) {
        g_pFileSystem = nullptr;
    }
}

// VA: 0x004B6F00
bool CFileSystem::Initialize(size_t cacheLimitBytes) noexcept {
    CAutoLock guard(m_cs);
    m_cacheLimit  = cacheLimitBytes;
    m_initialized = 1;
    return true;
}

// VA: 0x004B6CD0
void CFileSystem::Shutdown() {
    CAutoLock guard(m_cs);
    for (auto& [id, file] : m_filesById) {
        if (file) {
            delete file;
        }
    }
    m_filesById.clear();
    m_cacheByPath.clear();
    m_cacheLimit   = 0;
    m_cachedBytes  = 0;
    m_totalOpened  = 0;
    m_memFileCount = 0;
    m_initialized  = 0;
}

// VA: 0x004B7800
IFile* CFileSystem::FindOrCreateFile(uint32_t* outFileId, const std::string& normPath, int32_t kind) {
    *outFileId = 0;
    auto itCache = m_cacheByPath.find(normPath);
    if (itCache != m_cacheByPath.end()) {
        *outFileId = itCache->second;
        auto itFile = m_filesById.find(*outFileId);
        return (itFile != m_filesById.end()) ? itFile->second : nullptr;
    }
    switch (kind) {
        case 0: return new CFileMem();
        case 1: return new CFileLegacy();
        case 2: return new CFileMM();
        default: return nullptr;
    }
}

// VA: 0x004B74A0
uint32_t CFileSystem::RegisterFile(IFile* file) {
    const uint32_t fid = m_idPool.AcquireID();
    file->SetFileID(fid);
    m_filesById[fid] = file;
    if (file->GetFileKind() == 2 && file->GetOpenMode() == 0 && m_cacheLimit > 0) {
        size_t totalBytes = file->GetFileSize() + m_cachedBytes;
        while (totalBytes >= m_cacheLimit) {
            const size_t freed = EvictOneUnused();
            if (freed == 0 || totalBytes < freed) {
                break;
            }
            totalBytes -= freed;
        }
        m_cachedBytes = totalBytes;
        m_cacheByPath[file->GetNormalizedPath()] = fid;
    }
    return fid;
}

// VA: 0x004B6F30
int32_t CFileSystem::OpenFile(int32_t kind, std::string& path, size_t size, uint32_t userId, uint32_t* outFileId) {
    if (kind == -1 || !outFileId) {
        return 0;
    }
    CAutoLock   guard(m_cs);
    std::string normPath = NormalizeLower(path);
    path = normPath;

    uint32_t fid  = 0;
    IFile*   file = FindOrCreateFile(&fid, normPath, kind);
    if (!file) {
        *outFileId = 0;
        return -19;
    }
    if (file->GetFileKind() != kind) {
        *outFileId = 0;
        return -14;
    }

    const int32_t rc = file->PrepareOpen(normPath, size, userId);
    if (rc != 0) {
        if (file->GetFileID() == 0) {
            delete file;
        }
        *outFileId = 0;
        return rc;
    }

    if (file->GetFileKind() == 0) {
        ++m_memFileCount;
    }
    *outFileId = file->GetFileID();
    if (*outFileId == 0) {
        *outFileId = RegisterFile(file);
        if (*outFileId == 0) {
            if (file->GetFileID() == 0) {
                delete file;
            }
            return -18;
        }
    }
    ++m_totalOpened;
    return 0;
}

// VA: 0x004B7200
int32_t CFileSystem::CloseFile(uint32_t fileId, uint32_t userId) {
    CAutoLock guard(m_cs);
    auto      it = m_filesById.find(fileId);
    if (it == m_filesById.end()) {
        return 0;
    }
    IFile*        file   = it->second;
    const int32_t remain = file->RemoveUserContext(userId);
    if (m_totalOpened > 0) {
        --m_totalOpened;
    }
    if (remain == 0 && (m_cacheLimit == 0 || file->GetOpenMode() == 1)) {
        m_filesById.erase(it);
        EvictFile(file);
    }
    return remain;
}

// VA: 0x004B7370
IFile* CFileSystem::GetFile(uint32_t fileId) {
    CAutoLock guard(m_cs);
    auto      it = m_filesById.find(fileId);
    return (it != m_filesById.end()) ? it->second : nullptr;
}

// VA: 0x004B76E0
void CFileSystem::EvictFile(IFile* file) {
    if (!file) {
        return;
    }
    const auto it = m_cacheByPath.find(file->GetNormalizedPath());
    if (it != m_cacheByPath.end() && it->second == file->GetFileID()) {
        m_cacheByPath.erase(it);
    }
    if (file->GetFileID() != 0) {
        m_idPool.ReleaseID(file->GetFileID());
    }
    delete file;
}

// VA: 0x004B7660
size_t CFileSystem::EvictOneUnused() {
    for (auto it = m_filesById.begin(); it != m_filesById.end(); ++it) {
        IFile* file = it->second;
        if (file && !file->HasActiveUsers()) {
            const size_t sz = file->GetFileSize();
            m_filesById.erase(it);
            EvictFile(file);
            return sz;
        }
    }
    return 0;
}

// VA: 0x0049F750
void CFileSystem::QueryStats(
    uint32_t& openTotal, uint32_t& memCount, uint32_t& cachedCount, uint32_t& activeCacheIds, float& loadRatio) {
    CAutoLock guard(m_cs);
    openTotal      = m_totalOpened;
    memCount       = m_memFileCount;
    cachedCount    = static_cast<uint32_t>(m_cacheByPath.size());
    activeCacheIds = static_cast<uint32_t>(m_filesById.size());
    loadRatio      = (m_cacheLimit > 0) ? (static_cast<float>(m_cachedBytes) / static_cast<float>(m_cacheLimit)) : 0.0f;
}
