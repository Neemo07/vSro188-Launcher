#pragma once

// Thin wrapper over the shipped GFXFileManager.dll (interface 0x1007).
//
// The DLL is loaded at run time, from beside the archive (or beside this
// executable), because the editor also runs against throwaway archives and
// other client folders.  Only the entry points the editor needs are used, so
// the archive format stays the one the client reads.

#include <windows.h>

#include <filesystem>
#include <string>

class IFileManager;

namespace pk2tool {

enum class ReadResult {
    Ok,
    Missing,
    Failed,
};

class Pk2Archive {
public:
    Pk2Archive() = default;
    ~Pk2Archive();

    Pk2Archive(const Pk2Archive&) = delete;
    Pk2Archive& operator=(const Pk2Archive&) = delete;

    bool Open(const std::filesystem::path& archive, std::string& error);
    bool Reopen(bool writable, std::string& error);
    void Close();

    ReadResult Read(const std::string& name, std::string& out, std::string& error);
    bool Write(const std::string& name, const std::string& data, std::string& error);

    bool writable() const { return writable_; }
    const std::filesystem::path& archive() const { return archive_; }

    // Beside the archive, then beside this executable.
    static std::filesystem::path ResolveDll(const std::filesystem::path& archive);

    // Test fixture: builds an empty encrypted archive (password 169841).
    static bool CreateContainer(const std::filesystem::path& archive,
                                const std::filesystem::path& dll, std::string& error);

private:
    using ReleaseFn = int32_t(__stdcall*)(IFileManager*);

    bool Load(const std::filesystem::path& dll, std::string& error);
    bool OpenContainer(bool writable, std::string& error);

    HMODULE module_{nullptr};
    IFileManager* files_{nullptr};
    ReleaseFn release_{nullptr};
    std::filesystem::path archive_;
    bool writable_{false};
};

} // namespace pk2tool
