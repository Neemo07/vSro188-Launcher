// Native File: JMX_Library/NetEngine/FileTransMgr.cpp
// RTTI Class: CFileTransMgr<class CUncompZlib, class CPackerFM> (0x00E1B240)
// VAs: 0x004C9E80, 0x004C9F00, 0x004CA310, 0x004CCA00, 0x004CCAD0, 0x004CD060, 0x004D0B60..0x004D1600, 0x004D5BF0

#include "FileTransMgr.h"
#include "FileSystem.h"
#include "Msg.h"
#include "NetEngine.h"
#include "Pk2Import.h"
#include "third_party/zlib-1.1.4/zlib.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <vector>

namespace {

std::string ToLowerStr(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return s;
}

// FileTransMgrFM.cpp:183 PackCallback: every mount registers the claiming
// handler so pack-level error boxes never appear over the patch UI.
int SuppressPackError(int, const char*, const char*) { return 1; }

// A patch entry is one client file; the largest shipped payload is a few
// megabytes, so a header past this ceiling is torn or corrupt, never real.
constexpr uint32_t kMaxPatchPayloadBytes = 256u * 1024u * 1024u;

} // namespace

// VA: 0x004CCA00
int32_t CUncompZlib::DecompressFile(IFile* file, uint32_t& outUncompressedSize) {
    if (!file || !file->IsValid()) {
        return -15;
    }
    // The sink lives in a file object owned by the session, and a torn-down
    // transfer frees its backing buffer while this completion message is still
    // being handled. Decode a snapshot taken under the file lock, never the
    // raw pointer, so the inflater cannot walk freed memory.
    std::vector<uint8_t> payload;
    if (!file->CopyBacking(payload) || payload.size() < sizeof(uint32_t) + 2u) {
        return -15;
    }
    uint32_t expectedLen = 0;
    std::memcpy(&expectedLen, payload.data(), sizeof(expectedLen));
    if (expectedLen == 0 || expectedLen > kMaxPatchPayloadBytes) {
        return -17;
    }
    void* outBuf = std::malloc(expectedLen);
    if (!outBuf) {
        return -16;
    }
    uLongf    destLen = expectedLen;
    const int zrc     = sro_zlib_uncompress(static_cast<Bytef*>(outBuf),
                                            &destLen,
                                            payload.data() + sizeof(uint32_t),
                                            static_cast<uLong>(payload.size() - sizeof(uint32_t)));
    if (zrc == Z_OK) {
        outUncompressedSize = destLen;
        file->SetBackingBuffer(outBuf, destLen);
        return 0;
    }
    std::free(outBuf);
    if (zrc == Z_BUF_ERROR || zrc == Z_MEM_ERROR) {
        return -16;
    }
    if (zrc == Z_DATA_ERROR) {
        return -17;
    }
    return -15;
}

CPackerFM::~CPackerFM() {
    CloseAll();
}

void CPackerFM::CloseAll() {
    for (auto& [key, fm] : m_mounts) {
        if (fm) {
            fm->CloseContainer();
            GFXDllReleaseObject(fm);
        }
    }
    m_mounts.clear();
}

