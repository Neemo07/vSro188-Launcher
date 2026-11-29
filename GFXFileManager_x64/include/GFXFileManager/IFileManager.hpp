#pragma once

#include <cstddef>
#include <cstdint>

class CJArchiveFm;

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
struct FILETIME {
    uint32_t dwLowDateTime;
    uint32_t dwHighDateTime;
};
using HWND = void*;
#endif

namespace gfx::fm {

using ErrorHandlerFn = int (*)(int level, const char* message, const char* context);
using ForeachEntryCallback = bool (*)(int entryType, const char* name, void* userData);

inline constexpr size_t kSearchHandleSize = 0x390;

enum class ConfigOption : int32_t {
    CacheMode      = 1,
    CheckNameCase  = 2,
    EncryptionFlag = 3,
};

// Search result record filled by FindFirstFile / FindNextFile
struct SFindFileData {
    FILETIME creationTime{};
    FILETIME lastWriteTime{};
    uint64_t reservedTimeOrData{0};
    uint64_t entryPosition{0};
    uint32_t fileSizeLow{0};
    uint8_t  entryType{0};            // 1 = Folder, 2 = File
    char     fileName[89]{};
    uint8_t  win32FindDataRaw[320]{}; // WIN32_FIND_DATAA used by CW/CN
};

struct SFileDialogData {
    HWND        parentHwnd{nullptr};
    const char* title{nullptr};
    const char* initialDir{nullptr};
    char        selectedPath[260]{};
    bool        isSaveDialog{false};
};

struct SContainerStatus {
    uint64_t totalSize{0};
    uint64_t usedSize{0};
    uint32_t fileCount{0};
    uint32_t folderCount{0};
    bool     isEncrypted{false};
};

} // namespace gfx::fm

// Exact 56-slot virtual interface matching Joymax GFXFileManager.dll (v0x1007).
// Slots [0]..[54] are functional methods; slot [55] is the virtual destructor.
// Distinct virtual method names prevent MSVC virtual-overload reordering.
class IFileManager {
public:
    // [00] Returns FileManagerMode (1=CPFileManager, 2=CWFileManager, 3=CNFileManager)
    virtual int32_t Mode() = 0;

    // [01] Sets configuration option (type=1: cache/option in CP; type=2: name check in CW/CN)
    virtual int32_t ConfigSet(int32_t type, int32_t value) = 0;

    // [02] Gets configuration option (type=1: cache/option, type=3: encrypted flag)
    virtual int32_t ConfigGet(int32_t type, int32_t* pValue) = 0;

    // [03] Creates a new container (PK2 archive or root directory)
    virtual int32_t CreateContainer(const char* filename, const char* password, int32_t flags) = 0;

    // [04] Opens an existing container (flags!=0 -> read/write, flags==0 -> read-only)
    virtual int32_t OpenContainer(const char* filename, const char* password, int32_t flags) = 0;

    // [05] Closes the currently open container and all open files
    virtual int32_t CloseContainer() = 0;

    // [06] Returns non-zero if a container is currently open
    virtual int32_t IsOpenContainer() = 0;

    // [07] Closes all currently open file handles
    virtual int32_t CloseAllFiles() = 0;

    // [08] Returns the number of currently open file handles
    virtual int32_t MainFileHandleCount() = 0;

    // [09] Opens a file directly from SFindFileData search result (returns handle or -1)
    virtual int32_t OpenByEntry(const gfx::fm::SFindFileData* entry) = 0;

    // [10] Opens a file into CJArchiveFm (returns 1 on success, 0 on failure)
    virtual int32_t OpenArchive(CJArchiveFm* archive, const char* filename, uint32_t access, uint32_t flags) = 0;

    // [11] Opens an existing file or creates according to access (returns handle >= 1, or -1 on failure)
    virtual int32_t Open(const char* filename, uint32_t access, uint32_t flags) = 0;

    // [12] Locks internal file manager state (original returns -1)
    virtual int32_t Lock() = 0;

    // [13] Unlocks internal file manager state (original returns 0)
    virtual int32_t Unlock() = 0;

    // [14] Creates a writable file into CJArchiveFm (returns 1 on success, 0 on failure)
    virtual int32_t CreateArchive(CJArchiveFm* archive, const char* filename, uint32_t flags) = 0;

    // [15] Creates a file for writing, ensuring parent directories exist (returns handle or -1)
    virtual int32_t Create(const char* filename, uint32_t flags) = 0;

    // [16] Deletes a file by path
    virtual int32_t Delete(const char* filename) = 0;

    // [17] Closes an open file handle
    virtual int32_t Close(int32_t hFile) = 0;

    // [18] Reads bytes from an open file handle
    virtual int32_t Read(int32_t hFile, void* buffer, uint32_t bytesToRead, uint32_t* bytesRead) = 0;

    // [19] Writes bytes to an open file handle
    virtual int32_t Write(int32_t hFile, const void* buffer, uint32_t bytesToWrite, uint32_t* bytesWritten) = 0;

    // [20] Returns command-line working directory buffer
    virtual char* CmdLinePath() = 0;

