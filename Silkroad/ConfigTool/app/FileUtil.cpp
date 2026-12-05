#include "FileUtil.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr uint64_t kMaxToolFileBytes = 256ull * 1024ull * 1024ull;

std::string WideToUtf8(std::wstring_view text) {
    if (text.empty()) {
        return {};
    }
    if (text.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
        return {};
    }
    const auto length = static_cast<int>(text.size());
    const int size = ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), length,
                                           nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return {};
    }
    std::string result(static_cast<size_t>(size), '\0');
    ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), length, result.data(),
                          size, nullptr, nullptr);
    return result;
}

std::wstring Utf8ToWide(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    if (text.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
        return {};
    }
    const auto length = static_cast<int>(text.size());
    const int size = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length,
                                           nullptr, 0);
    if (size <= 0) {
        return {};
    }
    std::wstring result(static_cast<size_t>(size), L'\0');
    ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length, result.data(),
                          size);
    return result;
}

bool WriteBytesNoBackup(const std::filesystem::path& path, std::span<const uint8_t> bytes,
                        std::string& error) {
    const std::filesystem::path temporary(path.wstring() + L".tmp");
    if (!WriteAllBytes(temporary, bytes, error)) {
        return false;
    }
    if (::MoveFileExW(temporary.c_str(), path.c_str(),
                      MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == FALSE) {
        error = "cannot replace " + PathToUtf8(path) + ": " +
                Win32ErrorMessage(::GetLastError());
        ::DeleteFileW(temporary.c_str());
        return false;
    }
    std::vector<uint8_t> check;
    if (!ReadAllBytes(path, check, error)) {
        return false;
    }
    if (check.size() != bytes.size() ||
        !std::equal(check.begin(), check.end(), bytes.begin(), bytes.end())) {
        error = "post-write verification failed for " + PathToUtf8(path);
        return false;
    }
    return true;
}

} // namespace

std::filesystem::path BackupPath(const std::filesystem::path& path) {
    return std::filesystem::path(path.wstring() + L".bak");
}

bool ReadAllBytes(const std::filesystem::path& path, std::vector<uint8_t>& out, std::string& error) {
    out.clear();
    HANDLE file = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = "cannot open " + PathToUtf8(path) + ": " +
                Win32ErrorMessage(::GetLastError());
        return false;
    }

    LARGE_INTEGER size{};
    if (::GetFileSizeEx(file, &size) == FALSE) {
        error = "cannot size " + PathToUtf8(path) + ": " +
                Win32ErrorMessage(::GetLastError());
        ::CloseHandle(file);
        return false;
    }
    if (size.QuadPart < 0 || static_cast<uint64_t>(size.QuadPart) > kMaxToolFileBytes) {
        error = PathToUtf8(path) + " is larger than the 256 MiB tool limit";
        ::CloseHandle(file);
        return false;
    }

    out.resize(static_cast<size_t>(size.QuadPart));
    size_t offset = 0;
    while (offset < out.size()) {
        const size_t remaining = out.size() - offset;
        const DWORD chunk = static_cast<DWORD>(
            (std::min)(remaining, static_cast<size_t>(1024 * 1024)));
        DWORD read = 0;
        if (::ReadFile(file, out.data() + offset, chunk, &read, nullptr) == FALSE || read == 0) {
            error = "cannot read " + PathToUtf8(path) + ": " +
                    Win32ErrorMessage(::GetLastError());
            ::CloseHandle(file);
            out.clear();
            return false;
        }
        offset += read;
    }
    ::CloseHandle(file);
    return true;
}

bool WriteAllBytes(const std::filesystem::path& path, std::span<const uint8_t> bytes,
                   std::string& error) {
    if (bytes.size() > static_cast<size_t>(kMaxToolFileBytes)) {
        error = "refusing to write more than 256 MiB";
        return false;
    }
    HANDLE file = ::CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = "cannot create " + PathToUtf8(path) + ": " +
                Win32ErrorMessage(::GetLastError());
        return false;
    }

    size_t offset = 0;
    while (offset < bytes.size()) {
        const size_t remaining = bytes.size() - offset;
        const DWORD chunk = static_cast<DWORD>(
            (std::min)(remaining, static_cast<size_t>(1024 * 1024)));
        DWORD written = 0;
        if (::WriteFile(file, bytes.data() + offset, chunk, &written, nullptr) == FALSE ||
            written != chunk) {
            error = "cannot write " + PathToUtf8(path) + ": " +
                    Win32ErrorMessage(::GetLastError());
            ::CloseHandle(file);
            ::DeleteFileW(path.c_str());
            return false;
        }
        offset += written;
    }
    if (::FlushFileBuffers(file) == FALSE) {
        error = "cannot flush " + PathToUtf8(path) + ": " +
                Win32ErrorMessage(::GetLastError());
        ::CloseHandle(file);
        ::DeleteFileW(path.c_str());
        return false;
    }
    ::CloseHandle(file);
    return true;
}

