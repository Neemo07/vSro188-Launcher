#include "GFXFileManager/CWFileManager.hpp"
#include "GFXFileManager/CJArchiveFm.hpp"
#include "GFXFileManager/GFXFileManagerAPI.hpp"
#include "GFXFileManager/JMDataSafe/CStringProcess.hpp"
#include "InternalShared.hpp"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <type_traits>

namespace {

#ifdef _WIN32
void FillFindFileDataFromWin32(gfx::fm::SFindFileData& out, const WIN32_FIND_DATAA& wfd) noexcept {
    out = {};
    out.creationTime  = wfd.ftCreationTime;
    out.lastWriteTime = wfd.ftLastWriteTime;
    out.entryPosition = 0;
    out.fileSizeLow   = wfd.nFileSizeLow;
    out.entryType     = (wfd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 2;
    std::snprintf(out.fileName, sizeof(out.fileName), "%s", wfd.cFileName);
    static_assert(std::is_trivially_copyable_v<WIN32_FIND_DATAA>);
    static_assert(sizeof(WIN32_FIND_DATAA) == sizeof(out.win32FindDataRaw),
                  "WIN32_FIND_DATAA size must match SFindFileData::win32FindDataRaw");
    std::memcpy(out.win32FindDataRaw, &wfd, sizeof(wfd));
}
#endif

} // namespace
// Error texts of the vendor Win32 backend (CP949 bytes kept byte for byte).
// 0x10032884: "invalid file object."
static const char s_szInvalidFileObject[] =
    "\xC0\xAF\xC8\xBF\xC7\xCF\xC1\xF6 \xBE\xCA\xC0\xBA \xC6\xC4\xC0\xCF \xB0\xB4\xC3\xBC "
    "\xC0\xCC\xB4\xD9.";
// 0x10032C5C: "changing the folder failed."
static const char s_szFolderChangeFailed[] = "\xC6\xFA\xB4\xF5 \xBA\xAF\xB0\xE6 \xBD\xC7\xC6\xD0.";
// 0x10032D54: "opening the file failed."
static const char s_szFileOpenFailed[] = "\xC6\xC4\xC0\xCF \xBF\xAD\xB1\xE2 \xBD\xC7\xC6\xD0.";



CWFileManager::CWFileManager() = default;

CWFileManager::~CWFileManager() {
    CloseContainer();
}

std::string CWFileManager::ResolveFullPath(const char* path) const {
    if (!path || path[0] == '\0') return m_currentDir;
    std::filesystem::path p(path);
    if (p.is_absolute()) {
        return p.string();
    }
    if (!m_currentDir.empty()) {
        return (std::filesystem::path(m_currentDir) / p).string();
    }
    if (!m_rootDir.empty()) {
        return (std::filesystem::path(m_rootDir) / p).string();
    }
    return p.string();
}

int32_t CWFileManager::Mode() {
    return static_cast<int32_t>(gfx::fm::FileManagerMode::Win32);
}

void CWFileManager::ReportError(const char* text, const char* callbackContext, const char* boxCaption) {
    if (!m_errorHandler || !m_errorHandler(1, text, callbackContext ? callbackContext : "false")) {
#ifdef _WIN32
        ::MessageBoxA(m_hwnd, text, boxCaption ? boxCaption : "", 0);
#endif
    }
}

void CWFileManager::ReportOpenFailure(const char* debugName, const char* name) {
    char szDebug[512]{};
    std::snprintf(szDebug, sizeof(szDebug), "FM File(%s)\n", debugName);
#ifdef _WIN32
    ::OutputDebugStringA(szDebug);
#endif
    m_lastName = name ? name : "";
}

int32_t CWFileManager::ConfigSet(int32_t type, int32_t value) {
    std::scoped_lock lock(m_mutex);
    if (type == static_cast<int32_t>(gfx::fm::ConfigOption::CacheMode)) {
        m_configValue = value;
        return 1;
    }
    if (type == static_cast<int32_t>(gfx::fm::ConfigOption::CheckNameCase)) {
        m_checkNameFlag = (value != 0);
        return 0;
    }
    return 0;
}

int32_t CWFileManager::ConfigGet(int32_t type, int32_t* pValue) {
    if (!pValue) return 0;
    std::scoped_lock lock(m_mutex);
    if (type == static_cast<int32_t>(gfx::fm::ConfigOption::CacheMode)) {
        *pValue = m_configValue;
        return 1;
    }
    if (type == static_cast<int32_t>(gfx::fm::ConfigOption::EncryptionFlag)) {
        *pValue = 0;
        return 1;
    }
    return 0;
}

int32_t CWFileManager::CreateContainer(const char* filename, const char* /*password*/, int32_t /*flags*/) {
    std::scoped_lock lock(m_mutex);
    CloseContainer();
    if (!filename || filename[0] == '\0') return 0;
    std::error_code ec;
    std::filesystem::create_directories(filename, ec);
    m_rootDir       = filename;
    m_currentDir    = filename;
    m_containerOpen = true;
    m_sharedSlot    = gfx::fm::detail::AcquireSharedSlot(static_cast<uint32_t>(Mode()), "Win32", filename);
    return 1;
}

int32_t CWFileManager::OpenContainer(const char* filename, const char* /*password*/, int32_t /*flags*/) {
    std::scoped_lock lock(m_mutex);
    CloseContainer();
    if (!filename || filename[0] == '\0') return 0;
    m_rootDir       = filename;
    m_currentDir    = filename;
    m_containerOpen = true;
    m_sharedSlot    = gfx::fm::detail::AcquireSharedSlot(static_cast<uint32_t>(Mode()), "Win32", filename);
    return 1;
}

int32_t CWFileManager::CloseContainer() {
    std::scoped_lock lock(m_mutex);
    CloseAllFiles();
    if (m_sharedSlot >= 0) {
        gfx::fm::detail::ReleaseSharedSlot(m_sharedSlot);
        m_sharedSlot = -1;
    }
    m_rootDir.clear();
    m_currentDir.clear();
    m_containerOpen = false;
    return 1;
}

int32_t CWFileManager::IsOpenContainer() {
    std::scoped_lock lock(m_mutex);
    return m_containerOpen ? 1 : 0;
}

int32_t CWFileManager::CloseAllFiles() {
    std::scoped_lock lock(m_mutex);
    for (auto& [id, f] : m_openFiles) {
#ifdef _WIN32
        if (f->osHandle != INVALID_HANDLE_VALUE) {
            CloseHandle(f->osHandle);
            f->osHandle = INVALID_HANDLE_VALUE;
        }
#else
        if (f->osHandle) {
            std::fclose(static_cast<FILE*>(f->osHandle));
            f->osHandle = nullptr;
        }
#endif
    }
    m_openFiles.clear();
    gfx::fm::detail::UpdateSharedSlotCount(m_sharedSlot, 0);
    return 1;
}

int32_t CWFileManager::MainFileHandleCount() {
    std::scoped_lock lock(m_mutex);
    return static_cast<int32_t>(m_openFiles.size());
}

int32_t CWFileManager::OpenByEntry(const gfx::fm::SFindFileData* /*entry*/) { return -1; }

int32_t CWFileManager::OpenArchive(CJArchiveFm* archive, const char* filename, uint32_t access, uint32_t flags) {
    if (!archive) return 0;
    archive->m_bOwnHandle = 1;
    archive->m_pFM        = this;
    archive->m_bWriteMode = ((access >> 30) & 1u) != 0 ? 1 : 0;
    archive->m_hFile      = Open(filename, access, flags);
    archive->m_pBufCur    = archive->m_bWriteMode ? archive->m_buffer : archive->m_pBufEnd;
    return (archive->m_hFile != -1) ? 1 : 0;
}

int32_t CWFileManager::Open(const char* filename, uint32_t access, uint32_t /*flags*/) {
    std::scoped_lock lock(m_mutex);
    if (!filename) return -1;
    const std::string full = ResolveFullPath(filename);

    // Reference Open refusals: upper-case names in lower-case mode, and a
    // doubled backslash past the start of the built path.
    if (m_checkNameFlag) {
        for (const char* p = filename; *p != '\0'; ++p) {
            if (*p >= 'A' && *p <= 'Z') {
                ReportOpenFailure(full.c_str(), filename);
                return -1;
            }
        }
    }
    for (size_t i = 1; i < full.size(); ++i) {
        if (full[i] == '\\' && full[i + 1] == '\\') {
            ReportOpenFailure(full.c_str(), filename);
            return -1;
        }
    }

    auto f = std::make_unique<CFMFile>();
#ifdef _WIN32
    DWORD disp = OPEN_EXISTING;
    DWORD share = FILE_SHARE_READ;
    if (access == GENERIC_WRITE) {
        disp = CREATE_ALWAYS;
        share = 0;
    } else if (access == (GENERIC_READ | GENERIC_WRITE)) {
        disp = OPEN_ALWAYS;
        share = 0;
    }
    f->osHandle = CreateFileA(
        full.c_str(),
        access ? access : GENERIC_READ,
        share,
        nullptr,
        disp,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (f->osHandle == INVALID_HANDLE_VALUE) {
        // Only the first failure of a name is reported (debug output, no box).
        if (m_missingFiles.insert(filename).second) {
            ReportOpenFailure(filename, filename);
        }
        return -1;
    }
#else
    const bool writable = (access & 0x40000000u) != 0;
    f->osHandle = std::fopen(full.c_str(), (access == 0x40000000u) ? "w+b" : (writable ? "r+b" : "rb"));
    if (!f->osHandle) {
        if (m_missingFiles.insert(filename).second) {
            ReportOpenFailure(filename, filename);
        }
        return -1;
    }
#endif
    f->handleId   = m_nextHandleId++;
    f->filePath   = full;
    f->accessMode = access;
    const int32_t id = f->handleId;
    m_openFiles.emplace(id, std::move(f));
    gfx::fm::detail::UpdateSharedSlotCount(m_sharedSlot, static_cast<uint32_t>(m_openFiles.size()));
    return id;
}

int32_t CWFileManager::Lock()   { return -1; }
int32_t CWFileManager::Unlock() { return 0; }

int32_t CWFileManager::CreateArchive(CJArchiveFm* archive, const char* filename, uint32_t flags) {
    if (!archive) return 0;
    archive->m_bOwnHandle = 1;
    archive->m_pFM        = this;
    archive->m_bWriteMode = 1;
    archive->m_hFile      = Create(filename, flags);
    archive->m_pBufCur    = archive->m_buffer;
    return (archive->m_hFile != -1) ? 1 : 0;
}

int32_t CWFileManager::Create(const char* filename, uint32_t flags) {
    if (!filename) return -1;
    std::error_code ec;
    const std::filesystem::path parent = std::filesystem::path(ResolveFullPath(filename)).parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
    }
    return Open(filename, 0x40000000u, flags);
}

int32_t CWFileManager::Delete(const char* filename) {
    (void)filename;
    return 0;
}

int32_t CWFileManager::Close(int32_t hFile) {
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szInvalidFileObject, "false", m_lastName.c_str());
        return 0;
    }
