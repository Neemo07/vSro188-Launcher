#include "ReplacerUpdate.h"

#include "ReplacerTexts.h"
#include "ReplacerUi.h"
#include "ReplacerVersion.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace replacer {
namespace {

std::string Format(const char* format, ...) {
    va_list args;
    va_start(args, format);
    va_list copy;
    va_copy(copy, args);
    const int length = std::vsnprintf(nullptr, 0, format, copy);
    va_end(copy);
    if (length <= 0) {
        va_end(args);
        return format;
    }
    std::string text(static_cast<std::size_t>(length), '\0');
    std::vsnprintf(text.data(), text.size() + 1u, format, args);
    va_end(args);
    return text;
}

std::string Join(const std::string& left, const std::string& right) {
    return left + "\\" + right;
}

// Replace.pk paths arrive as the server's szPath ("Data\Dungeon", "Music", or
// "." for the client root). Normalize separators so the helper can map them.
std::string NormalizeRelative(std::string path) {
    for (char& c : path) {
        if (c == '/') {
            c = '\\';
        }
    }
    while (!path.empty() && path.front() == '\\') {
        path.erase(path.begin());
    }
    while (!path.empty() && path.back() == '\\') {
        path.pop_back();
    }
    return path == "." ? std::string() : path;
}

// A record path whose first component names an archive in the client root is
// imported into that archive; everything else stays a loose file.
bool SplitArchiveTarget(const std::string& clientDir, const std::string& recordPath,
                        std::string& archiveName, std::string& innerPath) {
    const std::string path = NormalizeRelative(recordPath);
    if (path.empty()) {
        return false;
    }
    const std::size_t slash = path.find('\\');
    const std::string mount = slash == std::string::npos ? path : path.substr(0, slash);
    if (_stricmp(mount.c_str(), "TempPath") == 0) {
        return false;
    }
    const std::string candidate = Join(clientDir, mount + ".pk2");
    if (!FileExists(candidate)) {
        return false;
    }
    archiveName = mount + ".pk2";
    innerPath = slash == std::string::npos ? std::string() : path.substr(slash + 1);
    return true;
}

bool DeleteWithRetries(const std::string& path, const SUpdateHooks& hooks, DWORD& lastError) {
    if (::DeleteFileA(path.c_str())) {
        return true;
    }
    lastError = ::GetLastError();
    for (int attempt = 0; attempt < 20; ++attempt) {
        ::SetFileAttributesA(path.c_str(), FILE_ATTRIBUTE_ARCHIVE);
        if (::DeleteFileA(path.c_str())) {
            return true;
        }
        lastError = ::GetLastError();
        if (hooks.sleep) {
            hooks.sleep(500);
        }
    }
    return false;
}

// The staged tree exists only for the import; empty directories are removed so
// TempPath ends up empty the way the root-only native flow leaves it.
void PruneStagingTree(const std::string& clientDir) {
    std::error_code ec;
    const std::filesystem::path staging = std::filesystem::path(clientDir) / "TempPath";
    std::vector<std::filesystem::path> directories;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(staging, ec)) {
        if (entry.is_directory(ec)) {
            directories.push_back(entry.path());
        }
    }
    std::sort(directories.begin(), directories.end(),
              [](const std::filesystem::path& left, const std::filesystem::path& right) {
                  return left.string().size() > right.string().size();
              });
    for (const std::filesystem::path& directory : directories) {
        std::filesystem::remove(directory, ec);
    }
}

} // namespace

bool FileExists(const std::string& path) {
    WIN32_FIND_DATAA data{};
    const HANDLE found = ::FindFirstFileA(path.c_str(), &data);
    if (found == INVALID_HANDLE_VALUE) {
        return false;
    }
    ::FindClose(found);
    return true;
}

bool ParseCommandLine(std::string_view line, SCommandLine& out, ECommandError& error) {
    out = SCommandLine{};
    error = ECommandError::None;

    if (line.size() < 2) {
        error = ECommandError::NoCommand;
        return false;
    }

    const std::size_t first = line.find(' ');
    if (first == std::string_view::npos) {
        error = ECommandError::Code6;
        return false;
    }
    if (line.size() - (first + 1) < 2) {
        error = ECommandError::Code3;
        return false;
    }

    const std::size_t second = line.find(' ', first + 1);
    if (second == std::string_view::npos) {
        error = ECommandError::Code5;
        return false;
    }
    if (line.size() - (second + 1) < 2) {
        error = ECommandError::Code3;
        return false;
    }

    const std::size_t third = line.find(' ', second + 1);
    if (third == std::string_view::npos) {
        error = ECommandError::Code4;
        return false;
    }

    out.launcherName.assign(line.substr(0, first));
    const std::string moduleText(line.substr(first + 1, second - first - 1));
    const std::string versionText(line.substr(second + 1, third - second - 1));
    out.clientDir.assign(line.substr(third + 1));
    out.moduleBase = std::strtol(moduleText.c_str(), nullptr, 10);
    out.version = static_cast<std::int32_t>(std::strtol(versionText.c_str(), nullptr, 10));

    if (out.clientDir.empty() || out.moduleBase == 0) {
        error = ECommandError::Abnormal;
        return false;
    }
    return true;
}

