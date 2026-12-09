// Native File: Silkroad.exe sub_435380 (VA: 0x00435380)
// Behaviour reproduced here:
//   * path = this executable itself (merged build: the updater phase runs from
//     the same binary, selected by the --sro-replacer flag in InitInstance)
//   * GetFileAttributesA == -1  -> UILM_MSG_NOTEXITS_REPLACERFILE
//   * CreateProcessA fails      -> UILM_MSG_DETECTED_ABNORMAL_REPLACERFILE(%d)
//   * command line              -> "<self> --sro-replacer %s %d %ld %s" with the
//                                  launcher file name, the module base, the
//                                  client version, the client dir

#include "Replacer.h"

#include "ClientProcess.h"
#include "StdAfx.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace launcher {

std::string ReplacerPath(const std::string& /*clientRoot*/) {
    // Merged build: the updater is this same executable in replacer mode.
    char modulePath[MAX_PATH]{};
    if (::GetModuleFileNameA(nullptr, modulePath, MAX_PATH) == 0) {
        return {};
    }
    return modulePath;
}

std::string BuildReplacerCommand(const std::string& clientRoot, uint32_t version) {
    // The native launcher prints the 32-bit module handle with %d; x64 builds
    // keep the same textual field by folding the base down to that width.
    const auto moduleBase = static_cast<int32_t>(
        static_cast<uint32_t>(reinterpret_cast<uintptr_t>(::GetModuleHandleA(nullptr))));
    char command[1024]{};
    std::snprintf(command, sizeof(command), "%s --sro-replacer %s %d %lu %s",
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

namespace {

void WriteU32(std::ofstream& out, uint32_t value) {
    const std::array<char, 4> bytes{static_cast<char>(value & 0xFFu),
                                    static_cast<char>((value >> 8) & 0xFFu),
                                    static_cast<char>((value >> 16) & 0xFFu),
                                    static_cast<char>((value >> 24) & 0xFFu)};
    out.write(bytes.data(), bytes.size());
}

} // namespace

// sub_43F9A0: [1], then [2][pathLen][path + NUL][fileLen][file + NUL] for every
// non-packed patch file, then [3]. The path field carries the record's szPath
// (empty for root files), so the helper knows which archive the staged file
// belongs to.
bool WriteReplacePackage(const std::string& clientRoot,
                         const std::list<DownloadPatchFile*>& files) {
    const std::string path = clientRoot + "\\TempPath\\Replace.pk";
    ::DeleteFileA(path.c_str());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }

    out.put(1);
    for (const DownloadPatchFile* file : files) {
        if (file == nullptr || file->packedFlag != 0) {
            continue;
        }
        const char* dir = file->dirPath;
        if (std::strcmp(dir, ".") == 0) {
            dir = "";
        }
        const std::size_t dirLength = std::strlen(dir);
        std::size_t length = 0;
        while (length < sizeof(file->fileName) && file->fileName[length] != '\0') {
            ++length;
        }
        out.put(2);
        WriteU32(out, static_cast<uint32_t>(dirLength));
        if (dirLength != 0) {
            out.write(dir, static_cast<std::streamsize>(dirLength));
            out.put('\0');
        }
        WriteU32(out, static_cast<uint32_t>(length));
        if (length != 0) {
            out.write(file->fileName, static_cast<std::streamsize>(length));
            out.put('\0');
        }
    }
    out.put(3);
    out.flush();
    return out.good();
}

} // namespace launcher
