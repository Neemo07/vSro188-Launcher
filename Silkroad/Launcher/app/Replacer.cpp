// Native File: Silkroad.exe sub_435380 (VA: 0x00435380)
// Behaviour reproduced here:
//   * path = GetClientDir() + "\\Replacer.exe"
//   * GetFileAttributesA == -1  -> UILM_MSG_NOTEXITS_REPLACERFILE
//   * CreateProcessA fails      -> UILM_MSG_DETECTED_ABNORMAL_REPLACERFILE(%d)
//   * command line              -> "%s %s %d %ld %s" with the launcher file name,
//                                  the module base, the client version, the client dir

#include "Replacer.h"

#include "StdAfx.h"

#include <cstdio>

namespace launcher {

std::string ReplacerPath(const std::string& clientRoot) {
    return clientRoot + "\\Replacer.exe";
}

std::string BuildReplacerCommand(const std::string& clientRoot, uint32_t version) {
    // The native launcher prints the 32-bit module handle with %d; x64 builds
    // keep the same textual field by folding the base down to that width.
    const auto moduleBase = static_cast<int32_t>(
        static_cast<uint32_t>(reinterpret_cast<uintptr_t>(::GetModuleHandleA(nullptr))));
    char command[1024]{};
    std::snprintf(command, sizeof(command), "%s %s %d %lu %s",
                  ReplacerPath(clientRoot).c_str(), "Silkroad.exe", moduleBase,
                  static_cast<unsigned long>(version), clientRoot.c_str());
    return command;
}

SReplacerResult LaunchReplacer(const std::string& clientRoot, uint32_t version) {
    SReplacerResult result;
    const std::string path = ReplacerPath(clientRoot);
    if (::GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        result.error = EReplacerError::MissingFile;
        return result;
    }

    std::string command = BuildReplacerCommand(clientRoot, version);
    STARTUPINFOA        startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!::CreateProcessA(path.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                          nullptr, &startup, &process)) {
        result.error     = EReplacerError::SpawnFailed;
        result.lastError = ::GetLastError();
        return result;
    }

    result.processId = process.dwProcessId;
    ::CloseHandle(process.hThread);
    ::CloseHandle(process.hProcess);
    return result;
}

} // namespace launcher
