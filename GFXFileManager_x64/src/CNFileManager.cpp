#include "GFXFileManager/CNFileManager.hpp"
#include "GFXFileManager/CJArchiveFm.hpp"
#include "GFXFileManager/GFXFileManagerAPI.hpp"
#include "InternalShared.hpp"

#include <cstdio>
#include <cstring>
#include <filesystem>

CNFileManager::CNFileManager() : m_dataSafe(std::make_unique<CDataSafeBody>()) {
    m_dataSafe->Initialize(this);
}

CNFileManager::~CNFileManager() {
    CloseContainer();
    if (m_dataSafe) {
        m_dataSafe->Release();
    }
}

void CNFileManager::OnDataSafeEvent(uint32_t /*eventCode*/, const void* /*payload*/, size_t /*size*/) {}

int32_t CNFileManager::Mode() {
    return static_cast<int32_t>(gfx::fm::FileManagerMode::Network);
}

int32_t CNFileManager::ConfigSet(int32_t type, int32_t value) {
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

int32_t CNFileManager::ConfigGet(int32_t type, int32_t* pValue) {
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

int32_t CNFileManager::CreateContainer(const char* filename, const char* password, int32_t flags) {
    return OpenContainer(filename, password, flags);
}

int32_t CNFileManager::OpenContainer(const char* filename, const char* /*password*/, int32_t /*flags*/) {
    std::scoped_lock lock(m_mutex);
    CloseContainer();
    if (!filename || filename[0] == '\0') return 0;

    m_workFolder = filename;
    m_currentDir = filename;
    m_dataSafe->SetWorkFolder("Project Name", filename);
    m_connected  = true;
    m_sharedSlot = gfx::fm::detail::AcquireSharedSlot(static_cast<uint32_t>(Mode()), "DataSafe", filename);
    return 1;
}

int32_t CNFileManager::CloseContainer() {
    std::scoped_lock lock(m_mutex);
    CloseAllFiles();
    if (m_sharedSlot >= 0) {
        gfx::fm::detail::ReleaseSharedSlot(m_sharedSlot);
        m_sharedSlot = -1;
    }
    if (m_dataSafe) {
        m_dataSafe->Disconnect();
    }
    m_connected = false;
    m_workFolder.clear();
    m_currentDir.clear();
    return 1;
}

int32_t CNFileManager::IsOpenContainer() {
    std::scoped_lock lock(m_mutex);
    return m_connected ? 1 : 0;
}

int32_t CNFileManager::CloseAllFiles() {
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

int32_t CNFileManager::MainFileHandleCount() {
    std::scoped_lock lock(m_mutex);
    return static_cast<int32_t>(m_openFiles.size());
}

int32_t CNFileManager::OpenByEntry(const gfx::fm::SFindFileData* /*entry*/) { return -1; }

int32_t CNFileManager::OpenArchive(CJArchiveFm* archive, const char* filename, uint32_t access, uint32_t flags) {
    if (!archive) return 0;
    archive->m_bOwnHandle = 1;
    archive->m_pFM        = this;
    archive->m_bWriteMode = ((access >> 30) & 1u) != 0 ? 1 : 0;
    archive->m_hFile      = Open(filename, access, flags);
    archive->m_pBufCur    = archive->m_bWriteMode ? archive->m_buffer : archive->m_pBufEnd;
    return (archive->m_hFile != -1) ? 1 : 0;
}

int32_t CNFileManager::Open(const char* filename, uint32_t access, uint32_t /*flags*/) {
    std::scoped_lock lock(m_mutex);
    if (!filename) return -1;
    if (m_dataSafe && m_dataSafe->IsConnected()) {
        m_dataSafe->SyncFile(filename);
    }
    const std::string full = m_currentDir.empty() ? std::string(filename) : (std::filesystem::path(m_currentDir) / filename).string();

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
    f->osHandle = CreateFileA(full.c_str(), access ? access : GENERIC_READ,
                              share, nullptr, disp,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f->osHandle == INVALID_HANDLE_VALUE) return -1;
#else
    f->osHandle = std::fopen(full.c_str(), (access == 0x40000000u) ? "w+b" : "rb");
    if (!f->osHandle) return -1;
#endif
    f->handleId   = m_nextHandleId++;
    f->filePath   = full;
    f->accessMode = access;
    const int32_t id = f->handleId;
    m_openFiles.emplace(id, std::move(f));
    gfx::fm::detail::UpdateSharedSlotCount(m_sharedSlot, static_cast<uint32_t>(m_openFiles.size()));
    return id;
}

int32_t CNFileManager::Lock()   { return -1; }
int32_t CNFileManager::Unlock() { return 0; }

int32_t CNFileManager::CreateArchive(CJArchiveFm* archive, const char* filename, uint32_t flags) {
    if (!archive) return 0;
    archive->m_bOwnHandle = 1;
    archive->m_pFM        = this;
    archive->m_bWriteMode = 1;
    archive->m_hFile      = Create(filename, flags);
    archive->m_pBufCur    = archive->m_buffer;
    return (archive->m_hFile != -1) ? 1 : 0;
}

int32_t CNFileManager::Create(const char* filename, uint32_t flags) {
    if (!filename) return -1;
    const std::string full = m_currentDir.empty() ? std::string(filename) : (std::filesystem::path(m_currentDir) / filename).string();
    std::error_code ec;
    const auto parent = std::filesystem::path(full).parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
    }
    return Open(filename, 0x40000000u, flags);
}

int32_t CNFileManager::Delete(const char* filename) {
    if (!filename) return 0;
    std::error_code ec;
    const std::string full = m_currentDir.empty() ? std::string(filename) : (std::filesystem::path(m_currentDir) / filename).string();
    return std::filesystem::remove(full, ec) ? 1 : 0;
}

int32_t CNFileManager::Close(int32_t hFile) {
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) return 0;
#ifdef _WIN32
    if (it->second->osHandle != INVALID_HANDLE_VALUE) CloseHandle(it->second->osHandle);
#else
    if (it->second->osHandle) std::fclose(static_cast<FILE*>(it->second->osHandle));
#endif
    m_openFiles.erase(it);
    gfx::fm::detail::UpdateSharedSlotCount(m_sharedSlot, static_cast<uint32_t>(m_openFiles.size()));
    return 1;
}

int32_t CNFileManager::Read(int32_t hFile, void* buffer, uint32_t bytesToRead, uint32_t* bytesRead) {
    std::scoped_lock lock(m_mutex);
    if (bytesRead) *bytesRead = 0;
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end() || !buffer) return 0;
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

int32_t CNFileManager::Write(int32_t hFile, const void* buffer, uint32_t bytesToWrite, uint32_t* bytesWritten) {
    std::scoped_lock lock(m_mutex);
    if (bytesWritten) *bytesWritten = 0;
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end() || !buffer) return 0;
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

char* CNFileManager::CmdLinePath() { return gfx::fm::detail::GetCmdLinePathBuffer(); }
char* CNFileManager::CmdLineExe()  { return gfx::fm::detail::GetCmdLineExeBuffer(); }

uint64_t* CNFileManager::GetDirPosition(uint64_t* outPos) {
    if (outPos) *outPos = 0;
    return outPos;
}

int32_t CNFileManager::SetDirPosition(uint64_t /*pos*/) {
    return 0;
}

int32_t CNFileManager::DirectoryCreate(const char* name) {
    if (!name) return 0;
    std::error_code ec;
    return std::filesystem::create_directories(name, ec) ? 1 : 0;
}

int32_t CNFileManager::DirectoryRemove(const char* name) {
    if (!name) return 0;
    std::error_code ec;
    return std::filesystem::remove(name, ec) ? 1 : 0;
}

int32_t CNFileManager::ResetDirectory() {
    std::scoped_lock lock(m_mutex);
    m_currentDir = m_workFolder;
    return 1;
}

int32_t CNFileManager::SetDirectory(const char* dir) {
    std::scoped_lock lock(m_mutex);
    if (!dir) return 0;
    m_currentDir = dir;
    return 1;
}

int32_t CNFileManager::GetCurrentPath(int32_t bufSize, char* outBuf) {
    if (!outBuf || bufSize <= 0) return 0;
    std::scoped_lock lock(m_mutex);
    std::snprintf(outBuf, static_cast<size_t>(bufSize), "%s", m_currentDir.c_str());
    return static_cast<int32_t>(std::strlen(outBuf));
}

int32_t CNFileManager::GetContainerFilename(char* outBuf) {
    if (!outBuf) return 0;
    std::scoped_lock lock(m_mutex);
    std::snprintf(outBuf, 260, "%s", m_workFolder.c_str());
    return 1;
}

void*   CNFileManager::FindFirstFile(void* /*searchHandle*/, const char* /*pattern*/, gfx::fm::SFindFileData* /*outData*/) { return nullptr; }
int32_t CNFileManager::FindNextFile(void* /*searchHandle*/, gfx::fm::SFindFileData* /*outData*/) { return 0; }
int32_t CNFileManager::FindClose(void* /*searchHandle*/) { return 0; }

int32_t CNFileManager::FileNameFromHandle(int32_t hFile, char* outBuf, size_t bufSize) {
    if (!outBuf || bufSize == 0) return 0;
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) return 0;
    std::snprintf(outBuf, bufSize, "%s", it->second->filePath.c_str());
    return 1;
}