SUpdateHooks NativeUpdateHooks() {
    SUpdateHooks hooks;
    hooks.sleep = [](unsigned milliseconds) { ::Sleep(milliseconds); };
    hooks.launch = [](const std::string& commandLine, unsigned long& lastError) {
        STARTUPINFOA startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        std::string mutableLine = commandLine;
        if (!::CreateProcessA(nullptr, mutableLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr,
                              &startup, &process)) {
            lastError = ::GetLastError();
            return false;
        }
        ::CloseHandle(process.hThread);
        ::CloseHandle(process.hProcess);
        return true;
    };
    return hooks;
}

bool ApplyReplacements(const std::string& clientDir, const SReplacePackage& package,
                       IReplacerUi& ui, const SUpdateHooks& hooks) {
    const std::size_t total = package.records.size();
    for (std::size_t index = 0; index < total; ++index) {
        const SReplaceRecord& record = package.records[index];
        ui.SetProgress(index + 1u, total);

        const std::string relative = NormalizeRelative(record.path);
        const std::string source =
            Join(Join(clientDir, "TempPath"),
                 relative.empty() ? record.file : Join(relative, record.file));

        if (!FileExists(source)) {
            ui.Message(Format(texts::kDamagedTemp, source.c_str()), texts::kCaption,
                       EMessageIcon::Error);
            ui.Hide();
            ui.Message(Format(texts::kErrorCode, 7), texts::kCaption, EMessageIcon::Error);
            return false;
        }

        std::string archiveName;
        std::string archiveInner;
        if (SplitArchiveTarget(clientDir, record.path, archiveName, archiveInner)) {
            const std::string inner =
                archiveInner.empty() ? record.file : Join(archiveInner, record.file);
            if (!ImportFileIntoArchive(clientDir, archiveName, inner, source, ui)) {
                ui.Hide();
                ui.Message(Format(texts::kErrorCode, 7), texts::kCaption, EMessageIcon::Error);
                return false;
            }
            DWORD lastError = 0;
            if (!DeleteWithRetries(source, hooks, lastError)) {
                ui.Message(Format(texts::kReplaceFailed, source.c_str(),
                                  static_cast<int>(lastError)),
                           texts::kCaption, EMessageIcon::Error);
                ui.Hide();
                ui.Message(Format(texts::kErrorCode, 7), texts::kCaption, EMessageIcon::Error);
                return false;
            }
            continue;
        }

        const std::string destination =
            relative.empty() ? Join(clientDir, record.file)
                             : Join(Join(clientDir, relative), record.file);

        if (FileExists(destination)) {
            if (!::DeleteFileA(destination.c_str())) {
                DWORD lastError = ::GetLastError();
                bool deleted = false;
                for (int attempt = 0; attempt < 20; ++attempt) {
                    ::SetFileAttributesA(destination.c_str(), FILE_ATTRIBUTE_ARCHIVE);
                    if (::DeleteFileA(destination.c_str())) {
                        deleted = true;
                        break;
                    }
                    lastError = ::GetLastError();
                    if (hooks.sleep) {
                        hooks.sleep(500);
                    }
                }
                if (!deleted) {
                    ui.Message(Format(texts::kReplaceFailed, destination.c_str(),
                                      static_cast<int>(lastError)),
                               texts::kCaption, EMessageIcon::Error);
                    ui.Hide();
                    ui.Message(Format(texts::kErrorCode, 7), texts::kCaption, EMessageIcon::Error);
                    return false;
                }
            }
        }

        if (!::MoveFileA(source.c_str(), destination.c_str())) {
            DWORD lastError = ::GetLastError();
            bool moved = false;
            for (int attempt = 0; attempt < 20; ++attempt) {
                if (::MoveFileA(source.c_str(), destination.c_str())) {
                    moved = true;
                    break;
                }
                lastError = ::GetLastError();
                if (hooks.sleep) {
                    hooks.sleep(500);
                }
            }
            if (!moved) {
                ui.Message(Format(texts::kMoveFailed, destination.c_str(),
                                  static_cast<int>(lastError)),
                           texts::kCaption, EMessageIcon::Error);
                return false;
            }
        }
    }
    PruneStagingTree(clientDir);
    return true;
}