#ifdef _WIN32
    if (it->second->osHandle != INVALID_HANDLE_VALUE) {
        CloseHandle(it->second->osHandle);
    }
#else
    if (it->second->osHandle) {
        std::fclose(static_cast<FILE*>(it->second->osHandle));
    }
#endif
    m_openFiles.erase(it);
    gfx::fm::detail::UpdateSharedSlotCount(m_sharedSlot, static_cast<uint32_t>(m_openFiles.size()));
    return 1;
}

int32_t CWFileManager::Read(int32_t hFile, void* buffer, uint32_t bytesToRead, uint32_t* bytesRead) {
    std::scoped_lock lock(m_mutex);
    if (bytesRead) *bytesRead = 0;
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szInvalidFileObject, "false", m_lastName.c_str());
        return 0;
    }
    if (!buffer) return 0;
#ifdef _WIN32
    DWORD read = 0;
    const BOOL ok = ReadFile(it->second->osHandle, buffer, bytesToRead, &read, nullptr);
    if (bytesRead) *bytesRead = read;
    return ok ? 1 : 0;
#else
    const size_t n = std::fread(buffer, 1, bytesToRead, static_cast<FILE*>(it->second->osHandle));
    if (bytesRead) *bytesRead = static_cast<uint32_t>(n);
    return 1;
