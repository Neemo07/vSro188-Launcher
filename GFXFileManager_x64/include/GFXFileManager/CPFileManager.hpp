#pragma once

#include "GFXFileManager/CBlowFish.hpp"
#include "GFXFileManager/CFMFile.hpp"
#include "GFXFileManager/IFileManager.hpp"
#include "GFXFileManager/PK2Format.hpp"

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class CPFileManager : public IFileManager {
public:
    // RAII current-directory guard matching CPFileManager::CAutoSavePath RTTI
    class CAutoSavePath {
    public:
        explicit CAutoSavePath(CPFileManager& fm);
        virtual ~CAutoSavePath();

        CAutoSavePath(const CAutoSavePath&) = delete;
        CAutoSavePath& operator=(const CAutoSavePath&) = delete;

    private:
        CPFileManager& m_fm;
        uint64_t       m_savedBlockOffset{0};
        std::string    m_savedDirPath;
    };

    CPFileManager();
    ~CPFileManager() override;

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
    struct PK2SearchState {
        std::vector<gfx::fm::SPackObj> matches;
        size_t                         index{0};
        bool                           callerProvided{false};
    };

    struct PK2IndexEntry {
        gfx::fm::SPackObj obj{};
        uint64_t          entryBlock{0};
        uint32_t          entryIndex{0};
    };

    void     IndexFolderRecursive(uint64_t folderBlockOffset, const std::string& prefix,
                                  std::unordered_set<uint64_t>& visited);
    bool     Flush(int32_t hFile);
    // Extend the archive to a page multiple with zeros on close. The vendor
    // writer pads its files to 4096; without padding the last entry can end
    // exactly at EOF, which the vendor DLL's own reads then reject.
    void     PadFileToPage();

    bool     ReadRawAt(uint64_t offset, void* dst, size_t size);
    bool     WriteRawAt(uint64_t offset, const void* src, size_t size);
    uint64_t GetContainerFileLength();
    bool     ReadBlock(uint64_t blockOffset, gfx::fm::SPK2Block& outBlock);
    bool     WriteBlock(uint64_t blockOffset, const gfx::fm::SPK2Block& block);
    uint64_t AllocateBlock();
    bool     FindEntryInFolder(uint64_t folderBlockOffset, const char* entryName,
                               gfx::fm::SPackObj& outEntry, uint64_t* outBlockOffset = nullptr,
                               uint32_t* outEntryIdx = nullptr);
    bool     EnsureFolderHasFreeSlot(uint64_t folderBlockOffset);
    bool     ResolvePath(const char* path, uint64_t& outParentBlock, std::string& outLeafName,
                         bool createMissingDirs = false);
    bool     InsertEntryInFolder(uint64_t folderBlockOffset, const gfx::fm::SPackObj& entry,
                                 uint64_t* outBlockOffset = nullptr, uint32_t* outEntryIdx = nullptr);
    bool     IsValidFileEntry(const gfx::fm::SPackObj& entry);
    // Vendor error reporting (CPFileManager.cpp): the registered callback first
    // (code 1 = error text, 0 = assertion, per the reference's TRANSFER_CB_*
    // values); a message box owned by the registered window when there is no
    // callback or it returns 0.
    void     ReportError(const char* text, const char* callbackContext, const char* boxCaption,
                         int code);

#ifdef _WIN32
    HANDLE                                     m_archiveHandle{INVALID_HANDLE_VALUE};
#else
    FILE*                                      m_archiveFile{nullptr};
#endif
    gfx::fm::SPK2Header                        m_header{};
    gfx::fm::CBlowFish                         m_blowfish;
    bool                                       m_readWrite{false};
    bool                                       m_indexEnabled{false};
    int32_t                                    m_cacheOption{0};
    int32_t                                    m_sharedSlot{-1};
    uint64_t                                   m_rootBlockOffset{sizeof(gfx::fm::SPK2Header)};
    uint64_t                                   m_currentBlockOffset{sizeof(gfx::fm::SPK2Header)};
    std::string                                m_containerPath;
    std::string                                m_currentDir;
    std::string                                m_virtualPath;
    // Caption of later bad-handle boxes: the last failed open's name, as the
    // reference's g_szLastName keeps it.
    std::string                                m_lastName;
    HWND                                       m_hwnd{nullptr};
    gfx::fm::ErrorHandlerFn                    m_errorHandler{nullptr};
    int32_t                                    m_nextHandleId{1};
    std::unordered_map<int32_t, std::unique_ptr<CFMFile2>>          m_openFiles;
    std::unordered_map<void*, std::unique_ptr<PK2SearchState>>      m_searches;
    std::unordered_map<std::string, PK2IndexEntry>                  m_pathIndex;
    std::recursive_mutex                       m_mutex;
};
