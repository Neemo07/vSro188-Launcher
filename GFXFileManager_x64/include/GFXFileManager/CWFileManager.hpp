#pragma once

#include "GFXFileManager/CFMFile.hpp"
#include "GFXFileManager/IFileManager.hpp"

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

class CWFileManager : public IFileManager {
public:
    CWFileManager();
    ~CWFileManager() override;

    int32_t  Mode() override;
    int32_t  ConfigSet(int32_t type, int32_t value) override;
    int32_t  ConfigGet(int32_t type, int32_t* pValue) override;
    int32_t  CreateContainer(const char* filename, const char* password, int32_t flags) override;
    int32_t  OpenContainer(const char* filename, const char* password, int32_t flags) override;
    int32_t  CloseContainer() override;
    int32_t  IsOpenContainer() override;
    int32_t  CloseAllFiles() override;
    int32_t  MainFileHandleCount() override;
    int32_t  OpenByEntry(const gfx::fm::SFindFileData* entry) override;
    int32_t  OpenArchive(CJArchiveFm* archive, const char* filename, uint32_t access, uint32_t flags) override;
    int32_t  Open(const char* filename, uint32_t access, uint32_t flags) override;
    int32_t  Lock() override;
    int32_t  Unlock() override;
    int32_t  CreateArchive(CJArchiveFm* archive, const char* filename, uint32_t flags) override;
    int32_t  Create(const char* filename, uint32_t flags) override;
    int32_t  Delete(const char* filename) override;
    int32_t  Close(int32_t hFile) override;
    int32_t  Read(int32_t hFile, void* buffer, uint32_t bytesToRead, uint32_t* bytesRead) override;
    int32_t  Write(int32_t hFile, const void* buffer, uint32_t bytesToWrite, uint32_t* bytesWritten) override;
    char*    CmdLinePath() override;
    char*    CmdLineExe() override;
    uint64_t* GetDirPosition(uint64_t* outPos) override;
    int32_t  SetDirPosition(uint64_t pos) override;
    int32_t  DirectoryCreate(const char* name) override;
    int32_t  DirectoryRemove(const char* name) override;
    int32_t  ResetDirectory() override;
    int32_t  SetDirectory(const char* dir) override;
    int32_t  GetCurrentPath(int32_t bufSize, char* outBuf) override;
    int32_t  SetVirtualPath(const char* path) override;
    int32_t  GetContainerFilename(char* outBuf) override;
    void*    FindFirstFile(void* searchHandle, const char* pattern, gfx::fm::SFindFileData* outData) override;
    int32_t  FindNextFile(void* searchHandle, gfx::fm::SFindFileData* outData) override;
    int32_t  FindClose(void* searchHandle) override;
    int32_t  FileNameFromHandle(int32_t hFile, char* outBuf, size_t bufSize) override;
    uint32_t GetFileSize(int32_t hFile, uint32_t* highSize) override;
    int32_t  GetFileTime(int32_t hFile, FILETIME* createTime, FILETIME* writeTime) override;
    int32_t  SetFileTime(int32_t hFile, const FILETIME* createTime, const FILETIME* writeTime) override;
    uint32_t Seek(int32_t hFile, int32_t distance, uint32_t moveMethod) override;
    HWND     GetHwnd() override;
    void     SetHwnd(HWND hwnd) override;
    void     RegisterErrorHandler(gfx::fm::ErrorHandlerFn cb) override;
    int32_t  ImportDirectory(const char* srcDir, const char* dstDir, const char* filter, int32_t flags) override;
    int32_t  ImportFile(const char* srcDir, const char* dstDir, const char* name, int32_t flags) override;
    int32_t  ExportDirectory(const char* srcDir, const char* dstDir, const char* filter, int32_t flags) override;
    int32_t  ExportFile(const char* srcDir, const char* dstDir, const char* name, int32_t flags) override;
    int32_t  FileExists(const char* name, int32_t flags) override;
    int32_t  Update() override;
    int32_t  GetContainerStatus(gfx::fm::SContainerStatus* outStatus) override;
    int32_t  PrepareIndex(int32_t flags) override;
    int32_t  ReleaseIndex() override;

private:
    std::string ResolveFullPath(const char* path) const;
    // Vendor error reporting (CWFileManager.cpp): the callback (type 1) first;
    // a message box when there is none or it returns 0.
    void ReportError(const char* text, const char* callbackContext, const char* boxCaption);
    // Failed-open debug report: keeps the name for later bad-handle captions.
    void ReportOpenFailure(const char* debugName, const char* name);

    bool                                                  m_containerOpen{false};
    int32_t                                               m_configValue{0};
    bool                                                  m_checkNameFlag{false};
    int32_t                                               m_sharedSlot{-1};
    std::string                                           m_rootDir;
    std::string                                           m_currentDir;
    std::string                                           m_virtualPath;
    HWND                                                  m_hwnd{nullptr};
    gfx::fm::ErrorHandlerFn                               m_errorHandler{nullptr};
    // Caption of later bad-handle boxes (reference g_szLastName) and the
    // once-per-name failed-open set (reference m_missingFiles).
    std::string                                           m_lastName;
    std::unordered_set<std::string>                       m_missingFiles;
    int32_t                                               m_nextHandleId{1};
    std::unordered_map<int32_t, std::unique_ptr<CFMFile>> m_openFiles;
    std::unordered_map<void*, bool>                       m_callerSearches;
    std::recursive_mutex                                  m_mutex;
};
