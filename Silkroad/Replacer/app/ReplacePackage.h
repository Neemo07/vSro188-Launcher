#pragma once

#include <string>
#include <vector>

namespace replacer {

struct SReplaceRecord {
    std::string path;
    std::string file;
};

struct SReplacePackage {
    std::vector<SReplaceRecord> records;
};

enum class EPackageResult {
    Missing,   // no Replace.pk; the helper simply skips the replacement phase
    Loaded,    // parsed (records may be empty)
    Malformed, // truncated or impossible length prefix
};

// Native sub_404680 / sub_403910 / sub_401AF0 reader.
// Layout: [u8 1], then per record [u8 2][u32 pathLen][path+NUL]
// [u32 fileLen][file+NUL], and [u8 3] after the last record. The parser reads
// the second byte as the loop-entry flag (3 means an empty package) and then
// consumes the next record's marker as the current record's terminator, so the
// final record is not returned. A zero length leaves the previous string
// unchanged, matching the native std::string reuse.
EPackageResult LoadReplacePackage(const std::string& path, SReplacePackage& package,
                                  std::string& error);

} // namespace replacer
