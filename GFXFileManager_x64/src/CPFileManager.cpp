#include "GFXFileManager/CPFileManager.hpp"
#include "GFXFileManager/CJArchiveFm.hpp"
#include "GFXFileManager/GFXFileManagerAPI.hpp"
#include "GFXFileManager/JMDataSafe/CStringProcess.hpp"
#include "InternalShared.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_set>

namespace {

uint64_t CurrentFileTimeU64() noexcept {
#ifdef _WIN32
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
#else
    return 0;
#endif
}

FILETIME U64ToFileTime(uint64_t v) noexcept {
    FILETIME ft{};
    ft.dwLowDateTime  = static_cast<uint32_t>(v & 0xFFFFFFFFu);
    ft.dwHighDateTime = static_cast<uint32_t>(v >> 32);
    return ft;
}

uint64_t FileTimeToU64(const FILETIME& ft) noexcept {
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

// Guards a folder-chain walk against loops and out-of-range offsets.
class FolderChainWalk {
public:
    explicit FolderChainWalk(uint64_t fileLength) : m_fileLength(fileLength) {}

    bool Visit(uint64_t offset) {
        if (offset < sizeof(gfx::fm::SPK2Header)) return false;
        if (offset > m_fileLength || m_fileLength - offset < sizeof(gfx::fm::SPK2Block)) {
            return false;
        }
        return m_visited.insert(offset).second;
    }

private:
    uint64_t m_fileLength;
    std::unordered_set<uint64_t> m_visited;
};

} // namespace
// Error texts of the pack manager, translated to English (Phase 71;
// the vendor originals are CP949 - the reference address and the
// original meaning stay in the comment above each statement).
// Reported through ReportError below.
// The message box caption of most texts (0x100322B1, an empty string).
static const char s_szFilesNoCaption[] = "";
// 0x100327AC: "(%s) a file that is open cannot be deleted."
static const char s_szFilesDeleteOpen[] = "(%s) a file that is open cannot be deleted.";
// 0x100327D8: "(%s) tried to delete a file that does not exist."
static const char s_szFilesDeleteMissing[] = "(%s) tried to delete a file that does not exist.";
// 0x100327FC: "opened in read mode: no DeleteFile."
static const char s_szFilesDeleteReadOnly[] = "Opened in read mode: no DeleteFile.";
// 0x10032834: "the object to close does not exist."
static const char s_szFilesCloseUnknown[] = "The object to close does not exist.";
// 0x1003285C: "file read failed! The file seems to be damaged."
static const char s_szFilesReadFailed[] = "File read failed! The file seems to be damaged.";
// 0x10032884: "invalid file object."
static const char s_szFilesBadHandle[] = "Invalid file object.";
// 0x100328A4: "file write failed! The file seems to be damaged."
static const char s_szFilesWriteFailed[] = "File write failed! The file seems to be damaged.";
// 0x100328CC: "write attempted without opening in write mode."
static const char s_szFilesWriteReadHandle[] = "Write attempted without opening in write mode.";
// 0x100328F0: "the file pointer went past the end."
static const char s_szFilesSeekPastEnd[] = "The file pointer went past the end.";
// 0x10032914: "the file pointer went before the start."
static const char s_szFilesSeekBeforeStart[] = "The file pointer went before the start.";
// 0x1003293C: "dwMoveMethod is an unknown value."
static const char s_szFilesSeekBadMethod[] = "dwMoveMethod is an unknown value.";
// 0x10032994: "deleting the existing file failed."
static const char s_szFilesReplaceFailed[] = "Deleting the existing file failed.";
// 0x100329B4: "a folder cannot be turned into a file."
static const char s_szFilesFolderToFile[] = "A folder cannot be turned into a file.";
// 0x100329D4: "opened in read mode: no CreateWriteFile."
static const char s_szFilesCreateReadOnly[] = "Opened in read mode: no CreateWriteFile.";
// 0x10032A50: "tried to open something that is not a file."
static const char s_szFilesNotAFile[] = "Tried to open something that is not a file.";
// 0x10032A70: "the folder does not exist."
static const char s_szFilesNoFolder[] = "The folder does not exist.";
// 0x10032A8C: "the file name is too long."
static const char s_szFilesNameTooLong[] = "The file name is too long.";
// 0x10032AA4: "the same name already exists."
static const char s_szFilesNameExists[] = "The same name already exists.";
// 0x10032AE0: "write attempted on a pack opened in read mode."
static const char s_szFilesPackReadOnly[] = "Write attempted on a pack opened in read mode.";
// "The pack file cannot be created."
static const char s_szPackCannotCreate[] = "The pack file cannot be created.";
// "The pack file cannot be opened."
static const char s_szPackCannotOpen[] = "The pack file cannot be opened.";
// "Opened in read mode: CreateDirectory is not possible."
static const char s_szDirCreateReadOnly[] = "Opened in read mode: CreateDirectory is not possible.";
// ". characters cannot make a folder."
static const char s_szDirDotName[] = "The '.' character cannot be used to make a folder.";
// "A folder of the same name already exists."
static const char s_szDirNameExists[] = "A folder of the same name already exists.";
// "Opened in write mode... RemoveDirectory is not possible."
static const char s_szDirRemoveReadOnly[] = "Opened in write mode: RemoveDirectory is not possible.";
// "Tried to remove a folder that does not exist."
static const char s_szDirRemoveMissing[] = "Tried to remove a folder that does not exist.";
// "Moving into the sub folder failed."
static const char s_szDirSubMoveFailed[] = "Moving into the sub folder failed.";
// "Changing the folder failed."
static const char s_szCPDirChangeFailed[] = "Changing the folder failed.";
// "Of the same name ... did."
static const char s_szMakePathSameName[] = "Used the same name.";
// "A file where the folder is to be made could not be deleted."
static const char s_szMakePathFileDeleteFail[] = "Could not delete the file where the folder was to be created.";
// "Creating the folder failed."
static const char s_szMakePathCreateFail[] = "Creating the folder failed.";
// "Moving into the new folder failed!"
static const char s_szMakePathMoveFail[] = "Moving into the new folder failed!";
// "Tried again a search that has already ended."
static const char s_szFindEnded[] = "Tried to search again after the search already ended.";
// "The file ID is wrong, cannot open."
static const char s_szHeaderBadId[] = "The file ID is wrong; cannot open.";
// "The file Version is wrong, cannot open."
static const char s_szHeaderBadVersion[] = "The file version is wrong; cannot open.";
// "A password is needed."
static const char s_szHeaderPasswordNeeded[] = "A password is needed.";
// "The password is wrong."
static const char s_szHeaderPasswordWrong[] = "The password is wrong.";
// "Could not write a pack object's size."
static const char s_szObjWriteSize[] = "Could not write a pack object's size.";
// "Part of the pack file cannot be read."
static const char s_szPackPartRead[] = "Part of the pack file cannot be read.";



CPFileManager::CAutoSavePath::CAutoSavePath(CPFileManager& fm)
    : m_fm(fm), m_savedBlockOffset(fm.m_currentBlockOffset), m_savedDirPath(fm.m_currentDir) {}

CPFileManager::CAutoSavePath::~CAutoSavePath() {
    m_fm.m_currentBlockOffset = m_savedBlockOffset;
    m_fm.m_currentDir = m_savedDirPath;
}

CPFileManager::CPFileManager() = default;

CPFileManager::~CPFileManager() {
    CloseContainer();
}

int32_t CPFileManager::Mode() {
    return static_cast<int32_t>(gfx::fm::FileManagerMode::Packed);
}

int32_t CPFileManager::ConfigSet(int32_t type, int32_t value) {
    std::scoped_lock lock(m_mutex);
    if (type == static_cast<int32_t>(gfx::fm::ConfigOption::CacheMode)) {
        m_cacheOption = value;
        return 1;
    }
    return 0;
}

int32_t CPFileManager::ConfigGet(int32_t type, int32_t* pValue) {
    if (!pValue) return 0;
    std::scoped_lock lock(m_mutex);
    if (type == static_cast<int32_t>(gfx::fm::ConfigOption::CacheMode)) {
        *pValue = m_cacheOption;
        return 1;
    }
    if (type == static_cast<int32_t>(gfx::fm::ConfigOption::EncryptionFlag)) {
        *pValue = static_cast<int32_t>(m_header.encryption);
        return 1;
    }
    return 0;
}

void CPFileManager::ReportError(const char* text, const char* callbackContext, const char* boxCaption,
                                int code) {
    // Vendor pattern at every error site: offer the text to the callback first
    // (1 = error message, 0 = assertion); when there is none or it returns 0, a
    // message box owned by the registered window shows it.
    if (!m_errorHandler || !m_errorHandler(code, text, callbackContext ? callbackContext : "false")) {
#ifdef _WIN32
        ::MessageBoxA(m_hwnd, text, boxCaption ? boxCaption : "", 0);
#endif
    }
}

bool CPFileManager::ReadRawAt(uint64_t offset, void* dst, size_t size) {
    if (size == 0) return true;
    bool ok = false;
#ifdef _WIN32
    if (m_archiveHandle != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER li{};
        li.QuadPart = static_cast<LONGLONG>(offset);
        DWORD read = 0;
        ok = SetFilePointerEx(m_archiveHandle, li, nullptr, FILE_BEGIN) &&
             ReadFile(m_archiveHandle, dst, static_cast<DWORD>(size), &read, nullptr) && read == size;
    }
#else
    if (m_archiveFile) {
        ok = fseeko(m_archiveFile, static_cast<off_t>(offset), SEEK_SET) == 0 &&
             std::fread(dst, 1, size, m_archiveFile) == size;
    }
#endif
    if (!ok) {
        // Reference ReadRaw: a short or failed read is reported (code 0).
        ReportError(s_szPackPartRead, "false", "false", 0);
    }
    return ok;
}

bool CPFileManager::WriteRawAt(uint64_t offset, const void* src, size_t size) {
    if (size == 0) return true;
    if (!m_readWrite) return false;
    bool ok = false;
#ifdef _WIN32
    if (m_archiveHandle != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER li{};
        li.QuadPart = static_cast<LONGLONG>(offset);
        DWORD written = 0;
        ok = SetFilePointerEx(m_archiveHandle, li, nullptr, FILE_BEGIN) &&
             WriteFile(m_archiveHandle, src, static_cast<DWORD>(size), &written, nullptr) &&
             written == size;
    }
#else
    if (m_archiveFile && fseeko(m_archiveFile, static_cast<off_t>(offset), SEEK_SET) == 0 &&
        std::fwrite(src, 1, size, m_archiveFile) == size) {
        std::fflush(m_archiveFile);
        ok = true;
    }
#endif
    if (!ok) {
        // Reference WriteObjPlain/Encrypted: a short or failed object write is
        // reported with the size assertion as context and caption (code 0).
        ReportError(s_szObjWriteSize, "dwWrite == sizeof(SPackObj)",
                    "dwWrite == sizeof(SPackObj)", 0);
    }
    return ok;
}

uint64_t CPFileManager::GetContainerFileLength() {
#ifdef _WIN32
    if (m_archiveHandle == INVALID_HANDLE_VALUE) return 0;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(m_archiveHandle, &sz)) return 0;
    return static_cast<uint64_t>(sz.QuadPart);
#else
    if (!m_archiveFile) return 0;
    if (fseeko(m_archiveFile, 0, SEEK_END) != 0) return 0;
    return static_cast<uint64_t>(ftello(m_archiveFile));
#endif
}

