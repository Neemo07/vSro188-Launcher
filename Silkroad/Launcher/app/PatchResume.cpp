// Native File: Silkroad/Launcher/app/DownloadMgr.cpp (0x43c810..0x43e310)

#include "PatchResume.h"

#include "GFXFileManager/IFileManager.hpp"

#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

namespace launcher {

namespace {

constexpr uint32_t kMaxRecordBytes = 16u * 1024u * 1024u;
constexpr uint32_t kMaxFieldBytes  = 4096u;

void WriteU32(std::vector<uint8_t>& out, uint32_t value) {
    out.push_back(static_cast<uint8_t>(value & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 24) & 0xFFu));
}

uint32_t ReadU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

// WriteInfoString (DownloadMgr.cpp:18-25): the length, then the text with its
// terminator. A zero length stores neither.
void WriteString(std::vector<uint8_t>& out, const std::string& text) {
    WriteU32(out, static_cast<uint32_t>(text.size()));
    if (!text.empty()) {
        out.insert(out.end(), text.begin(), text.end());
        out.push_back(0);
    }
}

// ReadInfoString (DownloadMgr.cpp:44-55). False when the field is truncated or
// larger than any path the record can carry, which the reference does not
// check (BUG(LD-109) copies it into a MAX_PATH field regardless).
bool ReadString(const uint8_t* data, size_t bytes, size_t& offset, std::string& out) {
    if (bytes - offset < 4) {
        return false;
    }
    const uint32_t length = ReadU32(data + offset);
    offset += 4;
    if (length == 0) {
        out.clear();
        return true;
    }
    if (length > kMaxFieldBytes || bytes - offset < static_cast<size_t>(length) + 1) {
        return false;
    }
    out.assign(reinterpret_cast<const char*>(data + offset), length);
    // The terminator is part of the record even though the length excludes it.
    if (data[offset + length] != 0) {
        return false;
    }
    offset += static_cast<size_t>(length) + 1;
    return true;
}

} // namespace

bool ParseResumeRecord(const uint8_t* data, size_t bytes, uint32_t expectedVersion,
                       std::list<SPatchResumeEntry>& out) {
    out.clear();
    if (data == nullptr || bytes < 5) {
        return false;
    }
    size_t offset = 0;
    const uint32_t version = ReadU32(data);
    offset = 4;
    if (version != expectedVersion) {
        return false;
    }
    while (offset < bytes) {
        const uint8_t type = data[offset++];
        if (type == kDownloadRecordEnd) {
            return true;
        }
        if (type != kDownloadRecordFile) {
            return false;
        }
        SPatchResumeEntry entry;
        if (bytes - offset < 9) {
            return false;
        }
        entry.fileId     = ReadU32(data + offset);
        entry.sizeBytes  = ReadU32(data + offset + 4);
        entry.packedFlag = data[offset + 8];
        offset += 9;
        // szName, szLocalPath, szPath in that order (WriteFileInfo, 0x43c540).
        std::string localPath;
        if (!ReadString(data, bytes, offset, entry.fileName) ||
            !ReadString(data, bytes, offset, localPath) ||
            !ReadString(data, bytes, offset, entry.dirPath)) {
            return false;
        }
        if (bytes - offset < 8) {
            return false;
        }
        entry.receivedTime.dwLowDateTime  = ReadU32(data + offset);
        entry.receivedTime.dwHighDateTime = ReadU32(data + offset + 4);
        offset += 8;
        out.push_back(std::move(entry));
    }
    // Ran out of bytes without the end marker, i.e. a truncated record.
    return false;
}

bool BuildResumeRecord(uint32_t version, const std::list<SPatchResumeEntry>& entries,
                       std::vector<uint8_t>& out) {
    out.clear();
    if (entries.empty()) {
        return false;
    }
    out.reserve(entries.size() * 64u + 9u);
    WriteU32(out, version);
    for (const SPatchResumeEntry& entry : entries) {
        out.push_back(kDownloadRecordFile);
        WriteU32(out, entry.fileId);
        WriteU32(out, entry.sizeBytes);
        out.push_back(entry.packedFlag);
        WriteString(out, entry.fileName);
        // The reference computes szLocalPath (where the file was received) while
        // downloading and stores it between szName and szPath. The project
        // derives that path from dirPath and fileName, so the field is written
        // empty; its position is what matters for the layout.
        WriteString(out, std::string());
        WriteString(out, entry.dirPath);
        WriteU32(out, entry.receivedTime.dwLowDateTime);
        WriteU32(out, entry.receivedTime.dwHighDateTime);
    }
    out.push_back(kDownloadRecordEnd);
    return true;
}

