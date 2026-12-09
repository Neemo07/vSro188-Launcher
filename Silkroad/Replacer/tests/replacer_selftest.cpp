// Replacer helper self-test: command contract, SV.T golden blob, Replace.pk
// parser, retry loops, GFX archive round-trip and the full sub_404680 flow.

#include "BlowFish.h"
#include "GFXFileManager/GFXFileManagerAPI.hpp"
#include "GFXFileManager/IFileManager.hpp"
#include "ReplacePackage.h"
#include "ReplacerTexts.h"
#include "ReplacerUi.h"
#include "ReplacerUpdate.h"
#include "ReplacerVersion.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace fs = std::filesystem;
using replacer::ECommandError;
using replacer::EMessageIcon;
using replacer::EPackageResult;
using replacer::SCommandLine;
using replacer::SReplacePackage;
using replacer::SReplaceRecord;
using replacer::SUpdateHooks;
using replacer::SUpdateResult;

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
    if (!condition) {
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }
}

struct RecordingUi final : replacer::IReplacerUi {
    struct SMessage {
        std::string text;
        std::string caption;
        EMessageIcon icon;
    };

    std::vector<SMessage> messages;
    std::vector<std::pair<std::size_t, std::size_t>> progress;
    int hides{0};

    void Message(const std::string& text, const std::string& caption, EMessageIcon icon) override {
        messages.push_back(SMessage{text, caption, icon});
    }
    void SetProgress(std::size_t done, std::size_t total) override {
        progress.emplace_back(done, total);
    }
    void Hide() override { ++hides; }

    bool Has(std::string_view needle) const {
        for (const SMessage& message : messages) {
            if (message.text.find(needle) != std::string::npos) {
                return true;
            }
        }
        return false;
    }
};

struct TempDir {
    fs::path path;

    TempDir() {
        // The tick alone repeats when several fixtures are built in the same
        // millisecond; the counter keeps every path distinct.
        static std::atomic<unsigned long long> sequence{0};
        path = fs::temp_directory_path() /
               ("sro_replacer_" + std::to_string(::GetCurrentProcessId()) + "_" +
                std::to_string(::GetTickCount64()) + "_" + std::to_string(sequence.fetch_add(1)));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
};

fs::path ModuleDir() {
    char buffer[MAX_PATH]{};
    const DWORD length = ::GetModuleFileNameA(nullptr, buffer, static_cast<DWORD>(sizeof(buffer)));
    if (length == 0 || length >= sizeof(buffer)) {
        return fs::current_path();
    }
    return fs::path(std::string(buffer, length)).parent_path();
}

void WriteBytes(const fs::path& path, const std::vector<std::uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

std::vector<std::uint8_t> ReadBytes(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in),
                                     std::istreambuf_iterator<char>());
}

void WriteText(const fs::path& path, std::string_view text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
}

void AppendU32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
    }
}

void AppendString(std::vector<std::uint8_t>& out, const std::string& text) {
    AppendU32(out, static_cast<std::uint32_t>(text.size()));
    if (!text.empty()) {
        out.insert(out.end(), text.begin(), text.end());
        out.push_back(0);
    }
}

// The launcher writer sub_43F9A0: [1], then [2] path file per record, then [3].
std::vector<std::uint8_t> MakePackage(const std::vector<SReplaceRecord>& records) {
    std::vector<std::uint8_t> out{1};
    for (const SReplaceRecord& record : records) {
        out.push_back(2);
        AppendString(out, record.path);
        AppendString(out, record.file);
    }
    out.push_back(3);
    return out;
}

