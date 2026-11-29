#pragma once

#include "GFXFileManager/CFMFile.hpp"
#include "GFXFileManager/IFileManager.hpp"
#include "GFXFileManager/JMDataSafe/CDataSafeBody.hpp"
#include "GFXFileManager/JMDataSafe/IDataSafe.hpp"

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

// Mode 3: Network/DataSafe file manager (inherits IFileManager and IDataSafeCallBack,
// matching dual-vtable RTTI at offset=0 and offset=sizeof(void*) in GFXFileManager.dll)
class CNFileManager : public IFileManager, public IDataSafeCallBack {
public:
    CNFileManager();
    ~CNFileManager() override;

    // IDataSafeCallBack
    void OnDataSafeEvent(uint32_t eventCode, const void* payload, size_t size) override;

    // IFileManager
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
    std::unique_ptr<CDataSafeBody>                        m_dataSafe;
    bool                                                  m_connected{false};
    int32_t                                               m_configValue{0};
    bool                                                  m_checkNameFlag{false};
    int32_t                                               m_sharedSlot{-1};
    std::string                                           m_workFolder;
    std::string                                           m_currentDir;
    std::string                                           m_virtualPath;
    HWND                                                  m_hwnd{nullptr};
    gfx::fm::ErrorHandlerFn                               m_errorHandler{nullptr};
    int32_t                                               m_nextHandleId{1};
    std::unordered_map<int32_t, std::unique_ptr<CFMFile>> m_openFiles;
    std::recursive_mutex                                  m_mutex;
};