void CPFileManager::PadFileToPage() {
    const uint64_t size = GetContainerFileLength();
    if (size == 0) return;
    const uint64_t aligned = (size + gfx::fm::kPK2PageSize - 1) &
                             ~(static_cast<uint64_t>(gfx::fm::kPK2PageSize) - 1);
    if (aligned == size) return;
#ifdef _WIN32
    LARGE_INTEGER pos{};
    pos.QuadPart = static_cast<LONGLONG>(aligned);
    if (SetFilePointerEx(m_archiveHandle, pos, nullptr, FILE_BEGIN)) {
        SetEndOfFile(m_archiveHandle);
    }
#else
    if (m_archiveFile && fseeko(m_archiveFile, static_cast<off_t>(aligned - 1), SEEK_SET) == 0) {
        std::fputc(0, m_archiveFile);
        std::fflush(m_archiveFile);
    }
#endif
}

bool CPFileManager::ReadBlock(uint64_t blockOffset, gfx::fm::SPK2Block& outBlock) {
    if (!ReadRawAt(blockOffset, &outBlock, sizeof(outBlock))) {
        return false;
    }
    if (m_header.encryption != 0) {
        auto* raw = reinterpret_cast<uint8_t*>(&outBlock);
        m_blowfish.Decode(raw, raw, sizeof(outBlock));
    }
    return true;
}

bool CPFileManager::WriteBlock(uint64_t blockOffset, const gfx::fm::SPK2Block& block) {
    gfx::fm::SPK2Block diskBlock = block;
    if (m_header.encryption != 0) {
        auto* raw = reinterpret_cast<uint8_t*>(&diskBlock);
        m_blowfish.Encode(raw, raw, sizeof(diskBlock));
    }
    return WriteRawAt(blockOffset, &diskBlock, sizeof(diskBlock));
}

uint64_t CPFileManager::AllocateBlock() {
    const uint64_t newOffset = GetContainerFileLength();
    gfx::fm::SPK2Block emptyBlock{};
    if (!WriteBlock(newOffset, emptyBlock)) {
        return 0;
    }
    return newOffset;
}

int32_t CPFileManager::CreateContainer(const char* filename, const char* password, int32_t flags) {
    std::scoped_lock lock(m_mutex);
    CloseContainer();

    if (!filename || filename[0] == '\0') return 0;

#ifdef _WIN32
    m_archiveHandle = CreateFileA(
        filename,
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_ARCHIVE | FILE_FLAG_RANDOM_ACCESS,
        nullptr);
    if (m_archiveHandle == INVALID_HANDLE_VALUE) {
        ReportError(s_szPackCannotCreate, "false", "", 1);
        return 0;
    }
#else
    m_archiveFile = std::fopen(filename, "w+b");
    if (!m_archiveFile) {
        ReportError(s_szPackCannotCreate, "false", "", 1);
        return 0;
    }
#endif

    m_readWrite = true;
    std::memset(&m_header, 0, sizeof(m_header));
    std::memcpy(m_header.name, gfx::fm::kPK2Signature, std::strlen(gfx::fm::kPK2Signature));
    m_header.version = gfx::fm::kPK2Version;

    const bool encrypt = (password && password[0] != '\0') || (flags != 0);
    m_header.encryption = encrypt ? 1 : 0;

    if (encrypt) {
        std::array<uint8_t, gfx::fm::CBlowFish::kMaxKeyLen> key{};
        const size_t keyLen = gfx::fm::CBlowFish::DerivePK2Key(password ? password : "", key);
        m_blowfish.Initialize(key.data(), keyLen);

        uint8_t verifyBuf[16]{};
        std::memcpy(verifyBuf, gfx::fm::kPK2ChecksumSeed, sizeof(verifyBuf));
        m_blowfish.Encode(verifyBuf, m_header.verify, sizeof(verifyBuf));
    }

    if (!WriteRawAt(0, &m_header, sizeof(m_header))) {
        CloseContainer();
        return 0;
    }

    // Write initial root directory block with "." self-reference
    gfx::fm::SPK2Block rootBlock{};
    rootBlock.entries[0].type = static_cast<uint8_t>(gfx::fm::PK2EntryType::Folder);
    std::snprintf(rootBlock.entries[0].name, sizeof(rootBlock.entries[0].name), ".");
    rootBlock.entries[0].position = sizeof(gfx::fm::SPK2Header);
    const uint64_t now = CurrentFileTimeU64();
    rootBlock.entries[0].createTime = now;
    rootBlock.entries[0].modifyTime = now;

    if (!WriteBlock(sizeof(gfx::fm::SPK2Header), rootBlock)) {
        CloseContainer();
        return 0;
    }

    m_containerPath      = filename;
    m_virtualPath        = filename;
    m_rootBlockOffset    = sizeof(gfx::fm::SPK2Header);
    m_currentBlockOffset = m_rootBlockOffset;
    m_currentDir.clear();
    m_sharedSlot = gfx::fm::detail::AcquireSharedSlot(static_cast<uint32_t>(Mode()), "PK2", filename);
    return 1;
}