bool BackupFile(const std::filesystem::path& path, std::string& error) {
    const DWORD attributes = ::GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD code = ::GetLastError();
        if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) {
            return true;
        }
        error = "cannot inspect " + PathToUtf8(path) + ": " + Win32ErrorMessage(code);
        return false;
    }

    const std::filesystem::path backup = BackupPath(path);
    if (::CopyFileW(path.c_str(), backup.c_str(), FALSE) == FALSE) {
        // A stale read-only backup is the common failure; clear it and retry.
        ::SetFileAttributesW(backup.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (::CopyFileW(path.c_str(), backup.c_str(), FALSE) == FALSE) {
            error = "cannot back up " + PathToUtf8(path) + " to " + PathToUtf8(backup) +
                    ": " + Win32ErrorMessage(::GetLastError());
            return false;
        }
    }
    return true;
}

bool SaveBytesVerified(const std::filesystem::path& path, std::span<const uint8_t> bytes,
                       std::string& error) {
    std::error_code existsError;
    const bool existed = std::filesystem::exists(path, existsError);
    if (existsError) {
        error = "cannot inspect " + PathToUtf8(path) + ": " + existsError.message();
        return false;
    }
    if (existed && !BackupFile(path, error)) {
        return false;
    }

    if (!WriteBytesNoBackup(path, bytes, error)) {
        if (existed) {
            const std::filesystem::path backup = BackupPath(path);
            if (::CopyFileW(backup.c_str(), path.c_str(), FALSE) == FALSE) {
                error += "; restoring the backup also failed: " +
                         Win32ErrorMessage(::GetLastError());
            }
        } else {
            ::DeleteFileW(path.c_str());
        }
        return false;
    }
    return true;
}

bool RestoreBytesFromBackup(const std::filesystem::path& path, std::vector<uint8_t>& out,
                            std::string& error) {
    const std::filesystem::path backup = BackupPath(path);
    if (!ReadAllBytes(backup, out, error)) {
        error = "no usable backup at " + PathToUtf8(backup) + " (" + error + ")";
        return false;
    }
    if (!WriteBytesNoBackup(path, out, error)) {
        return false;
    }
    return true;
}

bool RestoreFromBackup(const std::filesystem::path& path, std::string& error) {
    std::vector<uint8_t> bytes;
    return RestoreBytesFromBackup(path, bytes, error);
}

std::string PathToUtf8(const std::filesystem::path& path) {
    std::string utf8 = Utf8FromWide(path.wstring());
    if (!utf8.empty() || path.empty()) {
        return utf8;
    }
    return path.string();
}

std::filesystem::path PathFromUtf8(const std::string& text) {
    const std::wstring wide = WideFromUtf8(text);
    if (!wide.empty() || text.empty()) {
        return std::filesystem::path(wide);
    }
    return std::filesystem::path(text);
}

std::string Utf8FromWide(std::wstring_view text) {
    return WideToUtf8(text);
}

std::wstring WideFromUtf8(std::string_view text) {
    return Utf8ToWide(text);
}

std::string Win32ErrorMessage(unsigned long code) {
    wchar_t* buffer = nullptr;
    const DWORD length = ::FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::string message;
    if (length != 0 && buffer != nullptr) {
        std::wstring_view view(buffer, length);
        while (!view.empty() && (view.back() == L'\r' || view.back() == L'\n' ||
                                 view.back() == L' ')) {
            view.remove_suffix(1);
        }
        message = WideToUtf8(std::wstring(view));
        ::LocalFree(buffer);
    }
    if (message.empty()) {
        message = "Win32 error " + std::to_string(code);
    }
    return message;
}

std::filesystem::path ExecutableDirectory() {
    std::wstring buffer(32768, L'\0');
    const DWORD length = ::GetModuleFileNameW(nullptr, buffer.data(),
                                              static_cast<DWORD>(buffer.size()));
    if (length == 0 || static_cast<size_t>(length) >= buffer.size()) {
        std::error_code ec;
        return std::filesystem::current_path(ec);
    }
    buffer.resize(length);
    return std::filesystem::path(buffer).parent_path();
}

bool StdoutUsable() {
    const HANDLE handle = ::GetStdHandle(STD_OUTPUT_HANDLE);
    return handle != nullptr && handle != INVALID_HANDLE_VALUE;
}

void PrepareConsoleOutput() {
    if (StdoutUsable()) {
        return;
    }
    if (::AttachConsole(ATTACH_PARENT_PROCESS) == FALSE) {
        return;
    }
    FILE* stream = nullptr;
    freopen_s(&stream, "CONOUT$", "w", stdout);
    freopen_s(&stream, "CONOUT$", "w", stderr);
}