// VA: 0x004CCAD0
bool CPackerFM::MountRoot(const std::string& clientDir) {
    CloseAll();
    if (clientDir.empty()) {
        return false;
    }
    SetCurrentDirectoryA(clientDir.c_str());

    // Patched records may target a container, so every mount is opened for
    // read/write first and only falls back to read-only when the archive
    // refuses (a loose-file-only patch still works in that case).
    auto openContainer = [](IFileManager* fm, const char* path) {
        if (fm->OpenContainer(path, "169841", 1)) {
            return true;
        }
        return fm->OpenContainer(path, "169841", 0) != 0;
    };

    IFileManager* winFs = nullptr;
    if (GFXDllCreateObject(static_cast<int32_t>(gfx::fm::FileManagerMode::Win32), &winFs, gfx::fm::kDllVersion) != 0 ||
        !winFs) {
        return false;
    }
    winFs->RegisterErrorHandler(&SuppressPackError);
    if (!openContainer(winFs, clientDir.c_str())) {
        GFXDllReleaseObject(winFs);
        return false;
    }
    m_mounts["WINDOWS_FILE_SYSTEM"] = winFs;

    WIN32_FIND_DATAA fd{};
    const HANDLE     hFind = FindFirstFileA("*.pk2", &fd);
    if (hFind == INVALID_HANDLE_VALUE) {
        return true;
    }
    do {
        const std::string fullPk2 = clientDir + "\\" + fd.cFileName;
        IFileManager*     pk2Fm   = nullptr;
        if (GFXDllCreateObject(static_cast<int32_t>(gfx::fm::FileManagerMode::Packed), &pk2Fm, gfx::fm::kDllVersion) !=
                0 ||
            !pk2Fm) {
            FindClose(hFind);
            return false;
        }
        pk2Fm->RegisterErrorHandler(&SuppressPackError);
        if (!openContainer(pk2Fm, fullPk2.c_str())) {
            GFXDllReleaseObject(pk2Fm);
            FindClose(hFind);
            return false;
        }
        m_mounts[ToLowerStr(fd.cFileName)] = pk2Fm;
    } while (FindNextFileA(hFind, &fd));

    FindClose(hFind);
    return true;
}

// VA: 0x004D5BF0
bool CPackerFM::SplitMountAndInnerPath(const std::string& fullPath, std::string& outMountKey, std::string& outInnerPath) {
    if (fullPath.empty()) {
        return false;
    }
    char drive[8]{};
    char dir[MAX_PATH]{};
    char fname[MAX_PATH]{};
    char ext[16]{};
    _splitpath_s(fullPath.c_str(), drive, sizeof(drive), dir, sizeof(dir), fname, sizeof(fname), ext, sizeof(ext));
    const bool isUnc = (fullPath.size() >= 2 && fullPath[0] == '\\' && fullPath[1] == '\\');
    if (drive[0] != '\0' || isUnc) {
        outMountKey  = "WINDOWS_FILE_SYSTEM";
        outInnerPath = fullPath;
        return true;
    }
    const size_t sep = fullPath.find('\\');
    if (sep == std::string::npos || sep == 0 || sep + 1 >= fullPath.size()) {
        return false;
    }
    outMountKey  = ToLowerStr(fullPath.substr(0, sep)) + ".pk2";
    outInnerPath = fullPath.substr(sep + 1);
    return !outInnerPath.empty();
}

IFileManager* CPackerFM::FindMounted(const std::string& key) const {
    auto it = m_mounts.find(key);
    return (it != m_mounts.end()) ? it->second : nullptr;
}

// VA: 0x004CD060
bool CPackerFM::ImportCompletedFile(IFile* memFile, const std::string& virtualOrDiskPath) {
    if (!memFile || !memFile->IsValid()) {
        return false;
    }
    std::string mountKey;
    std::string innerPath;
    if (!SplitMountAndInnerPath(virtualOrDiskPath, mountKey, innerPath)) {
        return false;
    }
    IFileManager* fm = FindMounted(mountKey);
    if (!fm) {
        return false;
    }
    const int32_t hOut = (mountKey == "WINDOWS_FILE_SYSTEM")
                             ? fm->Create(innerPath.c_str(), static_cast<uint32_t>(memFile->GetFileSize()))
                             : CreatePk2File(fm, innerPath, static_cast<uint32_t>(memFile->GetFileSize()));
    if (hOut == -1) {
        return false;
    }
    uint32_t written = 0;
    const int32_t wrRc =
        fm->Write(hOut, memFile->GetBackingPointer(), static_cast<uint32_t>(memFile->GetFileSize()), &written);
    fm->Close(hOut);
    return wrRc == 1;
}

template <typename TDecompressor, typename TPacker>
CFileTransMgr<TDecompressor, TPacker>::~CFileTransMgr() {
    m_queue.clear();
    m_packer.CloseAll();
}