std::string ResumeRecordPath(const std::string& clientRoot) {
    if (clientRoot.empty()) {
        return std::string();
    }
    return clientRoot + "\\TempPath\\DNINF.dat";
}

std::list<SPatchResumeEntry> LoadResumeRecord(const std::string& clientRoot, uint32_t version) {
    std::list<SPatchResumeEntry> entries;
    const std::string path = ResumeRecordPath(clientRoot);
    if (path.empty()) {
        return entries;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return entries;
    }
    std::vector<uint8_t> body((std::istreambuf_iterator<char>(in)),
                              std::istreambuf_iterator<char>());
    if (body.empty() || body.size() > kMaxRecordBytes) {
        return entries;
    }
    std::list<SPatchResumeEntry> parsed;
    if (!ParseResumeRecord(body.data(), body.size(), version, parsed)) {
        return entries;
    }
    return parsed;
}

bool SaveResumeRecord(const std::string& clientRoot, uint32_t version,
                      const std::list<SPatchResumeEntry>& entries) {
    const std::string path = ResumeRecordPath(clientRoot);
    if (path.empty()) {
        return false;
    }
    std::vector<uint8_t> body;
    if (!BuildResumeRecord(version, entries, body)) {
        // Nothing left to resume: the reference deletes the file instead of
        // writing an empty one (DownloadMgr.cpp:275-279).
        ::DeleteFileA(path.c_str());
        return true;
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    out.write(reinterpret_cast<const char*>(body.data()),
              static_cast<std::streamsize>(body.size()));
    out.flush();
    return out.good();
}

bool ReceivedFileTime(const std::string& clientRoot, IFileManager* files,
                      const SPatchResumeEntry& entry, FILETIME& outTime) {
    if (entry.packedFlag != 0) {
        // DownloadMgr.cpp:310-311 asks the file manager for the entry inside the
        // archive. The project cannot address one yet, so a packed entry never
        // counts as received and is downloaded again.
        static_cast<void>(clientRoot);
        static_cast<void>(files);
        return false;
    }
    if (clientRoot.empty()) {
        return false;
    }
    std::string path = clientRoot + "\\TempPath\\";
    if (!entry.dirPath.empty() && entry.dirPath != ".") {
        path += entry.dirPath;
        path += "\\";
    }
    path += entry.fileName;
    const HANDLE file = ::CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    FILETIME created{};
    FILETIME accessed{};
    FILETIME written{};
    const bool ok = ::GetFileTime(file, &created, &accessed, &written) != 0;
    ::CloseHandle(file);
    if (!ok) {
        return false;
    }
    outTime = written;
    return true;
}

bool ResumeEntryStillValid(const std::string& clientRoot, IFileManager* files,
                           const SPatchResumeEntry& entry) {
    FILETIME current{};
    if (!ReceivedFileTime(clientRoot, files, entry, current)) {
        return false;
    }
    // IsReceivedFileTime (DownloadMgr.cpp:332-338) compares the low and high
    // halves as they were stored.
    return current.dwLowDateTime == entry.receivedTime.dwLowDateTime &&
           current.dwHighDateTime == entry.receivedTime.dwHighDateTime;
}

SPatchResumePlan PlanPatchResume(
    const std::list<SPatchResumePlanInput>& announced,
    const std::list<SPatchResumeEntry>& record,
    const std::function<bool(const SPatchResumeEntry&)>& isStillValid) {
    SPatchResumePlan plan;
    for (const SPatchResumePlanInput& file : announced) {
        const SPatchResumeEntry* known = nullptr;
        for (const SPatchResumeEntry& entry : record) {
            if (entry.fileId == file.fileId) {
                known = &entry;
                break;
            }
        }
        if (known != nullptr && isStillValid(*known)) {
            plan.received.push_back(*known);
            continue;
        }
        plan.pendingBytes += file.sizeBytes;
    }
    return plan;
}

} // namespace launcher