#endif
}

int32_t CWFileManager::Write(int32_t hFile, const void* buffer, uint32_t bytesToWrite, uint32_t* bytesWritten) {
    std::scoped_lock lock(m_mutex);
    if (bytesWritten) *bytesWritten = 0;
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szInvalidFileObject, "false", m_lastName.c_str());
        return 0;
    }
    if (!buffer) return 0;
#ifdef _WIN32
    DWORD written = 0;
    const BOOL ok = WriteFile(it->second->osHandle, buffer, bytesToWrite, &written, nullptr);
    if (bytesWritten) *bytesWritten = written;
    return ok ? 1 : 0;
#else
    const size_t n = std::fwrite(buffer, 1, bytesToWrite, static_cast<FILE*>(it->second->osHandle));
    if (bytesWritten) *bytesWritten = static_cast<uint32_t>(n);
    return (n == bytesToWrite) ? 1 : 0;
#endif
}

char* CWFileManager::CmdLinePath() { return gfx::fm::detail::GetCmdLinePathBuffer(); }
char* CWFileManager::CmdLineExe()  { return gfx::fm::detail::GetCmdLineExeBuffer(); }

uint64_t* CWFileManager::GetDirPosition(uint64_t* outPos) {
    if (outPos) *outPos = 0;
    return outPos;
}