    // [21] Returns command-line executable name buffer
    virtual char* CmdLineExe() = 0;

    // [22] Saves current container directory position (PK2 folder block offset)
    virtual uint64_t* GetDirPosition(uint64_t* outPos) = 0;

    // [23] Restores container directory position (PK2 folder block offset)
    virtual int32_t SetDirPosition(uint64_t pos) = 0;

    // [24] Creates a directory
    virtual int32_t DirectoryCreate(const char* name) = 0;

    // [25] Removes a directory
    virtual int32_t DirectoryRemove(const char* name) = 0;

    // [26] Resets current working directory inside container back to root
    virtual int32_t ResetDirectory() = 0;

    // [27] Changes current working directory inside the container
    virtual int32_t SetDirectory(const char* dir) = 0;

    // [28] Gets full current path (note original arg order: bufSize first, outBuf second)
    virtual int32_t GetCurrentPath(int32_t bufSize, char* outBuf) = 0;

    // [29] Sets virtual / container working path
    virtual int32_t SetVirtualPath(const char* path) = 0;

    // [30] Copies the virtual / container filename into outBuf (at least 260 bytes)
    virtual int32_t GetContainerFilename(char* outBuf) = 0;

    // [31] Starts file enumeration matching pattern
    virtual void* FindFirstFile(void* searchHandle, const char* pattern, gfx::fm::SFindFileData* outData) = 0;

    // [32] Advances file enumeration
    virtual int32_t FindNextFile(void* searchHandle, gfx::fm::SFindFileData* outData) = 0;

    // [33] Closes file enumeration handle
    virtual int32_t FindClose(void* searchHandle) = 0;

    // [34] Retrieves filename associated with an open handle
    virtual int32_t FileNameFromHandle(int32_t hFile, char* outBuf, size_t bufSize) = 0;

    // [35] Returns 32-bit low file size (and optional high 32-bit size)
    virtual uint32_t GetFileSize(int32_t hFile, uint32_t* highSize) = 0;

    // [36] Gets file creation and write timestamps
    virtual int32_t GetFileTime(int32_t hFile, FILETIME* createTime, FILETIME* writeTime) = 0;

    // [37] Sets file creation and write timestamps
    virtual int32_t SetFileTime(int32_t hFile, const FILETIME* createTime, const FILETIME* writeTime) = 0;

    // [38] Moves file pointer (moveMethod: FILE_BEGIN/FILE_CURRENT/FILE_END); returns new offset or UINT32_MAX (-1)
    virtual uint32_t Seek(int32_t hFile, int32_t distance, uint32_t moveMethod) = 0;

    // [39] Gets associated window handle
    virtual HWND GetHwnd() = 0;

    // [40] Sets associated window handle
    virtual void SetHwnd(HWND hwnd) = 0;

    // [41] Registers custom error handler callback
    virtual void RegisterErrorHandler(gfx::fm::ErrorHandlerFn cb) = 0;

    // [42] Imports a directory from host filesystem into container
    virtual int32_t ImportDirectory(const char* srcDir, const char* dstDir, const char* filter, int32_t flags) = 0;

    // [43] Imports a single file from host filesystem into container
    virtual int32_t ImportFile(const char* srcDir, const char* dstDir, const char* name, int32_t flags) = 0;

    // [44] Exports a directory from container to host filesystem
    virtual int32_t ExportDirectory(const char* srcDir, const char* dstDir, const char* filter, int32_t flags) = 0;

    // [45] Exports a single file from container to host filesystem
    virtual int32_t ExportFile(const char* srcDir, const char* dstDir, const char* name, int32_t flags) = 0;

    // [46] Checks file accessibility (returns 0 if file exists / accessible, -1 if missing — CRT _access convention)
    virtual int32_t FileExists(const char* name, int32_t flags) = 0;

    // [47] Shows file selection dialog (implemented on base IFileManager)
    virtual int32_t ShowDialog(gfx::fm::SFileDialogData* data);

    // [48] Recursively enumerates entries invoking callback (implemented on base IFileManager)
    virtual int32_t ForeachEntry(gfx::fm::ForeachEntryCallback callback, const char* path, void* userData);

    // [49] Updates / flushes container metadata
    virtual int32_t Update() = 0;

    // [50] Queries container status metrics
    virtual int32_t GetContainerStatus(gfx::fm::SContainerStatus* outStatus) = 0;

    // [51] Returns DLL version (0x1007) (implemented on base IFileManager)
    virtual int32_t GetVersion();

    // [52] Validates caller version against 0x1007 (implemented on base IFileManager)
    virtual int32_t CheckVersion(int32_t version);

    // [53] Builds / enables fast virtual directory index cache (slot +0xd4, called with flag e.g. 2)
    virtual int32_t PrepareIndex(int32_t flags) = 0;

    // [54] Releases fast virtual directory index cache (slot +0xd8)
    virtual int32_t ReleaseIndex() = 0;

    // [55] Virtual destructor (scalar deleting destructor at vtable[55])
    virtual ~IFileManager() = default;
};