int32_t CPFileManager::OpenContainer(const char* filename, const char* password, int32_t flags) {
    std::scoped_lock lock(m_mutex);
    CloseContainer();

    if (!filename || filename[0] == '\0') return 0;

    m_readWrite = (flags != 0);
#ifdef _WIN32
    m_archiveHandle = CreateFileA(
        filename,
        m_readWrite ? (GENERIC_READ | GENERIC_WRITE) : GENERIC_READ,
        m_readWrite ? 0 : FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_ARCHIVE | FILE_FLAG_RANDOM_ACCESS,
        nullptr);
    if (m_archiveHandle == INVALID_HANDLE_VALUE) {
        ReportError(s_szPackCannotOpen, "false", filename, 1);
        return 0;
    }
#else
    m_archiveFile = std::fopen(filename, m_readWrite ? "r+b" : "rb");
    if (!m_archiveFile) {
        ReportError(s_szPackCannotOpen, "false", filename, 1);
        return 0;
    }
#endif

    if (!ReadRawAt(0, &m_header, sizeof(m_header))) {
        CloseContainer();
        return 0;
    }

    // Reference ReadHeader: each failed check has its own text.
    if (std::memcmp(m_header.name, gfx::fm::kPK2Signature, std::strlen(gfx::fm::kPK2Signature)) != 0) {
        ReportError(s_szHeaderBadId, "false", "", 1);
        CloseContainer();
        return 0;
    }
    if (m_header.version != gfx::fm::kPK2Version) {
        ReportError(s_szHeaderBadVersion, "false", "", 1);
        CloseContainer();
        return 0;
    }

    if (m_header.encryption != 0) {
        if (!password || password[0] == '\0') {
            ReportError(s_szHeaderPasswordNeeded, "false", "", 1);
            CloseContainer();
            return 0;
        }
        std::array<uint8_t, gfx::fm::CBlowFish::kMaxKeyLen> key{};
        const size_t keyLen = gfx::fm::CBlowFish::DerivePK2Key(password ? password : "", key);
        m_blowfish.Initialize(key.data(), keyLen);

        uint8_t expected[16]{};
        std::memcpy(expected, gfx::fm::kPK2ChecksumSeed, sizeof(expected));
        m_blowfish.Encode(expected, expected, sizeof(expected));

        // Joymax PK2 verifies the first 3 bytes of the encrypted checksum
        if (std::memcmp(expected, m_header.verify, 3) != 0) {
            ReportError(s_szHeaderPasswordWrong, "false", "", 1);
            CloseContainer();
            return 0;
        }
    }

    m_containerPath      = filename;
    m_virtualPath        = filename;
    m_rootBlockOffset    = sizeof(gfx::fm::SPK2Header);
    m_currentBlockOffset = m_rootBlockOffset;
    m_currentDir.clear();
    m_sharedSlot = gfx::fm::detail::AcquireSharedSlot(static_cast<uint32_t>(Mode()), "PK2", filename);
    return 1;
}

int32_t CPFileManager::CloseContainer() {
    std::scoped_lock lock(m_mutex);
    CloseAllFiles();
    m_searches.clear();
    m_pathIndex.clear();
    m_indexEnabled = false;

    if (m_sharedSlot >= 0) {
        gfx::fm::detail::ReleaseSharedSlot(m_sharedSlot);
        m_sharedSlot = -1;
    }

#ifdef _WIN32
    if (m_archiveHandle != INVALID_HANDLE_VALUE) {
        if (m_readWrite) PadFileToPage();
        CloseHandle(m_archiveHandle);
        m_archiveHandle = INVALID_HANDLE_VALUE;
    }
#else
    if (m_archiveFile) {
        if (m_readWrite) PadFileToPage();
        std::fclose(m_archiveFile);
        m_archiveFile = nullptr;
    }
#endif

    std::memset(&m_header, 0, sizeof(m_header));
    m_containerPath.clear();
    m_currentDir.clear();
    m_readWrite = false;
    return 1;
}

int32_t CPFileManager::IsOpenContainer() {
    std::scoped_lock lock(m_mutex);
#ifdef _WIN32
    return (m_archiveHandle != INVALID_HANDLE_VALUE) ? 1 : 0;
#else
    return (m_archiveFile != nullptr) ? 1 : 0;
#endif
}

int32_t CPFileManager::CloseAllFiles() {
    std::scoped_lock lock(m_mutex);
    m_openFiles.clear();
    gfx::fm::detail::UpdateSharedSlotCount(m_sharedSlot, 0);
    return 1;
}

int32_t CPFileManager::MainFileHandleCount() {
    std::scoped_lock lock(m_mutex);
    return static_cast<int32_t>(m_openFiles.size());
}

bool CPFileManager::FindEntryInFolder(uint64_t folderBlockOffset, const char* entryName,
                                      gfx::fm::SPackObj& outEntry, uint64_t* outBlockOffset,
                                      uint32_t* outEntryIdx) {
    FolderChainWalk walk(GetContainerFileLength());
    uint64_t curBlockOff = folderBlockOffset;
    while (curBlockOff != 0) {
        if (!walk.Visit(curBlockOff)) return false;

        gfx::fm::SPK2Block block{};
        if (!ReadBlock(curBlockOff, block)) return false;

        for (uint32_t i = 0; i < gfx::fm::kPK2EntriesPerBlock; ++i) {
            const auto& e = block.entries[i];
            if (e.type != static_cast<uint8_t>(gfx::fm::PK2EntryType::Empty) &&
                CStringProcess::EqualsIgnoreCase(e.name, entryName)) {
                outEntry = e;
                if (outBlockOffset) *outBlockOffset = curBlockOff;
                if (outEntryIdx)    *outEntryIdx = i;
                return true;
            }
        }
        curBlockOff = block.entries[gfx::fm::kPK2EntriesPerBlock - 1].nextChain;
    }
    return false;
}

bool CPFileManager::InsertEntryInFolder(uint64_t folderBlockOffset, const gfx::fm::SPackObj& entry,
                                        uint64_t* outBlockOffset, uint32_t* outEntryIdx) {
    FolderChainWalk walk(GetContainerFileLength());
    uint64_t curBlockOff = folderBlockOffset;
    while (curBlockOff != 0) {
        if (!walk.Visit(curBlockOff)) return false;

        gfx::fm::SPK2Block block{};
        if (!ReadBlock(curBlockOff, block)) return false;

        for (uint32_t i = 0; i < gfx::fm::kPK2EntriesPerBlock; ++i) {
            if (block.entries[i].type == static_cast<uint8_t>(gfx::fm::PK2EntryType::Empty)) {
                const uint64_t preservedNext = block.entries[i].nextChain;
                block.entries[i] = entry;
                if (i == gfx::fm::kPK2EntriesPerBlock - 1) {
                    block.entries[i].nextChain = preservedNext;
                }
                if (!WriteBlock(curBlockOff, block)) return false;
                if (outBlockOffset) *outBlockOffset = curBlockOff;
                if (outEntryIdx)    *outEntryIdx = i;
                return true;
            }
        }

        uint64_t nextOff = block.entries[gfx::fm::kPK2EntriesPerBlock - 1].nextChain;
        if (nextOff == 0) {
            nextOff = AllocateBlock();
            if (nextOff == 0) return false;
            block.entries[gfx::fm::kPK2EntriesPerBlock - 1].nextChain = nextOff;
            if (!WriteBlock(curBlockOff, block)) return false;
        }
        curBlockOff = nextOff;
    }
    return false;
}

