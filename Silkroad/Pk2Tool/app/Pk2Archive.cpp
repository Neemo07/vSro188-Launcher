#include "Pk2Archive.h"

#include "GFXFileManager/GFXFileManagerAPI.hpp"
#include "GFXFileManager/IFileManager.hpp"

#include <algorithm>
#include <ostream>
#include <vector>

namespace pk2tool {
namespace {

constexpr char kPassword[] = "169841";
constexpr uint32_t kAccessRead = 0x80000000u;

using CreateFn = int32_t(__stdcall*)(int32_t, IFileManager**, int32_t);

std::string Narrow(const std::filesystem::path& path) {
    return path.string();
}

bool ListFolder(IFileManager* files, const std::string& prefix,
                std::vector<ArchiveEntry>& out, std::string& error) {
    std::string pattern = "\\";
    if (!prefix.empty()) {
        pattern += prefix;
        pattern += "\\";
    }
    pattern += "*";

    gfx::fm::SFindFileData data{};
    void* search = files->FindFirstFile(nullptr, pattern.c_str(), &data);
    if (!search) {
        // An existing but empty folder has no entries to return.
        return true;
    }

    bool ok = true;
    do {
        const std::string name = data.fileName;
        if (name == "." || name == "..") {
            continue;
        }

        ArchiveEntry entry;
        entry.path = prefix.empty() ? name : prefix + "\\" + name;
        entry.type = data.entryType;
        entry.size = data.fileSizeLow;
        entry.creationTime = data.creationTime;
        entry.lastWriteTime = data.lastWriteTime;
        out.push_back(entry);

        if (entry.type == 1 && !ListFolder(files, entry.path, out, error)) {
            ok = false;
            break;
        }
    } while (files->FindNextFile(search, &data));

    files->FindClose(search);
    return ok;
}

std::filesystem::path ExecutableDirectory() {
    std::vector<char> buffer(MAX_PATH);
    for (;;) {
        const DWORD length = ::GetModuleFileNameA(nullptr, buffer.data(),
                                                  static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            return {};
        }
        if (length < buffer.size()) {
            return std::filesystem::path(std::string(buffer.data(), length)).parent_path();
        }
        buffer.resize(buffer.size() * 2);
    }
}

} // namespace

Pk2Archive::~Pk2Archive() {
    Close();
}

bool Pk2Archive::Load(const std::filesystem::path& dll, std::string& error) {
    if (!std::filesystem::is_regular_file(dll)) {
        error = "GFXFileManager.dll not found: " + Narrow(dll);
        return false;
    }
    module_ = ::LoadLibraryA(Narrow(dll).c_str());
    if (!module_) {
        error = "cannot load " + Narrow(dll) + " (error " +
                std::to_string(static_cast<unsigned>(::GetLastError())) + ")";
        return false;
    }
    const auto create = reinterpret_cast<CreateFn>(
        ::GetProcAddress(module_, "GFXDllCreateObject"));
    release_ = reinterpret_cast<ReleaseFn>(
        ::GetProcAddress(module_, "GFXDllReleaseObject"));
    if (!create || !release_) {
        error = "GFXFileManager.dll does not export the 0x1007 entry points";
        return false;
    }
    IFileManager* object = nullptr;
    const int32_t created = create(1, &object, gfx::fm::kDllVersion);
    if (created != 0 || !object) {
        error = "GFXDllCreateObject failed (mode 1, version 0x1007, result " +
                std::to_string(created) + ")";
        return false;
    }
    files_ = object;
    return true;
}

bool Pk2Archive::Open(const std::filesystem::path& archive, std::string& error) {
    Close();
    archive_ = archive;
    if (!std::filesystem::is_regular_file(archive_)) {
        error = "archive not found: " + Narrow(archive_);
        return false;
    }
    if (!Load(ResolveDll(archive_), error)) {
        return false;
    }
    if (!OpenContainer(false, error)) {
        error = "OpenContainer failed for " + Narrow(archive_);
        Close();
        return false;
    }
    return true;
}

bool Pk2Archive::OpenContainer(bool writable, std::string& error) {
    if (!files_) {
        error = "archive is not open";
        return false;
    }
    if (files_->OpenContainer(Narrow(archive_).c_str(), kPassword, writable ? 1 : 0) == 0) {
        writable_ = false;
        return false;
    }
    writable_ = writable;
    return true;
}

bool Pk2Archive::Reopen(bool writable, std::string& error) {
    if (!files_) {
        error = "archive is not open";
        return false;
    }
    files_->CloseContainer();
    writable_ = false;
    if (!OpenContainer(writable, error)) {
        error = writable ? "the archive is locked (close the launcher and retry), or read-only"
                         : "OpenContainer failed";
        return false;
    }
    return true;
}

void Pk2Archive::Close() {
    if (!files_) {
        if (module_) {
            ::FreeLibrary(module_);
            module_ = nullptr;
        }
        writable_ = false;
        return;
    }
    files_->CloseContainer();
    if (release_) {
        release_(files_);
    }
    files_ = nullptr;
    release_ = nullptr;
    if (module_) {
        ::FreeLibrary(module_);
        module_ = nullptr;
    }
    writable_ = false;
}

ReadResult Pk2Archive::Read(const std::string& name, std::string& out, std::string& error) {
    out.clear();
    if (!files_) {
        error = "archive is not open";
        return ReadResult::Failed;
    }
    const int32_t handle = files_->Open(name.c_str(), kAccessRead, 0);
    if (handle < 0) {
        return ReadResult::Missing;
    }
    uint32_t high = 0;
    const uint32_t size = files_->GetFileSize(handle, &high);
    out.assign(size, '\0');
    uint32_t got = 0;
    bool ok = true;
    if (size != 0 && files_->Read(handle, out.data(), size, &got) == 0) {
        error = "read failed: " + name;
        ok = false;
    }
    files_->Close(handle);
    if (!ok) {
        out.clear();
        return ReadResult::Failed;
    }
    out.resize(got);
    return ReadResult::Ok;
}

bool Pk2Archive::Write(const std::string& name, const std::string& data, std::string& error) {
    if (!files_ || !writable_) {
        error = "archive is open read-only";
        return false;
    }
    const int32_t handle = files_->Create(name.c_str(), static_cast<uint32_t>(data.size()));
    if (handle < 0) {
        error = "Create failed: " + name;
        return false;
    }
    bool ok = true;
    if (!data.empty()) {
        uint32_t written = 0;
        if (files_->Write(handle, data.data(), static_cast<uint32_t>(data.size()), &written) == 0) {
            error = "Write failed: " + name;
            ok = false;
        } else if (written != data.size()) {
            error = "short write: " + name + " (" + std::to_string(written) + "/" +
                    std::to_string(data.size()) + ")";
            ok = false;
        }
    }
    files_->Close(handle);
    if (!ok) {
        return false;
    }
    if (files_->Update() == 0) {
        error = "Update failed: " + name;
        return false;
    }
    return true;
}

bool Pk2Archive::List(std::vector<ArchiveEntry>& out, std::string& error) {
    out.clear();
    if (!files_) {
        error = "archive is not open";
        return false;
    }
    return ListFolder(files_, "", out, error);
}

bool Pk2Archive::CopyTo(const std::string& name, std::ostream& out, uint64_t& copied,
                        std::string& error) {
    copied = 0;
    if (!files_) {
        error = "archive is not open";
        return false;
    }

    const int32_t handle = files_->Open(name.c_str(), kAccessRead, 0);
    if (handle < 0) {
        error = "cannot open " + name;
        return false;
    }
    const uint32_t size = files_->GetFileSize(handle, nullptr);
    if (size == 0xFFFFFFFFu) {
        files_->Close(handle);
        error = "cannot size " + name;
        return false;
    }

    std::vector<uint8_t> buffer(256 * 1024);
    uint32_t remaining = size;
    bool ok = true;
    while (remaining > 0) {
        const uint32_t want = std::min<uint32_t>(remaining, static_cast<uint32_t>(buffer.size()));
        uint32_t got = 0;
        if (files_->Read(handle, buffer.data(), want, &got) == 0 || got == 0) {
            error = "read failed: " + name;
            ok = false;
            break;
        }
        out.write(reinterpret_cast<const char*>(buffer.data()), static_cast<std::streamsize>(got));
        if (!out) {
            error = "write failed: " + name;
            ok = false;
            break;
        }
        remaining -= got;
        copied += got;
    }

    files_->Close(handle);
    return ok && remaining == 0;
}

std::filesystem::path Pk2Archive::ResolveDll(const std::filesystem::path& archive) {
    const std::filesystem::path beside = archive.parent_path() / "GFXFileManager.dll";
    if (std::filesystem::is_regular_file(beside)) {
        return beside;
    }
    const std::filesystem::path local = ExecutableDirectory() / "GFXFileManager.dll";
    if (std::filesystem::is_regular_file(local)) {
        return local;
    }
    return beside;
}

bool Pk2Archive::CreateContainer(const std::filesystem::path& archive,
                                 const std::filesystem::path& dll, std::string& error) {
    Pk2Archive temp;
    if (!temp.Load(dll, error)) {
        return false;
    }
    if (temp.files_->CreateContainer(Narrow(archive).c_str(), kPassword, 0) == 0) {
        error = "CreateContainer failed: " + Narrow(archive);
        return false;
    }
    return true;
}

} // namespace pk2tool