uint32_t CNFileManager::GetFileSize(int32_t hFile, uint32_t* highSize) {
    std::scoped_lock lock(m_mutex);
    if (highSize) *highSize = 0;
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) return 0xFFFFFFFFu;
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

int32_t CNFileManager::GetFileTime(int32_t hFile, FILETIME* createTime, FILETIME* writeTime) {
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) return 0;
#ifdef _WIN32
    return ::GetFileTime(it->second->osHandle, createTime, nullptr, writeTime) ? 1 : 0;
#else
    if (createTime) *createTime = {};
    if (writeTime)  *writeTime  = {};
    return 1;
#endif
}

int32_t CNFileManager::SetFileTime(int32_t hFile, const FILETIME* createTime, const FILETIME* writeTime) {
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) return 0;
#ifdef _WIN32
    return ::SetFileTime(it->second->osHandle, createTime, nullptr, writeTime) ? 1 : 0;
#else
    (void)createTime;
    (void)writeTime;
    return 1;
#endif
}

uint32_t CNFileManager::Seek(int32_t hFile, int32_t distance, uint32_t moveMethod) {
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) return 0xFFFFFFFFu;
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

HWND CNFileManager::GetHwnd() { return m_hwnd; }
void CNFileManager::SetHwnd(HWND hwnd) { m_hwnd = hwnd; }
void CNFileManager::RegisterErrorHandler(gfx::fm::ErrorHandlerFn cb) { m_errorHandler = cb; }