bool CPFileManager::EnsureFolderHasFreeSlot(uint64_t folderBlockOffset) {
    FolderChainWalk walk(GetContainerFileLength());
    uint64_t curBlockOff = folderBlockOffset;
    while (curBlockOff != 0) {
        if (!walk.Visit(curBlockOff)) return false;

        gfx::fm::SPK2Block block{};
        if (!ReadBlock(curBlockOff, block)) return false;

        for (uint32_t i = 0; i < gfx::fm::kPK2EntriesPerBlock; ++i) {
            if (block.entries[i].type == static_cast<uint8_t>(gfx::fm::PK2EntryType::Empty)) {
                return true;
            }
        }

        uint64_t nextOff = block.entries[gfx::fm::kPK2EntriesPerBlock - 1].nextChain;
        if (nextOff == 0) {
            nextOff = AllocateBlock();
            if (nextOff == 0) return false;
            block.entries[gfx::fm::kPK2EntriesPerBlock - 1].nextChain = nextOff;
            return WriteBlock(curBlockOff, block);
        }
        curBlockOff = nextOff;
    }
    return false;
}

bool CPFileManager::ResolvePath(const char* path, uint64_t& outParentBlock, std::string& outLeafName,
                                bool createMissingDirs) {
    if (!path || path[0] == '\0' || !IsOpenContainer()) return false;

    std::string_view sv(path);
    bool isAbsolute = (sv.front() == '\\' || sv.front() == '/');
    if (sv.size() >= 2 && (sv[0] == 'Z' || sv[0] == 'z') && sv[1] == ':') {
        sv.remove_prefix(2);
        isAbsolute = true;
    }
    uint64_t curBlock = isAbsolute ? m_rootBlockOffset : m_currentBlockOffset;

    auto parts = CStringProcess::SplitPath(sv);
    if (parts.empty()) return false;

    for (size_t i = 0; i + 1 < parts.size(); ++i) {
        gfx::fm::SPackObj dirEntry{};
        if (FindEntryInFolder(curBlock, parts[i].c_str(), dirEntry)) {
            if (dirEntry.type != static_cast<uint8_t>(gfx::fm::PK2EntryType::Folder)) {
                return false;
            }
            curBlock = dirEntry.position;
        } else if (createMissingDirs && m_readWrite) {
            const uint64_t childBlockOff = AllocateBlock();
            if (childBlockOff == 0) return false;

            gfx::fm::SPK2Block childBlock{};
            const uint64_t now = CurrentFileTimeU64();
            childBlock.entries[0].type = static_cast<uint8_t>(gfx::fm::PK2EntryType::Folder);
            std::snprintf(childBlock.entries[0].name, sizeof(childBlock.entries[0].name), ".");
            childBlock.entries[0].position   = childBlockOff;
            childBlock.entries[0].createTime = now;
            childBlock.entries[0].modifyTime = now;

            childBlock.entries[1].type = static_cast<uint8_t>(gfx::fm::PK2EntryType::Folder);
            std::snprintf(childBlock.entries[1].name, sizeof(childBlock.entries[1].name), "..");
            childBlock.entries[1].position   = curBlock;
            childBlock.entries[1].createTime = now;
            childBlock.entries[1].modifyTime = now;

            if (!WriteBlock(childBlockOff, childBlock)) return false;

            gfx::fm::SPackObj newFolder{};
            newFolder.type = static_cast<uint8_t>(gfx::fm::PK2EntryType::Folder);
            std::snprintf(newFolder.name, sizeof(newFolder.name), "%s", parts[i].c_str());
            newFolder.position   = childBlockOff;
            newFolder.createTime = now;
            newFolder.modifyTime = now;

            if (!InsertEntryInFolder(curBlock, newFolder)) return false;
            curBlock = childBlockOff;
        } else {
            return false;
        }
    }

    outParentBlock = curBlock;
    outLeafName    = parts.back();
    return true;
}

int32_t CPFileManager::OpenByEntry(const gfx::fm::SFindFileData* entry) {
    std::scoped_lock lock(m_mutex);
    if (!entry || !IsOpenContainer()) return -1;

    if (entry->entryType != static_cast<uint8_t>(gfx::fm::PK2EntryType::File)) {
        ReportError(s_szFilesNotAFile, "false", "", 1);
        return -1;
    }

    const uint64_t fileLength = GetContainerFileLength();
    if (entry->entryPosition < sizeof(gfx::fm::SPK2Header) ||
        entry->entryPosition > fileLength ||
        static_cast<uint64_t>(entry->fileSizeLow) > fileLength - entry->entryPosition) {
        ReportError("OpenByEntry: file entry range is outside the archive", "false", "", 1);
        return -1;
    }

    auto f = std::make_unique<CFMFile2>();
    f->handleId   = m_nextHandleId++;
    f->dataOffset = entry->entryPosition;
    f->fileSize   = entry->fileSizeLow;
    f->cursor     = 0;
    f->createTime = FileTimeToU64(entry->creationTime);
    f->modifyTime = FileTimeToU64(entry->lastWriteTime);
    f->filePath   = entry->fileName;

    const int32_t id = f->handleId;
    m_openFiles.emplace(id, std::move(f));
    gfx::fm::detail::UpdateSharedSlotCount(m_sharedSlot, static_cast<uint32_t>(m_openFiles.size()));
    return id;
}

int32_t CPFileManager::OpenArchive(CJArchiveFm* archive, const char* filename, uint32_t access, uint32_t flags) {
    if (!archive) return 0;
    archive->m_bOwnHandle = 1;
    archive->m_pFM        = this;
    archive->m_bWriteMode = ((access >> 30) & 1u) != 0 ? 1 : 0;
    archive->m_hFile      = Open(filename, access, flags);
    archive->m_pBufCur    = archive->m_bWriteMode ? archive->m_buffer : archive->m_pBufEnd;
    return (archive->m_hFile != -1) ? 1 : 0;
}

int32_t CPFileManager::CreateArchive(CJArchiveFm* archive, const char* filename, uint32_t flags) {
    if (!archive) return 0;
    archive->m_bOwnHandle = 1;
    archive->m_pFM        = this;
    archive->m_bWriteMode = 1;
    archive->m_hFile      = Create(filename, flags);
    archive->m_pBufCur    = archive->m_buffer;
    return (archive->m_hFile != -1) ? 1 : 0;
}

