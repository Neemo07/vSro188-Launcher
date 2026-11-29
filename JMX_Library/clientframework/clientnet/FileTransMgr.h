#pragma once

// Native File: JMX_Library/NetEngine/FileTransMgr.cpp (header companion)
// RTTI Class: CFileTransMgr<class CUncompZlib, class CPackerFM> (VTable VA: 0x00E1B240, 1 method)

#include "GFXFileManager/GFXFileManagerAPI.hpp"
#include "GFXFileManager/IFileManager.hpp"

#include <cstdint>
#include <list>
#include <map>
#include <string>
#include <vector>

class CNetEngine;
class IFile;

struct FileTransferRequest {
    uint32_t    fileIndex{0};
    std::string destPath;
    uint32_t    expectedSize{0};
    uint8_t     flags{0};       // bit 0: unpack/import, bit 1: target inside PK2 archive
    uint32_t    seekOffset{0};
    void*       userEntry{nullptr};
};

// Zlib uncompressed patch payload decoder (VA: 0x004CCA00)
class CUncompZlib {
public:
    // Expects [uint32_t uncompressedSize][zlib compressed payload...]
    static int32_t DecompressFile(IFile* file, uint32_t& outUncompressedSize);
};

// Archive / Win32 filesystem importer via GFXFileManager.dll (VAs: 0x004CCAD0, 0x004CD060, 0x004D5BF0)
class CPackerFM {
public:
    CPackerFM() noexcept = default;
    ~CPackerFM();

    // VA: 0x004CCAD0
    bool MountRoot(const std::string& clientDir);

    void CloseAll();

    // VA: 0x004CD060
    bool ImportCompletedFile(IFile* memFile, const std::string& virtualOrDiskPath);

    // VA: 0x004D5BF0
    static bool SplitMountAndInnerPath(const std::string& fullPath, std::string& outMountKey, std::string& outInnerPath);

    [[nodiscard]] IFileManager* FindMounted(const std::string& key) const;

private:
    std::map<std::string, IFileManager*> m_mounts;
};

// VA: 0x004C9E80, 0x004C9F00, 0x004CA310, 0x004D0B60..0x004D1600
template <typename TDecompressor, typename TPacker>
class CFileTransMgr {
public:
    CFileTransMgr() noexcept = default;
    virtual ~CFileTransMgr();

    // VA: 0x004D0B60
    bool Initialize(CNetEngine* engine, const std::string& clientRootDir);

    // VA: 0x004D0B90
    int32_t StartTransfers(uint32_t sessionId, const std::list<FileTransferRequest>& requests);

    // VA: 0x004D1200
    int32_t DispatchNextFile();

    // VA: 0x004D0C00 / 0x004D1350
    int32_t OnFileTransferEvent(IFile* file, uint32_t sessionId, int32_t status, uint32_t& outUnpackedSize);

    // VA: 0x004D0D00
    const FileTransferRequest* PeekCurrent() const noexcept {
        return m_queue.empty() ? nullptr : &m_queue.front();
    }

    void ClearQueue() noexcept { m_queue.clear(); }
    [[nodiscard]] TPacker& Packer() noexcept { return m_packer; }
    [[nodiscard]] size_t   PendingCount() const noexcept { return m_queue.size(); }

private:
    CNetEngine*                    m_engine{nullptr};
    uint32_t                       m_kind{0};
    std::list<FileTransferRequest> m_queue;
    uint32_t                       m_sessionId{0};
    TPacker                        m_packer;
};