SUpdateResult RunUpdate(const SCommandLine& command, IReplacerUi& ui, const SUpdateHooks& hooks) {
    SUpdateResult result;

    // Native mutex presence gate: CreateMutexA(..., "Silkroad Online Launcher")
    // loops while ERROR_ALREADY_EXISTS, then closes the handle immediately.
    HANDLE mutex = nullptr;
    for (;;) {
        mutex = ::CreateMutexA(nullptr, FALSE, texts::kMutex);
        if (mutex == nullptr || ::GetLastError() != ERROR_ALREADY_EXISTS) {
            break;
        }
        ::CloseHandle(mutex);
        mutex = nullptr;
        if (hooks.sleep) {
            hooks.sleep(50);
        }
    }
    if (mutex) {
        ::CloseHandle(mutex);
    }

    const std::string replacePk = Join(Join(command.clientDir, "TempPath"), texts::kReplacePk);
    SReplacePackage package;
    std::string parseError;
    const EPackageResult packageResult = LoadReplacePackage(replacePk, package, parseError);
    if (packageResult == EPackageResult::Malformed) {
        ui.Hide();
        ui.Message(Format(texts::kErrorCode, 7), texts::kCaption, EMessageIcon::Error);
        result.failure = "package: " + parseError;
        return result;
    }

    const bool hadPackage = packageResult == EPackageResult::Loaded;
    if (hadPackage && !package.records.empty() &&
        !ApplyReplacements(command.clientDir, package, ui, hooks)) {
        result.failure = "replacement";
        return result;
    }
    if (hadPackage) {
        ::DeleteFileA(replacePk.c_str());
    }

    ::DeleteFileA(Join(command.clientDir, texts::kClientExe).c_str());

    if (!WriteClientVersion(command.clientDir, static_cast<std::uint16_t>(command.version), ui)) {
        ui.Message(texts::kWriteVersion, texts::kCaption, EMessageIcon::Error);
        result.failure = "version";
        return result;
    }

    const std::string launcher = Join(command.clientDir, command.launcherName);
    if (::GetFileAttributesA(launcher.c_str()) == INVALID_FILE_ATTRIBUTES) {
        ui.Message(Format(texts::kLauncherMissing, launcher.c_str()), texts::kCaption,
                   EMessageIcon::Error);
        result.failure = "launcher-missing";
        return result;
    }
    if (!hooks.launch) {
        result.failure = "launcher-hook";
        return result;
    }

    unsigned long lastError = 0;
    if (!hooks.launch(launcher, lastError)) {
        ui.Message(Format(texts::kLaunchFailed, command.launcherName.c_str()), texts::kCaption,
                   EMessageIcon::Error);
        result.failure = "launcher-exec";
        return result;
    }

    result.ok = true;
    return result;
}

SUpdateResult RunUpdateFromCommandLine(std::string_view line, IReplacerUi& ui) {
    SCommandLine command;
    ECommandError error = ECommandError::None;
    if (!ParseCommandLine(line, command, error)) {
        switch (error) {
        case ECommandError::NoCommand:
            ui.Message(texts::kPleaseExecute, texts::kCaption, EMessageIcon::None);
            break;
        case ECommandError::Code3:
            ui.Hide();
            ui.Message(Format(texts::kErrorCode, 3), texts::kCaption, EMessageIcon::Error);
            break;
        case ECommandError::Code4:
            ui.Hide();
            ui.Message(Format(texts::kErrorCode, 4), texts::kCaption, EMessageIcon::Error);
            break;
        case ECommandError::Code5:
            ui.Hide();
            ui.Message(Format(texts::kErrorCode, 5), texts::kCaption, EMessageIcon::Error);
            break;
        case ECommandError::Code6:
            ui.Hide();
            ui.Message(Format(texts::kErrorCode, 6), texts::kCaption, EMessageIcon::Error);
            break;
        case ECommandError::Abnormal:
            ui.Message(texts::kAbnormal, texts::kWarningCaption, EMessageIcon::Error);
            break;
        case ECommandError::None:
            break;
        }
        SUpdateResult result;
        result.failure = "command";
        return result;
    }

    return RunUpdate(command, ui, NativeUpdateHooks());
}

} // namespace replacer