int32_t CPFileManager::Create(const char* filename, uint32_t flags) {
    std::scoped_lock lock(m_mutex);
    if (!IsOpenContainer() || !filename) return -1;
    if (!m_readWrite) {
        ReportError(s_szFilesCreateReadOnly, "false", "", 1);
        return -1;
    }

    uint64_t parentBlock = 0;
    std::string leaf;
    if (!ResolvePath(filename, parentBlock, leaf, true)) {
        ReportError(s_szMakePathCreateFail, "false", "", 1);
        return -1;
    }
    // Reference PACK_NAME_MAX (SPackObj.h): names of 0x58+ are refused.
    if (leaf.size() >= 0x58) {
        ReportError(s_szFilesNameTooLong, "false", "", 1);
        return -1;
    }

    gfx::fm::SPackObj existing{};
    uint64_t entryBlock = 0;
    uint32_t entryIdx   = 0;
    const uint64_t now  = CurrentFileTimeU64();

    if (FindEntryInFolder(parentBlock, leaf.c_str(), existing, &entryBlock, &entryIdx)) {
        if (existing.type != static_cast<uint8_t>(gfx::fm::PK2EntryType::File)) {
            ReportError(s_szFilesFolderToFile, "false", "", 1);
            return -1;
        }
        // Reset file data to end of archive on overwrite
        existing.position   = GetContainerFileLength();
        existing.size       = 0;
        existing.modifyTime = now;

        gfx::fm::SPK2Block block{};
        if (!ReadBlock(entryBlock, block)) return -1;
        block.entries[entryIdx] = existing;
        if (!WriteBlock(entryBlock, block)) return -1;
    } else {
        existing.type = static_cast<uint8_t>(gfx::fm::PK2EntryType::File);
        std::snprintf(existing.name, sizeof(existing.name), "%s", leaf.c_str());
        // The folder walk may append a directory block at EOF. Reserve that
        // block before claiming the payload offset, or the first Write
        // overwrites the freshly chained block.
        if (!EnsureFolderHasFreeSlot(parentBlock)) return -1;
        existing.position   = GetContainerFileLength();
        existing.size       = 0;
        existing.createTime = now;
        existing.modifyTime = now;
        if (!InsertEntryInFolder(parentBlock, existing, &entryBlock, &entryIdx)) return -1;
    }

    auto f = std::make_unique<CFMFile2>();
    f->handleId         = m_nextHandleId++;
    f->dataOffset       = existing.position;
    f->entryBlockOffset = entryBlock;
    f->entryIndex       = entryIdx;
    f->fileSize         = 0;
    f->cursor           = 0;
    f->createTime       = existing.createTime;
    f->modifyTime       = existing.modifyTime;
    f->accessMode       = 0x40000000u | flags;
    f->dirty            = true;
    f->filePath         = filename;

    const int32_t id = f->handleId;
    m_openFiles.emplace(id, std::move(f));
    gfx::fm::detail::UpdateSharedSlotCount(m_sharedSlot, static_cast<uint32_t>(m_openFiles.size()));
    return id;
}

bool CPFileManager::IsValidFileEntry(const gfx::fm::SPackObj& entry) {
    if (entry.type != static_cast<uint8_t>(gfx::fm::PK2EntryType::File)) return false;

    const uint64_t fileLength = GetContainerFileLength();
    if (fileLength < sizeof(gfx::fm::SPK2Header) + sizeof(gfx::fm::SPK2Block)) return false;
    if (entry.position < sizeof(gfx::fm::SPK2Header)) return false;
    if (entry.position > fileLength) return false;
    return static_cast<uint64_t>(entry.size) <= fileLength - entry.position;
}

int32_t CPFileManager::Open(const char* filename, uint32_t access, uint32_t flags) {
    std::scoped_lock lock(m_mutex);
    if (!IsOpenContainer() || !filename) return -1;

    if (access == 0x40000000u) {
        return Create(filename, flags);
    }

    gfx::fm::SPackObj entry{};
    uint64_t entryBlock = 0;
    uint32_t entryIdx   = 0;

    bool found = false;
    if (m_indexEnabled) {
        std::string norm;
        const bool hasDrive = (filename[0] == 'Z' || filename[0] == 'z') && filename[1] == ':';
        const bool isAbs = hasDrive || filename[0] == '\\' || filename[0] == '/';
        const char* clean = hasDrive ? (filename + 2) : filename;
        norm = isAbs ? CStringProcess::NormalizePath(clean)
                     : CStringProcess::NormalizePath(m_currentDir.empty() ? std::string(clean) : (m_currentDir + "\\" + clean));
        while (!norm.empty() && norm.front() == '\\') norm.erase(norm.begin());
        for (char& ch : norm) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        auto idxIt = m_pathIndex.find(norm);
        if (idxIt != m_pathIndex.end()) {
            entry      = idxIt->second.obj;
            entryBlock = idxIt->second.entryBlock;
            entryIdx   = idxIt->second.entryIndex;
            found      = true;
        }
    }

    if (!found) {
        uint64_t parentBlock = 0;
        std::string leaf;
        if (!ResolvePath(filename, parentBlock, leaf, false)) {
            // Reference OpenFile: the folder part cannot be entered.
            ReportError(s_szFilesNoFolder, "false", "", 1);
            return -1;
        }
        if (!FindEntryInFolder(parentBlock, leaf.c_str(), entry, &entryBlock, &entryIdx)) {
            // Reference keeps the failed name for later bad-handle captions.
            m_lastName = filename;
            return -1;
        }
    }
    if (entry.type != static_cast<uint8_t>(gfx::fm::PK2EntryType::File)) {
        ReportError(s_szFilesNotAFile, "false", "", 1);
        return -1;
    }
    if (!IsValidFileEntry(entry)) {
        ReportError("Open: file entry range is outside the archive", "false", "", 1);
        return -1;
    }

    auto f = std::make_unique<CFMFile2>();
    f->handleId         = m_nextHandleId++;
    f->dataOffset       = entry.position;
    f->entryBlockOffset = entryBlock;
    f->entryIndex       = entryIdx;
    f->fileSize         = entry.size;
    f->cursor           = 0;
    f->createTime       = entry.createTime;
    f->modifyTime       = entry.modifyTime;
    f->accessMode       = access;
    f->filePath         = filename;

    const int32_t id = f->handleId;
    m_openFiles.emplace(id, std::move(f));
    gfx::fm::detail::UpdateSharedSlotCount(m_sharedSlot, static_cast<uint32_t>(m_openFiles.size()));
    return id;
}

int32_t CPFileManager::Lock() {
    return -1;
}

int32_t CPFileManager::Unlock() {
    return 0;
}

int32_t CPFileManager::Delete(const char* filename) {
    std::scoped_lock lock(m_mutex);
    if (!IsOpenContainer() || !filename) return 0;
    if (!m_readWrite) {
        ReportError(s_szFilesDeleteReadOnly, "false", "", 1);
        return 0;
    }

    const auto reportMissingOrOpen = [this, filename](bool missing) {
        char szText[512]{};
        std::snprintf(szText, sizeof(szText), missing ? s_szFilesDeleteMissing : s_szFilesDeleteOpen,
                      filename);
        ReportError(szText, "false", "", 1);
    };

    uint64_t parentBlock = 0;
    std::string leaf;
    if (!ResolvePath(filename, parentBlock, leaf, false)) {
        reportMissingOrOpen(true);
        return 0;
    }

    gfx::fm::SPackObj entry{};
    uint64_t entryBlock = 0;
    uint32_t entryIdx   = 0;
    if (!FindEntryInFolder(parentBlock, leaf.c_str(), entry, &entryBlock, &entryIdx)) {
        reportMissingOrOpen(true);
        return 0;
    }

    // Reference DeleteFile: an entry with an open handle cannot be deleted.
    for (const auto& [id, openFile] : m_openFiles) {
        (void)id;
        if (openFile->entryBlockOffset == entryBlock && openFile->entryIndex == entryIdx) {
            reportMissingOrOpen(false);
            return 0;
        }
    }

    gfx::fm::SPK2Block block{};
    if (!ReadBlock(entryBlock, block)) return 0;
    const uint64_t preservedNext = block.entries[entryIdx].nextChain;
    std::memset(&block.entries[entryIdx], 0, sizeof(gfx::fm::SPackObj));
    if (entryIdx == gfx::fm::kPK2EntriesPerBlock - 1) {
        block.entries[entryIdx].nextChain = preservedNext;
    }
    return WriteBlock(entryBlock, block) ? 1 : 0;
}

bool CPFileManager::Flush(int32_t hFile) {
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) return false;
    auto& f = it->second;
    if (f->dirty && f->entryBlockOffset != 0 && m_readWrite) {
        gfx::fm::SPK2Block block{};
        if (ReadBlock(f->entryBlockOffset, block)) {
            block.entries[f->entryIndex].position   = f->dataOffset;
            block.entries[f->entryIndex].size       = f->fileSize;
            block.entries[f->entryIndex].createTime = f->createTime;
            block.entries[f->entryIndex].modifyTime = f->modifyTime;
            WriteBlock(f->entryBlockOffset, block);
            f->dirty = false;
        }
    }
    return true;
}