void TestCommandLine() {
    SCommandLine command;
    ECommandError error = ECommandError::None;

    Check(replacer::ParseCommandLine("Silkroad.exe 4194304 2 C:\\Client", command, error),
          "valid command line");
    Check(command.launcherName == "Silkroad.exe", "launcher token");
    Check(command.moduleBase == 4194304, "module base token");
    Check(command.version == 2, "version token");
    Check(command.clientDir == "C:\\Client", "client directory token");

    Check(replacer::ParseCommandLine("Silkroad.exe 4194304 70000 C:\\Client Dir", command, error),
          "client directory with spaces");
    Check(command.version == 70000, "large version parsed");
    Check(command.clientDir == "C:\\Client Dir", "client directory keeps spaces");

    Check(replacer::ParseCommandLine("Silkroad.exe 4 abc C:\\Client", command, error),
          "non-numeric version accepted");
    Check(command.version == 0, "atol non-numeric version is zero");

    const struct {
        const char* line;
        ECommandError error;
    } cases[] = {
        {"", ECommandError::NoCommand},
        {"x", ECommandError::NoCommand},
        {"Silkroad.exe", ECommandError::Code6},
        {"Silkroad.exe 44", ECommandError::Code5},
        {"Silkroad.exe 44 22", ECommandError::Code4},
        {"Silkroad.exe ", ECommandError::Code3},
        {"A 4 ", ECommandError::Code3},
        {"Silkroad.exe 0 22 C:\\Client", ECommandError::Abnormal},
        {"Silkroad.exe 4 22 ", ECommandError::Abnormal},
    };
    for (const auto& item : cases) {
        const bool parsed = replacer::ParseCommandLine(item.line, command, error);
        Check(!parsed && error == item.error, item.line);
    }
}

void TestVersionBlob() {
    std::array<std::uint8_t, replacer::kVersionEntryBytes> blob{};
    Check(replacer::BuildClientVersionBlob(2, blob), "build version blob");

    std::uint32_t header = 0;
    std::memcpy(&header, blob.data(), sizeof(header));
    Check(header == 8, "cipher header is one Blowfish block");

    const std::uint8_t golden[8] = {0x92, 0x6D, 0x5A, 0x1D, 0x24, 0x7F, 0x5B, 0x9F};
    Check(std::memcmp(blob.data() + sizeof(header), golden, sizeof(golden)) == 0,
          "golden ciphertext for version 2");
    Check(blob[12] == 0 && blob[blob.size() - 1] == 0, "entry is zero padded to 1024 bytes");

    CBlowFish cipher;
    cipher.Initialize(reinterpret_cast<const std::uint8_t*>("SILKROAD"), 8);
    std::array<std::uint8_t, 8> plain{};
    cipher.Decode(blob.data() + sizeof(header), plain.data(), plain.size());
    Check(plain[0] == '2' && plain[1] == 0, "blob decrypts to the version text");

    Check(replacer::BuildClientVersionBlob(0, blob), "build version zero");
    std::memcpy(&header, blob.data(), sizeof(header));
    cipher.Decode(blob.data() + sizeof(header), plain.data(), plain.size());
    Check(header == 8 && plain[0] == '0', "zero version round-trips");
}