int32_t CWFileManager::SetDirPosition(uint64_t /*pos*/) {
    return 0;
}

int32_t CWFileManager::DirectoryCreate(const char* name) {
    if (!name) return 0;
    std::error_code ec;
    return std::filesystem::create_directories(ResolveFullPath(name), ec) ? 1 : 0;
}

int32_t CWFileManager::DirectoryRemove(const char* name) {
    if (!name) return 0;
    std::error_code ec;
    return std::filesystem::remove(ResolveFullPath(name), ec) ? 1 : 0;
}

int32_t CWFileManager::ResetDirectory() {
    std::scoped_lock lock(m_mutex);
    m_currentDir = m_rootDir;
    return 1;
}

int32_t CWFileManager::SetDirectory(const char* dir) {
    std::scoped_lock lock(m_mutex);
    if (!dir) return 0;
    if (dir[0] == '\0') return 1;
    const std::string target = ResolveFullPath(dir);
    std::error_code ec;
    if (!std::filesystem::is_directory(target, ec)) {
        ReportError(s_szFolderChangeFailed, "0", "");
        return 0;
    }
    m_currentDir = target;
    return 1;
}

int32_t CWFileManager::GetCurrentPath(int32_t bufSize, char* outBuf) {
    if (!outBuf || bufSize <= 0) return 0;
    std::scoped_lock lock(m_mutex);
    std::snprintf(outBuf, static_cast<size_t>(bufSize), "%s", m_currentDir.c_str());
    return static_cast<int32_t>(std::strlen(outBuf));
}

int32_t CWFileManager::GetContainerFilename(char* outBuf) {
    if (!outBuf) return 0;
    std::scoped_lock lock(m_mutex);
    std::snprintf(outBuf, 260, "%s", m_rootDir.c_str());
    return 1;
}