template <typename TDecompressor, typename TPacker>
bool CFileTransMgr<TDecompressor, TPacker>::Initialize(CNetEngine* engine, const std::string& clientRootDir) {
    m_engine = engine;
    m_kind   = 16;
    return m_packer.MountRoot(clientRootDir);
}

template <typename TDecompressor, typename TPacker>
int32_t CFileTransMgr<TDecompressor, TPacker>::StartTransfers(
    uint32_t sessionId, const std::list<FileTransferRequest>& requests) {
    m_queue.clear();
    m_sessionId = 0;
    if (!m_engine || (m_kind & 0x10u) == 0 || sessionId == 0 || requests.empty()) {
        return -1;
    }
    m_sessionId = sessionId;
    m_queue     = requests;
    return DispatchNextFile();
}

template <typename TDecompressor, typename TPacker>
int32_t CFileTransMgr<TDecompressor, TPacker>::DispatchNextFile() {
    if (m_queue.empty() || !m_engine) {
        return static_cast<int32_t>(m_queue.size());
    }
    FileTransferRequest& req = m_queue.front();
    std::string          pathCopy(req.destPath);
    if (!m_engine->OpenFileForSession(m_sessionId, 0, pathCopy, req.expectedSize, 0, 0)) {
        return -1;
    }
    CMsg* reqMsg = m_engine->AllocMsg(0);
    if (!reqMsg) {
        return -1;
    }
    reqMsg->SetMsgID(0x6004u);
    reqMsg->WriteUInt32(req.fileIndex);
    reqMsg->WriteUInt32(req.seekOffset);
    m_engine->SendMsg(m_sessionId, reqMsg);
    m_engine->FreeMsg(reqMsg);
    return static_cast<int32_t>(m_queue.size());
}

template <typename TDecompressor, typename TPacker>
int32_t CFileTransMgr<TDecompressor, TPacker>::OnFileTransferEvent(
    IFile* file, uint32_t sessionId, int32_t status, uint32_t& outUnpackedSize) {
    if (!m_engine) {
        return -1;
    }
    const uint32_t fid = file ? file->GetFileID() : 0;
    int32_t        rc  = -1;
    if (status == 0) {
        if ((m_kind & 1u) != 0) {
            if (m_engine->GetOpenFileHandle(sessionId) != 0xFFFFFFFFu) {
                CMsg* ack = m_engine->AllocMsg(0);
                if (ack) {
                    ack->SetMsgID(0xA004u);
                    ack->WriteUInt8(1);
                    m_engine->SendMsg(sessionId, ack);
                    m_engine->FreeMsg(ack);
                }
            }
            rc = 0;
        }
    } else if (status == 1) {
        if ((m_kind & 0x10u) != 0 && !m_queue.empty()) {
            // The completion is only meaningful while the session still owns the
            // sink it opened; after a dropped connection the file is closed and
            // its buffer freed, so a queued 0x6007 must fail instead of decode.
            if (!file || m_engine->GetOpenFileHandle(sessionId) != file->GetFileID()) {
                m_engine->CloseFileOrSession(sessionId, fid);
                return -1;
            }
            const FileTransferRequest& front = m_queue.front();
            outUnpackedSize                  = static_cast<uint32_t>(file ? file->GetFileSize() : 0);
            // Every patch payload carries a 4-byte uncompressed size followed by
            // a zlib stream; the transfer manager always decodes it.
            if ((front.flags & 1u) != 0) {
                if (TDecompressor::DecompressFile(file, outUnpackedSize) != 0) {
                    m_engine->CloseFileOrSession(m_sessionId, fid);
                    return -1;
                }
            }
            m_packer.ImportCompletedFile(file, front.destPath);
            if (CMsg* ack = m_engine->AllocMsg(0)) {
                ack->SetMsgID(0xA004u);
                ack->WriteUInt8(1);
                m_engine->SendMsg(m_sessionId, ack);
                m_engine->FreeMsg(ack);
            }
            m_queue.pop_front();
            rc = static_cast<int32_t>(m_queue.size());
        }
    }
    m_engine->CloseFileOrSession(m_sessionId, fid);
    return rc;
}

template class CFileTransMgr<CUncompZlib, CPackerFM>;
