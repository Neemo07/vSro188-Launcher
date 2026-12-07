#pragma once

// Native File: Silkroad/Launcher/app/DownloadMgr.cpp (0x43c810..0x43e310)
//
// The reference launcher remembers which patch files it already received, so a
// launcher restarted after an interrupted patch downloads only what is missing.
// The record lives in <clientRoot>\TempPath\DNINF.dat and is keyed by the patch
// version it belongs to; a record of a different version is ignored.
//
// Layout, matching WriteFileInfo / ReadFileInfo (DownloadMgr.cpp:28-76):
//   u32   version
//   byte  2                              (DOWNLOAD_RECORD_FILE)
//   u32   file id
//   u32   file size
//   byte  packed flag
//   u32   len, len + 1 bytes             szName
//   u32   len, len + 1 bytes             szLocalPath
//   u32   len, len + 1 bytes             szPath
//   8     FILETIME of the received file
//   ...   further file records
//   byte  3                              (DOWNLOAD_RECORD_END)

#include <cstddef>
#include <cstdint>
#include <functional>
#include <list>
#include <string>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

class IFileManager;

namespace launcher {

// DownloadMgr.h:36-40 in the reference.
enum : uint8_t {
    kDownloadRecordBegin = 1,
    kDownloadRecordFile  = 2,
    kDownloadRecordEnd   = 3,
};

// One received patch file as the record stores it. The path strings are the
// patch list's dirPath / fileName and are only carried so a record can be
// written back verbatim; matching uses fileId.
struct SPatchResumeEntry {
    uint32_t fileId{0};
    uint32_t sizeBytes{0};
    uint8_t  packedFlag{0};
    std::string dirPath;
    std::string fileName;
    FILETIME receivedTime{};
};

// The DNINF.dat body, version first. Returns false when the buffer is not a
// complete record: a short read, a truncated string, an unknown record type or
// a missing end marker all reject the whole file, which is what the reference's
// LoadInfo cannot do — BUG(LD-109) leaves its loop spinning on a truncated file.
bool ParseResumeRecord(const uint8_t* data, size_t bytes, uint32_t expectedVersion,
                       std::list<SPatchResumeEntry>& out);

// Serializes a record. Empty when there is nothing to save, so the caller can
// delete the file instead; the reference's SaveInfo also writes nothing once
// every announced file arrived (DownloadMgr.cpp:278-279).
bool BuildResumeRecord(uint32_t version, const std::list<SPatchResumeEntry>& entries,
                       std::vector<uint8_t>& out);

// TempPath\DNINF.dat under clientRoot. Empty when clientRoot is empty.
std::string ResumeRecordPath(const std::string& clientRoot);

// Reads the record of exactly this version. A missing file, a foreign version
// and a malformed body all yield an empty list.
std::list<SPatchResumeEntry> LoadResumeRecord(const std::string& clientRoot, uint32_t version);

// Writes the record, or deletes TempPath\DNINF.dat when entries is empty.
bool SaveResumeRecord(const std::string& clientRoot, uint32_t version,
                      const std::list<SPatchResumeEntry>& entries);

// Last write time of the file a patch entry produced: the staged copy under
// TempPath for a loose file, the entry inside its pk2 for a packed one. False
// when the file is not on disk or the archive cannot be queried, which the
// reference treats as "not received" as well (DownloadMgr.cpp:308-330).
bool ReceivedFileTime(const std::string& clientRoot, IFileManager* files,
                      const SPatchResumeEntry& entry, FILETIME& outTime);

// True when the file named by the record is still on disk with the write time
// the record captured, i.e. it does not have to be downloaded again
// (DownloadMgr.cpp:332-338).
bool ResumeEntryStillValid(const std::string& clientRoot, IFileManager* files,
                           const SPatchResumeEntry& entry);

// One entry of the announced patch list, as the resume decision needs it.
struct SPatchResumePlanInput {
    uint32_t fileId{0};
    uint32_t sizeBytes{0};
};

// The resume decision over a whole patch list: `received` lists the record
// entries that are already on disk and must not be requested again,
// `pendingBytes` sums only what is still to download. Kept separate from
// CDownloadWindow so the two rules the reference states — a resumed file is not
// downloaded again, and the disk check covers the pending files
// (DownloadMgr.cpp:145-149) — can be proven without a window.
struct SPatchResumePlan {
    std::list<SPatchResumeEntry> received;
    uint64_t                     pendingBytes{0};
};

// Decides one list against the record. An entry is resumed only when the record
// carries its id and `isStillValid` accepts the recorded entry; the caller
// supplies that predicate because it needs the file manager and the disk.
SPatchResumePlan PlanPatchResume(const std::list<SPatchResumePlanInput>& announced,
                                 const std::list<SPatchResumeEntry>& record,
                                 const std::function<bool(const SPatchResumeEntry&)>& isStillValid);

} // namespace launcher