void TestPackageParser() {
    TempDir temp;
    const fs::path packagePath = temp.path / "Replace.pk";
    SReplacePackage package;
    std::string error;

    WriteBytes(packagePath, MakePackage({{"", "a.txt"}, {"sub", "b.txt"}, {"", "c.txt"}}));
    Check(replacer::LoadReplacePackage(packagePath.string(), package, error) == EPackageResult::Loaded,
          "package loads");
    Check(package.records.size() == 3, "the record before the [3] marker is applied");
    if (package.records.size() == 3) {
        Check(package.records[0].path.empty() && package.records[0].file == "a.txt",
              "root record path");
        Check(package.records[1].path == "sub" && package.records[1].file == "b.txt",
              "subdirectory record path");
        Check(package.records[2].path == "sub" && package.records[2].file == "c.txt",
              "zero path length keeps the previous path on the final record");
    }

    WriteBytes(packagePath, MakePackage({{"sub", "a.txt"}, {"", "b.txt"}, {"", "c.txt"}}));
    Check(replacer::LoadReplacePackage(packagePath.string(), package, error) == EPackageResult::Loaded,
          "stale path package loads");
    Check(package.records.size() == 3 && package.records[1].path == "sub" &&
              package.records[2].path == "sub",
          "zero path length keeps the previous path");

    WriteBytes(packagePath, MakePackage({{"", "Replacer.exe"}, {"", "a.txt"}, {"", "b.txt"}}));
    Check(replacer::LoadReplacePackage(packagePath.string(), package, error) == EPackageResult::Loaded,
          "filter package loads");
    Check(package.records.size() == 2 && package.records[0].file == "a.txt" &&
              package.records[1].file == "b.txt",
          "Replacer.exe is skipped case-insensitively");

    // A package with one record is [1][2]path file[3]; the native reader
    // stages it after reading the [3] marker.
    WriteBytes(packagePath, MakePackage({{"", "only.txt"}}));
    Check(replacer::LoadReplacePackage(packagePath.string(), package, error) == EPackageResult::Loaded,
          "single-record package loads");
    Check(package.records.size() == 1 && package.records[0].file == "only.txt",
          "single-record package keeps its only record");

    WriteBytes(packagePath, MakePackage({}));
    Check(replacer::LoadReplacePackage(packagePath.string(), package, error) == EPackageResult::Loaded,
          "empty package loads");
    Check(package.records.empty(), "empty package has no records");

    WriteBytes(packagePath, {1});
    Check(replacer::LoadReplacePackage(packagePath.string(), package, error) == EPackageResult::Malformed,
          "one-byte package is malformed");

    WriteBytes(packagePath, {1, 2, 0, 0});
    Check(replacer::LoadReplacePackage(packagePath.string(), package, error) == EPackageResult::Malformed,
          "truncated length is malformed");

    WriteBytes(packagePath, {1, 2, 4, 0, 0, 0, 'a', 'b'});
    Check(replacer::LoadReplacePackage(packagePath.string(), package, error) == EPackageResult::Malformed,
          "truncated path is malformed");

    Check(replacer::LoadReplacePackage((temp.path / "absent.pk").string(), package, error) ==
              EPackageResult::Missing,
          "missing package");
}