void* CWFileManager::FindFirstFile(void* searchHandle, const char* pattern, gfx::fm::SFindFileData* outData) {
    if (!outData) return nullptr;
    if (searchHandle) {
        *static_cast<uint8_t*>(searchHandle) = 0;
    }
#ifdef _WIN32
    const std::string full = ResolveFullPath(pattern ? pattern : "*");
    WIN32_FIND_DATAA wfd{};
    HANDLE h = ::FindFirstFileA(full.c_str(), &wfd);
    if (h == INVALID_HANDLE_VALUE) {
        return searchHandle ? searchHandle : nullptr;
    }
    FillFindFileDataFromWin32(*outData, wfd);
    if (searchHandle) {
        std::scoped_lock lock(m_mutex);
        auto* rawBytes = static_cast<uint8_t*>(searchHandle);
        rawBytes[0] = 1;
        // Original CW writes OS handle at +0x388 when space is available, tracked safely in m_callerSearches
        std::memcpy(rawBytes + 0x388, &h, sizeof(HANDLE));
        m_callerSearches[searchHandle] = true;
        return searchHandle;
    }
    return h;
#else
    (void)pattern;
    return searchHandle ? searchHandle : nullptr;
#endif
}

int32_t CWFileManager::FindNextFile(void* searchHandle, gfx::fm::SFindFileData* outData) {
    if (!searchHandle || !outData) return 0;
#ifdef _WIN32
    HANDLE h = INVALID_HANDLE_VALUE;
    bool callerOwned = false;
    {
        std::scoped_lock lock(m_mutex);
        if (m_callerSearches.contains(searchHandle)) {
            callerOwned = true;
            std::memcpy(&h, static_cast<const uint8_t*>(searchHandle) + 0x388, sizeof(HANDLE));
        } else {
            h = static_cast<HANDLE>(searchHandle);
        }
    }
    WIN32_FIND_DATAA wfd{};
    if (!::FindNextFileA(h, &wfd)) {
        if (callerOwned) {
            *static_cast<uint8_t*>(searchHandle) = 0;
        }
        return 0;
    }
    FillFindFileDataFromWin32(*outData, wfd);
    return 1;
#else
    return 0;
#endif
}

int32_t CWFileManager::FindClose(void* searchHandle) {
    if (!searchHandle) return 0;
#ifdef _WIN32
    HANDLE h = static_cast<HANDLE>(searchHandle);
    {
        std::scoped_lock lock(m_mutex);
        auto it = m_callerSearches.find(searchHandle);
        if (it != m_callerSearches.end()) {
            std::memcpy(&h, static_cast<const uint8_t*>(searchHandle) + 0x388, sizeof(HANDLE));
            m_callerSearches.erase(it);
        }
    }
    if (h == INVALID_HANDLE_VALUE || h == nullptr) return 1;
    return ::FindClose(h) ? 1 : 0;
#else
    return 0;
#endif
}

int32_t CWFileManager::FileNameFromHandle(int32_t hFile, char* outBuf, size_t bufSize) {
    if (!outBuf || bufSize == 0) return 0;
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szInvalidFileObject, "false", m_lastName.c_str());
        return 0;
    }
    std::snprintf(outBuf, bufSize, "%s", it->second->filePath.c_str());
    return 1;
}

uint32_t CWFileManager::GetFileSize(int32_t hFile, uint32_t* highSize) {
    std::scoped_lock lock(m_mutex);
    if (highSize) *highSize = 0;
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szInvalidFileObject, "false", m_lastName.c_str());
        return 0xFFFFFFFFu;
    }
#ifdef _WIN32
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(it->second->osHandle, &sz)) return 0xFFFFFFFFu;
    if (highSize) *highSize = static_cast<uint32_t>(sz.HighPart);
    return static_cast<uint32_t>(sz.LowPart);
