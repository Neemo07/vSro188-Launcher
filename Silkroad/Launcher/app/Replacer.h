#pragma once

// Native File: Silkroad.exe sub_435380 (VA: 0x00435380)
// The launcher hands its own restart to the shipped Replacer.exe when the user
// answers the gateway-select prompt with "yes" (sub_437AB0 sets this+1356 and
// copies the decoded gate port into this+1360; sub_4375F0 spawns on shutdown).

#include <cstdint>
#include <string>

namespace launcher {

enum class EReplacerError {
    None,
    MissingFile,  // UILM_MSG_NOTEXITS_REPLACERFILE
    SpawnFailed,  // UILM_MSG_DETECTED_ABNORMAL_REPLACERFILE
};

struct SReplacerResult {
    EReplacerError error{EReplacerError::None};
    uint32_t       lastError{0};
    uint32_t       processId{0};
};

// <clientRoot>\Replacer.exe
[[nodiscard]] std::string ReplacerPath(const std::string& clientRoot);

// Mirrors the native format string "%s %s %d %ld %s": helper path, the launcher
// file name, the module base, the gate port and the client directory.
[[nodiscard]] std::string BuildReplacerCommand(const std::string& clientRoot, uint16_t gatePort);

// VA: 0x00435380. Checks the helper exists, then starts it detached so it can
// restart the launcher once this process is gone.
[[nodiscard]] SReplacerResult LaunchReplacer(const std::string& clientRoot, uint16_t gatePort);

} // namespace launcher