void TestApplyReplacements() {
    TempDir temp;
    const std::string client = temp.path.string();
    fs::create_directories(temp.path / "TempPath");
    fs::create_directories(temp.path / "TempPath" / "sub");
    fs::create_directories(temp.path / "sub");

    RecordingUi ui;
    SUpdateHooks hooks;
    hooks.sleep = [](unsigned) {};

    WriteText(temp.path / "TempPath" / "a.txt", "new-a");
    WriteText(temp.path / "a.txt", "old-a");
    WriteText(temp.path / "TempPath" / "sub" / "b.txt", "new-b");
    WriteText(temp.path / "sub" / "b.txt", "old-b");

    SReplacePackage package;
    package.records = {{"", "a.txt"}, {"sub", "b.txt"}};
    Check(replacer::ApplyReplacements(client, package, ui, hooks), "apply two records");
    Check(ReadBytes(temp.path / "a.txt") == std::vector<std::uint8_t>({'n', 'e', 'w', '-', 'a'}),
          "root destination replaced");
    Check(ReadBytes(temp.path / "sub" / "b.txt") ==
              std::vector<std::uint8_t>({'n', 'e', 'w', '-', 'b'}),
          "subdirectory destination replaced");
    Check(!fs::exists(temp.path / "TempPath" / "a.txt"), "root source moved");
    Check(!fs::exists(temp.path / "TempPath" / "sub" / "b.txt"), "subdirectory source moved");
    Check(ui.progress.size() == 2 && ui.progress[0] == std::make_pair<std::size_t, std::size_t>(1, 2),
          "progress is one-based");

    RecordingUi missingUi;
    SReplacePackage missing;
    missing.records = {{"", "absent.txt"}};
    Check(!replacer::ApplyReplacements(client, missing, missingUi, hooks), "missing source fails");
    Check(missingUi.Has("Update temp-file [") && missingUi.Has("error_code[7]"),
          "missing source shows the native messages");
    Check(missingUi.hides >= 1, "missing source hides the updater");

    // Delete retry: the destination is locked until the first sleep callback.
    WriteText(temp.path / "TempPath" / "c.txt", "new-c");
    WriteText(temp.path / "c.txt", "old-c");
    HANDLE locked = ::CreateFileA((temp.path / "c.txt").string().c_str(), GENERIC_READ, FILE_SHARE_READ,
                                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    Check(locked != INVALID_HANDLE_VALUE, "lock destination for delete retry");
    int deleteSleeps = 0;
    SUpdateHooks deleteHooks;
    deleteHooks.sleep = [&](unsigned) {
        ++deleteSleeps;
        if (locked != INVALID_HANDLE_VALUE) {
            ::CloseHandle(locked);
            locked = INVALID_HANDLE_VALUE;
        }
    };
    SReplacePackage deletePackage;
    deletePackage.records = {{"", "c.txt"}};
    RecordingUi deleteUi;
    Check(replacer::ApplyReplacements(client, deletePackage, deleteUi, deleteHooks),
          "delete retry succeeds after the lock clears");
    Check(deleteSleeps == 1, "delete retry slept once");
    Check(ReadBytes(temp.path / "c.txt") == std::vector<std::uint8_t>({'n', 'e', 'w', '-', 'c'}),
          "delete retry replacement content");

    // Move retry: the source is locked until the first sleep callback.
    WriteText(temp.path / "TempPath" / "d.txt", "new-d");
    HANDLE lockedSource = ::CreateFileA((temp.path / "TempPath" / "d.txt").string().c_str(), GENERIC_READ,
                                        FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                                        nullptr);
    Check(lockedSource != INVALID_HANDLE_VALUE, "lock source for move retry");
    int moveSleeps = 0;
    SUpdateHooks moveHooks;
    moveHooks.sleep = [&](unsigned) {
        ++moveSleeps;
        if (lockedSource != INVALID_HANDLE_VALUE) {
            ::CloseHandle(lockedSource);
            lockedSource = INVALID_HANDLE_VALUE;
        }
    };
    SReplacePackage movePackage;
    movePackage.records = {{"", "d.txt"}};
    RecordingUi moveUi;
    Check(replacer::ApplyReplacements(client, movePackage, moveUi, moveHooks),
          "move retry succeeds after the lock clears");
    Check(moveSleeps == 1, "move retry slept once");
    Check(ReadBytes(temp.path / "d.txt") == std::vector<std::uint8_t>({'n', 'e', 'w', '-', 'd'}),
          "move retry replacement content");

    // Move exhaustion: 20 attempts, then the native "Failed to Move" message
    // without the extra error_code[7] box.
    WriteText(temp.path / "TempPath" / "e.txt", "new-e");
    HANDLE stuck = ::CreateFileA((temp.path / "TempPath" / "e.txt").string().c_str(), GENERIC_READ,
                                 FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    Check(stuck != INVALID_HANDLE_VALUE, "lock source for move exhaustion");
    int stuckSleeps = 0;
    SUpdateHooks stuckHooks;
    stuckHooks.sleep = [&](unsigned) { ++stuckSleeps; };
    SReplacePackage stuckPackage;
    stuckPackage.records = {{"", "e.txt"}};
    RecordingUi stuckUi;
    Check(!replacer::ApplyReplacements(client, stuckPackage, stuckUi, stuckHooks),
          "move exhaustion fails");
    Check(stuckSleeps == 20, "move retries twenty times");
    Check(stuckUi.Has("Failed to Move "), "move exhaustion message");
    Check(!stuckUi.Has("error_code[7]"), "move exhaustion has no extra error code");
    ::CloseHandle(stuck);
}

// Vendor error reporting stays out of the test console: the handler returns
// 1 (handled), which is the reference pattern's suppression contract.
int SuppressVendorError(int, const char*, const char*) { return 1; }

bool CreateArchive(const fs::path& archive, std::uint16_t version) {
    IFileManager* files = nullptr;
    if (GFXDllCreateObject(1, &files, 0x1007) != 0 || !files) {
        return false;
    }
    files->RegisterErrorHandler(&SuppressVendorError);
    bool ok = files->CreateContainer(archive.string().c_str(), "169841", 1) != 0;
    if (ok) {
        std::array<std::uint8_t, replacer::kVersionEntryBytes> blob{};
        if (!replacer::BuildClientVersionBlob(version, blob)) {
            ok = false;
        } else {
            const std::int32_t handle = files->Create("SV.T", 1024);
            std::uint32_t written = 0;
            ok = handle >= 0 &&
                 files->Write(handle, blob.data(), static_cast<std::uint32_t>(blob.size()),
                              &written) != 0;
            if (handle >= 0) {
                files->Close(handle);
            }
        }
    }
    files->CloseContainer();
    GFXDllReleaseObject(files);
    return ok;
}

bool ReadArchiveVersion(const fs::path& archive, std::uint32_t& version, std::uint32_t& size) {
    IFileManager* files = nullptr;
    if (GFXDllCreateObject(1, &files, 0x1007) != 0 || !files) {
        return false;
    }
    files->RegisterErrorHandler(&SuppressVendorError);
    bool ok = files->OpenContainer(archive.string().c_str(), "169841", 0) != 0;
    if (ok) {
        const std::int32_t handle = files->Open("SV.T", 0x80000000u, 0);
        ok = handle >= 0;
        if (ok) {
            size = files->GetFileSize(handle, nullptr);
            std::vector<std::uint8_t> bytes(size);
            std::uint32_t read = 0;
            ok = files->Read(handle, bytes.data(), size, &read) != 0 && read >= 12;
            files->Close(handle);
            if (ok) {
                CBlowFish cipher;
                cipher.Initialize(reinterpret_cast<const std::uint8_t*>("SILKROAD"), 8);
                std::array<std::uint8_t, 8> plain{};
                cipher.Decode(bytes.data() + 4, plain.data(), plain.size());
                version = static_cast<std::uint32_t>(std::strtoul(
                    reinterpret_cast<const char*>(plain.data()), nullptr, 10));
            }
        }
    }
    files->CloseContainer();
    GFXDllReleaseObject(files);
    return ok;
}

bool WriteArchiveEntry(const fs::path& archive, const std::string& name,
                       const std::vector<std::uint8_t>& bytes) {
    IFileManager* files = nullptr;
    if (GFXDllCreateObject(1, &files, 0x1007) != 0 || !files) {
        return false;
    }
    files->RegisterErrorHandler(&SuppressVendorError);
    bool ok = files->OpenContainer(archive.string().c_str(), "169841", 1) != 0;
    if (ok) {
        const std::int32_t handle =
            files->Create(name.c_str(), static_cast<std::uint32_t>(bytes.size()));
        std::uint32_t written = 0;
        ok = handle >= 0 &&
             files->Write(handle, bytes.data(), static_cast<std::uint32_t>(bytes.size()),
                          &written) != 0;
        if (handle >= 0) {
            files->Close(handle);
        }
    }
    files->CloseContainer();
    GFXDllReleaseObject(files);
    return ok;
}

bool ReadArchiveEntry(const fs::path& archive, const std::string& name,
                      std::vector<std::uint8_t>& bytes) {
    IFileManager* files = nullptr;
    if (GFXDllCreateObject(1, &files, 0x1007) != 0 || !files) {
        return false;
    }
    files->RegisterErrorHandler(&SuppressVendorError);
    bool ok = files->OpenContainer(archive.string().c_str(), "169841", 0) != 0;
    if (ok) {
        const std::int32_t handle = files->Open(name.c_str(), 0x80000000u, 0);
        ok = handle >= 0;
        if (ok) {
            const std::uint32_t size = files->GetFileSize(handle, nullptr);
            bytes.resize(size);
            std::uint32_t read = 0;
            ok = files->Read(handle, bytes.data(), size, &read) != 0 && read == size;
            files->Close(handle);
        }
    }
    files->CloseContainer();
    GFXDllReleaseObject(files);
    return ok;
}

void TestArchiveImport() {
    TempDir temp;
    const fs::path client = temp.path / "client";
    fs::create_directories(client);
    fs::copy_file(ModuleDir() / "GFXFileManager.dll", client / "GFXFileManager.dll",
                  fs::copy_options::overwrite_existing);
    Check(CreateArchive(client / "Data.pk2", 1), "create test Data.pk2");
    Check(WriteArchiveEntry(client / "Data.pk2", "Dungeon\\x.dof", {'o', 'l', 'd'}),
          "seed archive entry");
    fs::create_directories(client / "TempPath" / "Data" / "Dungeon");
    WriteText(client / "TempPath" / "Data" / "Dungeon" / "x.dof", "new-dof");

    RecordingUi ui;
    SUpdateHooks hooks;
    hooks.sleep = [](unsigned) {};
    SReplacePackage package;
    package.records = {{"Data\\Dungeon", "x.dof"}};
    Check(replacer::ApplyReplacements(client.string(), package, ui, hooks),
          "archive record applied");
    std::vector<std::uint8_t> entry;
    Check(ReadArchiveEntry(client / "Data.pk2", "Dungeon\\x.dof", entry),
          "read the archive entry back");
    Check(entry == std::vector<std::uint8_t>({'n', 'e', 'w', '-', 'd', 'o', 'f'}),
          "archive entry replaced");
    Check(!fs::exists(client / "TempPath" / "Data" / "Dungeon" / "x.dof"),
          "archive source removed from TempPath");
    Check(!fs::exists(client / "Data" / "Dungeon" / "x.dof"), "no loose copy written");
    Check(ui.messages.empty(), "archive import has no message boxes");
}

void PrepareClient(const fs::path& client, std::uint16_t version) {
    fs::create_directories(client);
    fs::copy_file(ModuleDir() / "GFXFileManager.dll", client / "GFXFileManager.dll",
                  fs::copy_options::overwrite_existing);
    Check(CreateArchive(client / "Media.pk2", version), "create test archive");
    WriteText(client / "Silkroad.exe", "");
}

void TestWriteClientVersion() {
    TempDir temp;
    const fs::path client = temp.path / "client";
    PrepareClient(client, 99);

    RecordingUi ui;
    Check(replacer::WriteClientVersion(client.string(), 2, ui), "write version through GFXFileManager");
    std::uint32_t version = 0;
    std::uint32_t size = 0;
    Check(ReadArchiveVersion(client / "Media.pk2", version, size), "read version back");
    Check(version == 2, "archive version rewritten");
    Check(size == replacer::kVersionEntryBytes, "archive entry stays 1024 bytes");
    Check(ui.messages.empty(), "successful write has no message boxes");

    TempDir noDll;
    fs::create_directories(noDll.path / "client");
    WriteText(noDll.path / "client" / "Media.pk2", "not an archive");
    RecordingUi noDllUi;
    Check(!replacer::WriteClientVersion((noDll.path / "client").string(), 2, noDllUi),
          "missing DLL fails");
    if (!noDllUi.Has("Failed to load GFXFileManager.dll.")) {
        std::printf("missing DLL diagnostics: %s\n", (noDll.path / "client").string().c_str());
        for (const auto& message : noDllUi.messages) {
            std::printf("  [%s] %s\n", message.caption.c_str(), message.text.c_str());
        }
    }
    Check(noDllUi.Has("Failed to load GFXFileManager.dll."), "missing DLL message");

    TempDir broken;
    const fs::path brokenClient = broken.path / "client";
    fs::create_directories(brokenClient);
    fs::copy_file(ModuleDir() / "GFXFileManager.dll", brokenClient / "GFXFileManager.dll",
                  fs::copy_options::overwrite_existing);
    WriteText(brokenClient / "Media.pk2", "not an archive");
    RecordingUi brokenUi;
    Check(!replacer::WriteClientVersion(brokenClient.string(), 2, brokenUi), "damaged archive fails");
    Check(brokenUi.Has("Media.pk2 file is damaged. Can't save version."), "damaged archive message");
}

void TestRunUpdate() {
    TempDir temp;
    const fs::path client = temp.path / "client";
    PrepareClient(client, 99);
    fs::create_directories(client / "TempPath");
    WriteText(client / "client.exe", "old client");
    WriteText(client / "TempPath" / "a.txt", "new-a");
    WriteText(client / "a.txt", "old-a");
    WriteText(client / "TempPath" / "b.txt", "new-b");
    WriteText(client / "b.txt", "old-b");
    WriteText(client / "TempPath" / "c.txt", "new-c");
    WriteText(client / "c.txt", "old-c");
    WriteBytes(client / "TempPath" / "Replace.pk",
               MakePackage({{"", "a.txt"}, {"", "b.txt"}, {"", "c.txt"}}));

    RecordingUi ui;
    std::string launched;
    SUpdateHooks hooks;
    hooks.sleep = [](unsigned) {};
    hooks.launch = [&](const std::string& commandLine, unsigned long&) {
        launched = commandLine;
        return true;
    };

    SCommandLine command;
    command.launcherName = "Silkroad.exe";
    command.clientDir = client.string();
    command.moduleBase = 4194304;
    command.version = 5;
    const SUpdateResult result = replacer::RunUpdate(command, ui, hooks);
    Check(result.ok, "full update succeeds");
    Check(ReadBytes(client / "a.txt") == std::vector<std::uint8_t>({'n', 'e', 'w', '-', 'a'}),
          "full update replaced a.txt");
    Check(ReadBytes(client / "b.txt") == std::vector<std::uint8_t>({'n', 'e', 'w', '-', 'b'}),
          "full update replaced b.txt");
    Check(ReadBytes(client / "c.txt") == std::vector<std::uint8_t>({'n', 'e', 'w', '-', 'c'}),
          "full update replaced the final record");
    Check(!fs::exists(client / "TempPath" / "Replace.pk"), "Replace.pk removed after success");
    Check(!fs::exists(client / "client.exe"), "client.exe removed");
    Check(launched == (client / "Silkroad.exe").string(), "launcher relaunched");
    std::uint32_t version = 0;
    std::uint32_t size = 0;
    Check(ReadArchiveVersion(client / "Media.pk2", version, size) && version == 5,
          "full update wrote the version");

    // Version truncation: the native sub_403980 takes unsigned __int16.
    WriteText(client / "client.exe", "old client");
    command.version = 70000;
    const SUpdateResult truncated = replacer::RunUpdate(command, ui, hooks);
    Check(truncated.ok, "truncated version update succeeds");
    Check(ReadArchiveVersion(client / "Media.pk2", version, size) && version == 4464,
          "version is truncated to 16 bits");

    // Missing source leaves Replace.pk and client.exe in place.
    RecordingUi missingUi;
    WriteText(client / "client.exe", "old client");
    WriteBytes(client / "TempPath" / "Replace.pk", MakePackage({{"", "missing.txt"}, {"", "x.txt"}}));
    const SUpdateResult missing = replacer::RunUpdate(command, missingUi, hooks);
    Check(!missing.ok, "missing source aborts the update");
    Check(fs::exists(client / "TempPath" / "Replace.pk"), "failed update keeps Replace.pk");
    Check(fs::exists(client / "client.exe"), "failed update keeps client.exe");
    Check(missingUi.Has("Update temp-file ["), "missing source message in full update");

    // Malformed package aborts before client.exe removal.
    RecordingUi malformedUi;
    WriteText(client / "client.exe", "old client");
    WriteBytes(client / "TempPath" / "Replace.pk", {1});
    const SUpdateResult malformed = replacer::RunUpdate(command, malformedUi, hooks);
    Check(!malformed.ok, "malformed package aborts");
    Check(fs::exists(client / "client.exe"), "malformed package keeps client.exe");
    Check(malformedUi.Has("error_code[7]"), "malformed package reports error code 7");

    // Missing launcher after a clean version write.
    RecordingUi launcherUi;
    std::error_code ec;
    fs::remove(client / "Silkroad.exe", ec);
    fs::remove(client / "TempPath" / "Replace.pk", ec);
    const SUpdateResult launcher = replacer::RunUpdate(command, launcherUi, hooks);
    Check(!launcher.ok && launcherUi.Has("Launcher["), "missing launcher message");
}

} // namespace

int main() {
    TestCommandLine();
    TestVersionBlob();
    TestPackageParser();
    TestApplyReplacements();
    TestArchiveImport();
    TestWriteClientVersion();
    TestRunUpdate();

    if (g_failures != 0) {
        std::printf("%d replacer self-test failure(s)\n", g_failures);
        return 1;
    }
    std::printf("replacer self-test passed\n");
    return 0;
}