int32_t CPFileManager::Close(int32_t hFile) {
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szFilesCloseUnknown, "false", "", 1);
        return 0;
    }
    Flush(hFile);
    m_openFiles.erase(it);
    gfx::fm::detail::UpdateSharedSlotCount(m_sharedSlot, static_cast<uint32_t>(m_openFiles.size()));
    return 1;
}

int32_t CPFileManager::Read(int32_t hFile, void* buffer, uint32_t bytesToRead, uint32_t* bytesRead) {
    std::scoped_lock lock(m_mutex);
    if (bytesRead) *bytesRead = 0;
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szFilesBadHandle, "false", m_lastName.c_str(), 1);
        return 0;
    }
    if (!buffer) return 0;

    auto& f = it->second;
    if (f->cursor >= f->fileSize) {
        return 1;
    }
    const uint32_t toRead = std::min(bytesToRead, f->fileSize - f->cursor);
    if (!ReadRawAt(f->dataOffset + f->cursor, buffer, toRead)) {
        ReportError(s_szFilesReadFailed, "false", "false", 0);
        return 0;
    }
    f->cursor += toRead;
    if (bytesRead) *bytesRead = toRead;
    return 1;
}

int32_t CPFileManager::Write(int32_t hFile, const void* buffer, uint32_t bytesToWrite, uint32_t* bytesWritten) {
    std::scoped_lock lock(m_mutex);
    if (bytesWritten) *bytesWritten = 0;
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szFilesBadHandle, "false", m_lastName.c_str(), 1);
        return 0;
    }
    if (!buffer || !m_readWrite) return 0;

    auto& f = it->second;
    if ((f->accessMode & 0x40000000u) == 0) {
        ReportError(s_szFilesWriteReadHandle, "false", "", 1);
        return 0;
    }
    if (!WriteRawAt(f->dataOffset + f->cursor, buffer, bytesToWrite)) {
        ReportError(s_szFilesWriteFailed, "false", "false", 0);
        return 0;
    }
    f->cursor += bytesToWrite;
    if (f->cursor > f->fileSize) {
        f->fileSize = f->cursor;
    }
    f->modifyTime = CurrentFileTimeU64();
    f->dirty = true;
    if (bytesWritten) *bytesWritten = bytesToWrite;
    return 1;
}

char* CPFileManager::CmdLinePath() { return gfx::fm::detail::GetCmdLinePathBuffer(); }
char* CPFileManager::CmdLineExe()  { return gfx::fm::detail::GetCmdLineExeBuffer(); }

uint64_t* CPFileManager::GetDirPosition(uint64_t* outPos) {
    std::scoped_lock lock(m_mutex);
    if (outPos) {
        *outPos = m_currentBlockOffset;
    }
    return outPos;
}

int32_t CPFileManager::SetDirPosition(uint64_t pos) {
    std::scoped_lock lock(m_mutex);
    if (!IsOpenContainer()) return 0;
    m_currentBlockOffset = (pos != 0) ? pos : m_rootBlockOffset;
    if (m_currentBlockOffset == m_rootBlockOffset) {
        m_currentDir.clear();
    }
    return 1;
}

int32_t CPFileManager::DirectoryCreate(const char* name) {
    std::scoped_lock lock(m_mutex);
    if (!IsOpenContainer() || !name) return 0;
    if (!m_readWrite) {
        ReportError(s_szDirCreateReadOnly, "false", "", 1);
        return 0;
    }

    uint64_t parentBlock = 0;
    std::string leaf;
    if (!ResolvePath(name, parentBlock, leaf, true)) {
        ReportError(s_szMakePathCreateFail, "false", "", 1);
        return 0;
    }
    if (!leaf.empty() && leaf[0] == '.') {
        ReportError(s_szDirDotName, "false", "", 1);
        return 0;
    }

    gfx::fm::SPackObj existing{};
    if (FindEntryInFolder(parentBlock, leaf.c_str(), existing)) {
        ReportError(s_szDirNameExists, "false", "", 1);
        return 0;
    }

    const uint64_t childBlockOff = AllocateBlock();
    if (childBlockOff == 0) return 0;

    gfx::fm::SPK2Block childBlock{};
    const uint64_t now = CurrentFileTimeU64();
    childBlock.entries[0].type = static_cast<uint8_t>(gfx::fm::PK2EntryType::Folder);
    std::snprintf(childBlock.entries[0].name, sizeof(childBlock.entries[0].name), ".");
    childBlock.entries[0].position   = childBlockOff;
    childBlock.entries[0].createTime = now;
    childBlock.entries[0].modifyTime = now;

    childBlock.entries[1].type = static_cast<uint8_t>(gfx::fm::PK2EntryType::Folder);
    std::snprintf(childBlock.entries[1].name, sizeof(childBlock.entries[1].name), "..");
    childBlock.entries[1].position   = parentBlock;
    childBlock.entries[1].createTime = now;
    childBlock.entries[1].modifyTime = now;

    if (!WriteBlock(childBlockOff, childBlock)) return 0;

    gfx::fm::SPackObj folder{};
    folder.type = static_cast<uint8_t>(gfx::fm::PK2EntryType::Folder);
    std::snprintf(folder.name, sizeof(folder.name), "%s", leaf.c_str());
    folder.position   = childBlockOff;
    folder.createTime = now;
    folder.modifyTime = now;

    return InsertEntryInFolder(parentBlock, folder) ? 1 : 0;
}

int32_t CPFileManager::DirectoryRemove(const char* name) {
    std::scoped_lock lock(m_mutex);
    if (!name) return 0;
    if (IsOpenContainer() && !m_readWrite) {
        // Reference RemoveDirectory reports this (inverted) text for read mode.
        ReportError(s_szDirRemoveReadOnly, "false", "", 1);
        return 0;
    }
    return Delete(name);
}

int32_t CPFileManager::ResetDirectory() {
    std::scoped_lock lock(m_mutex);
    m_currentBlockOffset = m_rootBlockOffset;
    m_currentDir.clear();
    return 1;
}

int32_t CPFileManager::SetDirectory(const char* dir) {
    std::scoped_lock lock(m_mutex);
    if (!IsOpenContainer()) return 0;
    if (!dir || dir[0] == '\0' || std::strcmp(dir, "\\") == 0 || std::strcmp(dir, "/") == 0) {
        m_currentBlockOffset = m_rootBlockOffset;
        m_currentDir.clear();
        return 1;
    }

    std::string_view sv(dir);
    bool isAbsolute = (sv.front() == '\\' || sv.front() == '/');
    if (sv.size() >= 2 && (sv[0] == 'Z' || sv[0] == 'z') && sv[1] == ':') {
        sv.remove_prefix(2);
        isAbsolute = true;
    }
    uint64_t curBlock = isAbsolute ? m_rootBlockOffset : m_currentBlockOffset;
    auto parts = CStringProcess::SplitPath(sv);
    for (const auto& part : parts) {
        gfx::fm::SPackObj entry{};
        if (!FindEntryInFolder(curBlock, part.c_str(), entry) ||
            entry.type != static_cast<uint8_t>(gfx::fm::PK2EntryType::Folder)) {
            ReportError(s_szCPDirChangeFailed, "false", "", 1);
            return 0;
        }
        curBlock = entry.position;
    }

    m_currentBlockOffset = curBlock;
    if (curBlock == m_rootBlockOffset) {
        m_currentDir.clear();
    } else {
        m_currentDir = CStringProcess::NormalizePath(sv);
    }
    return 1;
}

int32_t CPFileManager::GetCurrentPath(int32_t bufSize, char* outBuf) {
    if (!outBuf || bufSize <= 0) return 0;
    std::scoped_lock lock(m_mutex);
    std::string full = "Z:\\";
    if (!m_currentDir.empty()) {
        std::string rel = m_currentDir;
        while (!rel.empty() && rel.front() == '\\') rel.erase(rel.begin());
        if (!rel.empty()) {
            full += rel;
            if (full.back() != '\\') full.push_back('\\');
        }
    }
    if (full.size() >= static_cast<size_t>(bufSize)) {
        outBuf[0] = '\0';
        return 0;
    }
    std::snprintf(outBuf, static_cast<size_t>(bufSize), "%s", full.c_str());
    return static_cast<int32_t>(full.size());
}