int32_t CNFileManager::ImportDirectory(const char* /*srcDir*/, const char* /*dstDir*/, const char* /*filter*/, int32_t /*flags*/) { return 0; }
int32_t CNFileManager::ImportFile(const char* /*srcDir*/, const char* /*dstDir*/, const char* /*name*/, int32_t /*flags*/) { return 0; }
int32_t CNFileManager::ExportDirectory(const char* /*srcDir*/, const char* /*dstDir*/, const char* /*filter*/, int32_t /*flags*/) { return 0; }
int32_t CNFileManager::ExportFile(const char* /*srcDir*/, const char* /*dstDir*/, const char* /*name*/, int32_t /*flags*/) { return 0; }

int32_t CNFileManager::FileExists(const char* name, int32_t /*flags*/) {
    if (!name) return -1;
    std::error_code ec;
    const std::string full = m_currentDir.empty() ? std::string(name) : (std::filesystem::path(m_currentDir) / name).string();
    return std::filesystem::exists(full, ec) ? 0 : -1;
}

int32_t CNFileManager::Update() { return 0; }

int32_t CNFileManager::GetContainerStatus(gfx::fm::SContainerStatus* outStatus) {
    (void)outStatus;
    return 0;
}

int32_t CNFileManager::SetVirtualPath(const char* path) {
    std::scoped_lock lock(m_mutex);
    m_virtualPath = path ? path : "";
    return 1;
}

int32_t CNFileManager::PrepareIndex(int32_t /*flags*/) { return 0; }
int32_t CNFileManager::ReleaseIndex() { return 0; }