#else
    auto* fp = static_cast<FILE*>(it->second->osHandle);
    const off_t cur = ftello(fp);
    fseeko(fp, 0, SEEK_END);
    const off_t len = ftello(fp);
    fseeko(fp, cur, SEEK_SET);
    return static_cast<uint32_t>(len);
#endif
}

int32_t CWFileManager::GetFileTime(int32_t hFile, FILETIME* createTime, FILETIME* writeTime) {
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szInvalidFileObject, "false", m_lastName.c_str());
        return 0;
    }
#ifdef _WIN32
    return ::GetFileTime(it->second->osHandle, createTime, nullptr, writeTime) ? 1 : 0;
#else
    if (createTime) *createTime = {};
    if (writeTime)  *writeTime  = {};
    return 1;
#endif
}

int32_t CWFileManager::SetFileTime(int32_t hFile, const FILETIME* createTime, const FILETIME* writeTime) {
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szInvalidFileObject, "false", m_lastName.c_str());
        return 0;
    }
#ifdef _WIN32
    return ::SetFileTime(it->second->osHandle, createTime, nullptr, writeTime) ? 1 : 0;
#else
    (void)createTime;
    (void)writeTime;
    return 1;
#endif
}

uint32_t CWFileManager::Seek(int32_t hFile, int32_t distance, uint32_t moveMethod) {
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szInvalidFileObject, "false", m_lastName.c_str());
        return 0xFFFFFFFFu;
    }
#ifdef _WIN32
    LARGE_INTEGER li{};
    li.QuadPart = distance;
    LARGE_INTEGER newPos{};
    if (!SetFilePointerEx(it->second->osHandle, li, &newPos, moveMethod)) return 0xFFFFFFFFu;
    return static_cast<uint32_t>(newPos.LowPart);
#else
    const int origin = (moveMethod == 0) ? SEEK_SET : (moveMethod == 1 ? SEEK_CUR : SEEK_END);
    auto* fp = static_cast<FILE*>(it->second->osHandle);
    if (fseeko(fp, distance, origin) != 0) return 0xFFFFFFFFu;
    return static_cast<uint32_t>(ftello(fp));
#endif
}

HWND CWFileManager::GetHwnd() { return m_hwnd; }
void CWFileManager::SetHwnd(HWND hwnd) { m_hwnd = hwnd; }
void CWFileManager::RegisterErrorHandler(gfx::fm::ErrorHandlerFn cb) { m_errorHandler = cb; }

int32_t CWFileManager::ImportDirectory(const char* /*srcDir*/, const char* /*dstDir*/, const char* /*filter*/, int32_t /*flags*/) { return 0; }
int32_t CWFileManager::ImportFile(const char* /*srcDir*/, const char* /*dstDir*/, const char* /*name*/, int32_t /*flags*/) { return 0; }
int32_t CWFileManager::ExportDirectory(const char* /*srcDir*/, const char* /*dstDir*/, const char* /*filter*/, int32_t /*flags*/) { return 0; }
int32_t CWFileManager::ExportFile(const char* /*srcDir*/, const char* /*dstDir*/, const char* /*name*/, int32_t /*flags*/) { return 0; }

int32_t CWFileManager::FileExists(const char* name, int32_t /*flags*/) {
    if (!name) return -1;
    std::error_code ec;
    return std::filesystem::exists(ResolveFullPath(name), ec) ? 0 : -1;
}

int32_t CWFileManager::Update() { return 0; }

int32_t CWFileManager::GetContainerStatus(gfx::fm::SContainerStatus* outStatus) {
    (void)outStatus;
    return 0;
}

int32_t CWFileManager::SetVirtualPath(const char* path) {
    std::scoped_lock lock(m_mutex);
    if (path) {
        m_rootDir = path;
        m_currentDir = path;
        m_virtualPath = path;
    }
    return 1;
}

int32_t CWFileManager::PrepareIndex(int32_t /*flags*/) { return 0; }
int32_t CWFileManager::ReleaseIndex() { return 0; }