int32_t CPFileManager::GetContainerFilename(char* outBuf) {
    if (!outBuf) return 0;
    std::scoped_lock lock(m_mutex);
    const std::string& src = m_virtualPath.empty() ? m_containerPath : m_virtualPath;
    std::snprintf(outBuf, 260, "%s", src.c_str());
    return 1;
}

void* CPFileManager::FindFirstFile(void* searchHandle, const char* pattern, gfx::fm::SFindFileData* outData) {
    std::scoped_lock lock(m_mutex);
    if (!outData) return nullptr;
    if (searchHandle) {
        *static_cast<uint8_t*>(searchHandle) = 0;
    }
    if (!IsOpenContainer()) {
        return searchHandle ? searchHandle : nullptr;
    }

    uint64_t searchBlock = m_currentBlockOffset;
    std::string mask = "*";

    if (pattern && pattern[0] != '\0') {
        std::string norm = CStringProcess::NormalizePath(pattern);
        const size_t slash = norm.find_last_of('\\');
        if (slash != std::string::npos) {
            std::string dirPart = norm.substr(0, slash);
            mask = norm.substr(slash + 1);
            if (mask.empty()) mask = "*";

            uint64_t curBlock = (pattern[0] == '\\' || pattern[0] == '/') ? m_rootBlockOffset : m_currentBlockOffset;
            for (const auto& p : CStringProcess::SplitPath(dirPart)) {
                gfx::fm::SPackObj e{};
                if (!FindEntryInFolder(curBlock, p.c_str(), e) ||
                    e.type != static_cast<uint8_t>(gfx::fm::PK2EntryType::Folder)) {
                    return searchHandle ? searchHandle : nullptr;
                }
                curBlock = e.position;
            }
            searchBlock = curBlock;
        } else {
            mask = norm;
        }
    }

    auto state = std::make_unique<PK2SearchState>();
    state->callerProvided = (searchHandle != nullptr);
    FolderChainWalk walk(GetContainerFileLength());
    uint64_t curBlockOff = searchBlock;
    while (curBlockOff != 0) {
        if (!walk.Visit(curBlockOff)) break;

        gfx::fm::SPK2Block block{};
        if (!ReadBlock(curBlockOff, block)) break;
        for (uint32_t i = 0; i < gfx::fm::kPK2EntriesPerBlock; ++i) {
            const auto& e = block.entries[i];
            if (e.type != static_cast<uint8_t>(gfx::fm::PK2EntryType::Empty) &&
                CStringProcess::WildcardMatch(mask, e.name)) {
                state->matches.push_back(e);
            }
        }
        curBlockOff = block.entries[gfx::fm::kPK2EntriesPerBlock - 1].nextChain;
    }

    if (state->matches.empty()) {
        return searchHandle ? searchHandle : nullptr;
    }

    PK2SearchState* keyPtr = nullptr;
    if (searchHandle) {
        void* key = searchHandle;
        m_searches[key] = std::move(state);
        keyPtr = reinterpret_cast<PK2SearchState*>(key);
    } else {
        PK2SearchState* raw = state.get();
        m_searches[raw] = std::move(state);
        keyPtr = raw;
    }

    if (!FindNextFile(keyPtr, outData)) {
        m_searches.erase(keyPtr);
        return searchHandle ? searchHandle : nullptr;
    }
    return keyPtr;
}

int32_t CPFileManager::FindNextFile(void* searchHandle, gfx::fm::SFindFileData* outData) {
    if (!searchHandle || !outData) return 0;
    std::scoped_lock lock(m_mutex);
    auto it = m_searches.find(searchHandle);
    if (it == m_searches.end()) {
        ReportError(s_szFindEnded, "false", "", 1);
        return 0;
    }
    PK2SearchState* state = it->second.get();
    if (state->index >= state->matches.size()) {
        if (state->callerProvided) {
            *static_cast<uint8_t*>(searchHandle) = 0;
        }
        return 0;
    }

    const auto& e = state->matches[state->index++];
    *outData = {};
    outData->creationTime   = U64ToFileTime(e.createTime);
    outData->lastWriteTime  = U64ToFileTime(e.modifyTime);
    outData->entryPosition  = e.position;
    outData->fileSizeLow    = e.size;
    outData->entryType      = e.type;
    std::snprintf(outData->fileName, sizeof(outData->fileName), "%s", e.name);
    if (state->callerProvided) {
        *static_cast<uint8_t*>(searchHandle) = 1;
    }
    return 1;
}

int32_t CPFileManager::FindClose(void* searchHandle) {
    if (!searchHandle) return 0;
    std::scoped_lock lock(m_mutex);
    m_searches.erase(searchHandle);
    return 1;
}

int32_t CPFileManager::FileNameFromHandle(int32_t hFile, char* outBuf, size_t bufSize) {
    if (!outBuf || bufSize == 0) return 0;
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szFilesBadHandle, "false", m_lastName.c_str(), 1);
        return 0;
    }
    std::snprintf(outBuf, bufSize, "%s", it->second->filePath.c_str());
    return 1;
}

uint32_t CPFileManager::GetFileSize(int32_t hFile, uint32_t* highSize) {
    std::scoped_lock lock(m_mutex);
    if (highSize) *highSize = 0;
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szFilesBadHandle, "false", m_lastName.c_str(), 1);
        return 0xFFFFFFFFu;
    }
    return it->second->fileSize;
}

int32_t CPFileManager::GetFileTime(int32_t hFile, FILETIME* createTime, FILETIME* writeTime) {
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szFilesBadHandle, "false", m_lastName.c_str(), 1);
        return 0;
    }
    if (createTime) *createTime = U64ToFileTime(it->second->createTime);
    if (writeTime)  *writeTime  = U64ToFileTime(it->second->modifyTime);
    return 1;
}

int32_t CPFileManager::SetFileTime(int32_t hFile, const FILETIME* createTime, const FILETIME* writeTime) {
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szFilesBadHandle, "false", m_lastName.c_str(), 1);
        return 0;
    }
    if (createTime) it->second->createTime = FileTimeToU64(*createTime);
    if (writeTime)  it->second->modifyTime = FileTimeToU64(*writeTime);
    it->second->dirty = true;
    return 1;
}

uint32_t CPFileManager::Seek(int32_t hFile, int32_t distance, uint32_t moveMethod) {
    std::scoped_lock lock(m_mutex);
    auto it = m_openFiles.find(hFile);
    if (it == m_openFiles.end()) {
        ReportError(s_szFilesBadHandle, "false", m_lastName.c_str(), 1);
        return 0xFFFFFFFFu;
    }
    auto& f = it->second;

    int64_t next = 0;
    if (moveMethod == 0)      next = distance;                                   // FILE_BEGIN
    else if (moveMethod == 1) next = static_cast<int64_t>(f->cursor) + distance; // FILE_CURRENT
    else if (moveMethod == 2) next = static_cast<int64_t>(f->fileSize) + distance; // FILE_END
    else {
        ReportError(s_szFilesSeekBadMethod, "false", "", 1);
        return 0xFFFFFFFFu;
    }

    if (next < 0) {
        ReportError(s_szFilesSeekBeforeStart, "false", "", 1);
        return 0xFFFFFFFFu;
    }
    // Original compares dwSize as a signed int.
    if (next > static_cast<int64_t>(static_cast<int32_t>(f->fileSize))) {
        ReportError(s_szFilesSeekPastEnd, "false", "", 1);
        return 0xFFFFFFFFu;
    }
    f->cursor = static_cast<uint32_t>(next);
    return f->cursor;
}

HWND CPFileManager::GetHwnd() { return m_hwnd; }
void CPFileManager::SetHwnd(HWND hwnd) { m_hwnd = hwnd; }
void CPFileManager::RegisterErrorHandler(gfx::fm::ErrorHandlerFn cb) { m_errorHandler = cb; }

int32_t CPFileManager::ImportDirectory(const char* srcDir, const char* dstDir, const char* filter, int32_t flags) {
    if (!srcDir || !dstDir) return 0;
    std::error_code ec;
    int32_t imported = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(srcDir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        const std::string fname = entry.path().filename().string();
        if (filter && filter[0] != '\0' && !CStringProcess::WildcardMatch(filter, fname)) {
            continue;
        }
        auto relDir = std::filesystem::relative(entry.path().parent_path(), srcDir, ec).string();
        std::string targetDir = (relDir == "." || relDir.empty()) ? std::string(dstDir) : (std::string(dstDir) + "\\" + relDir);
        if (ImportFile(entry.path().parent_path().string().c_str(), targetDir.c_str(), fname.c_str(), flags)) {
            ++imported;
        }
    }
    return imported;
}

int32_t CPFileManager::ImportFile(const char* srcDir, const char* dstDir, const char* name, int32_t /*flags*/) {
    if (!srcDir || !dstDir) return 0;
    const std::string srcFull = (name && name[0] != '\0') ? (std::filesystem::path(srcDir) / name).string() : std::string(srcDir);
    const std::string dstFull = (name && name[0] != '\0')
        ? ((dstDir[0] != '\0') ? (std::string(dstDir) + "\\" + name) : std::string(name))
        : std::string(dstDir);
    std::ifstream in(srcFull, std::ios::binary);
    if (!in) return 0;
    std::vector<uint8_t> buf((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    const int32_t h = Create(dstFull.c_str(), 0);
    if (h == -1) return 0;
    uint32_t written = 0;
    const int32_t ok = buf.empty() ? 1 : Write(h, buf.data(), static_cast<uint32_t>(buf.size()), &written);
    Close(h);
    return (ok && written == buf.size()) ? 1 : 0;
}

int32_t CPFileManager::ExportDirectory(const char* srcDir, const char* dstDir, const char* filter, int32_t flags) {
    if (!srcDir || !dstDir) return 0;
    CAutoSavePath guard(*this);
    if (!SetDirectory(srcDir)) return 0;

    std::error_code ec;
    std::filesystem::create_directories(dstDir, ec);

    gfx::fm::SFindFileData fd{};
    void* sh = FindFirstFile(nullptr, (filter && filter[0] != '\0') ? filter : "*", &fd);
    if (!sh) return 0;

    int32_t exported = 0;
    do {
        if (fd.entryType == static_cast<uint8_t>(gfx::fm::PK2EntryType::File)) {
            if (ExportFile(srcDir, dstDir, fd.fileName, flags)) {
                ++exported;
            }
        }
    } while (FindNextFile(sh, &fd));
    FindClose(sh);
    return exported;
}

int32_t CPFileManager::ExportFile(const char* srcDir, const char* dstDir, const char* name, int32_t /*flags*/) {
    if (!srcDir || !dstDir) return 0;
    const std::string srcFull = (name && name[0] != '\0')
        ? ((srcDir[0] != '\0') ? (std::string(srcDir) + "\\" + name) : std::string(name))
        : std::string(srcDir);
    const std::string dstFull = (name && name[0] != '\0')
        ? (std::filesystem::path(dstDir) / name).string()
        : std::string(dstDir);
    const int32_t h = Open(srcFull.c_str(), 0x80000000u, 0);
    if (h == -1) return 0;
    const uint32_t sz = GetFileSize(h, nullptr);
    std::vector<uint8_t> buf(sz);
    uint32_t read = 0;
    const int32_t ok = (sz == 0) ? 1 : Read(h, buf.data(), sz, &read);
    Close(h);
    if (!ok || read != sz) return 0;

    std::ofstream out(dstFull, std::ios::binary | std::ios::trunc);
    if (!out) return 0;
    if (!buf.empty()) {
        out.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    }
    return out.good() ? 1 : 0;
}

int32_t CPFileManager::FileExists(const char* name, int32_t /*flags*/) {
    std::scoped_lock lock(m_mutex);
    if (!IsOpenContainer() || !name) return -1;
    if (m_indexEnabled) {
        const bool hasDrive = (name[0] == 'Z' || name[0] == 'z') && name[1] == ':';
        const bool isAbs = hasDrive || name[0] == '\\' || name[0] == '/';
        const char* clean = hasDrive ? (name + 2) : name;
        std::string norm = isAbs ? CStringProcess::NormalizePath(clean)
                                 : CStringProcess::NormalizePath(m_currentDir.empty() ? std::string(clean) : (m_currentDir + "\\" + clean));
        while (!norm.empty() && norm.front() == '\\') norm.erase(norm.begin());
        for (char& ch : norm) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return m_pathIndex.contains(norm) ? 0 : -1;
    }
    uint64_t parentBlock = 0;
    std::string leaf;
    if (!ResolvePath(name, parentBlock, leaf, false)) return -1;
    gfx::fm::SPackObj entry{};
    return FindEntryInFolder(parentBlock, leaf.c_str(), entry) ? 0 : -1;
}

int32_t CPFileManager::Update() {
    std::scoped_lock lock(m_mutex);
    for (auto& [id, _] : m_openFiles) {
        Flush(id);
    }
    return 1;
}

int32_t CPFileManager::GetContainerStatus(gfx::fm::SContainerStatus* outStatus) {
    if (!outStatus) return 0;
    std::scoped_lock lock(m_mutex);
    *outStatus = {};
    outStatus->totalSize   = GetContainerFileLength();
    outStatus->isEncrypted = (m_header.encryption != 0);
    return 1;
}

int32_t CPFileManager::SetVirtualPath(const char* path) {
    std::scoped_lock lock(m_mutex);
    m_virtualPath = path ? path : "";
    return 1;
}

void CPFileManager::IndexFolderRecursive(uint64_t folderBlockOffset, const std::string& prefix,
                                         std::unordered_set<uint64_t>& visited) {
    uint64_t curBlockOff = folderBlockOffset;
    while (curBlockOff != 0) {
        if (!visited.insert(curBlockOff).second) break;

        gfx::fm::SPK2Block block{};
        if (!ReadBlock(curBlockOff, block)) break;
        for (uint32_t i = 0; i < gfx::fm::kPK2EntriesPerBlock; ++i) {
            const auto& e = block.entries[i];
            if (e.type == static_cast<uint8_t>(gfx::fm::PK2EntryType::Empty)) continue;
            if (std::strcmp(e.name, ".") == 0 || std::strcmp(e.name, "..") == 0) continue;

            std::string rel = prefix.empty() ? std::string(e.name) : (prefix + "\\" + e.name);
            for (char& ch : rel) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (e.type == static_cast<uint8_t>(gfx::fm::PK2EntryType::Folder)) {
                if (e.position != 0 && e.position != folderBlockOffset) {
                    IndexFolderRecursive(e.position, rel, visited);
                }
            } else if (e.type == static_cast<uint8_t>(gfx::fm::PK2EntryType::File)) {
                m_pathIndex[rel] = PK2IndexEntry{e, curBlockOff, i};
            }
        }
        curBlockOff = block.entries[gfx::fm::kPK2EntriesPerBlock - 1].nextChain;
    }
}

int32_t CPFileManager::PrepareIndex(int32_t /*flags*/) {
    std::scoped_lock lock(m_mutex);
    if (!IsOpenContainer() || m_indexEnabled) {
        return 0;
    }
    m_pathIndex.clear();
    std::unordered_set<uint64_t> visited;
    IndexFolderRecursive(m_rootBlockOffset, "", visited);
    m_indexEnabled = true;
    return 1;
}

int32_t CPFileManager::ReleaseIndex() {
    std::scoped_lock lock(m_mutex);
    if (!m_indexEnabled) {
        return 0;
    }
    m_pathIndex.clear();
    m_indexEnabled = false;
    return 1;
}
