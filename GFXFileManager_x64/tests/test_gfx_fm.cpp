#include "GFXFileManager/CBlowFish.hpp"
#include "GFXFileManager/CJArchiveFm.hpp"
#include "GFXFileManager/GFXFileManagerAPI.hpp"
#include "GFXFileManager/IFileManager.hpp"
#include "GFXFileManager/PK2Format.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#define TEST_ASSERT(cond)                                                          \
    do {                                                                           \
        if (!(cond)) {                                                             \
            std::cerr << "TEST_ASSERT FAILED at " << __FILE__ << ":" << __LINE__   \
                      << ": " << #cond << "\n";                                    \
            return 1;                                                              \
        }                                                                          \
    } while (false)

namespace {

namespace fs = std::filesystem;

constexpr char kPassword[] = "169841";

// Rewrites one root-block entry in place. The archive must be closed.
template <typename Mutator>
bool PatchRootEntry(const fs::path& archive, uint32_t index, Mutator mutate) {
    std::fstream file(archive, std::ios::in | std::ios::out | std::ios::binary);
    if (!file) return false;

    std::array<uint8_t, CBlowFish::kMaxKeyLen> key{};
    const size_t keyLen = CBlowFish::DerivePK2Key(kPassword, key);
    if (keyLen == 0) return false;
    CBlowFish bf;
    bf.Initialize(key.data(), keyLen);

    gfx::fm::SPK2Block block{};
    file.seekg(static_cast<std::streamoff>(sizeof(gfx::fm::SPK2Header)));
    file.read(reinterpret_cast<char*>(&block), sizeof(block));
    if (!file) return false;

    bf.Decode(reinterpret_cast<const uint8_t*>(&block),
              reinterpret_cast<uint8_t*>(&block), sizeof(block));
    mutate(block.entries[index]);
    bf.Encode(reinterpret_cast<const uint8_t*>(&block),
              reinterpret_cast<uint8_t*>(&block), sizeof(block));

    file.seekp(static_cast<std::streamoff>(sizeof(gfx::fm::SPK2Header)));
    file.write(reinterpret_cast<const char*>(&block), sizeof(block));
    return static_cast<bool>(file);
}

int CheckChainFullCreate(IFileManager* fm) {
    const fs::path archive = fs::temp_directory_path() / "test_gfx_fm_chain_full.pk2";
    const std::string path = archive.string();
    std::remove(path.c_str());

    TEST_ASSERT(fm->CreateContainer(path.c_str(), kPassword, 1) == 1);
    for (int index = 0; index < 20; ++index) {
        char name[32]{};
        std::snprintf(name, sizeof(name), "fill%02d.dat", index);
        const int32_t handle = fm->Create(name, 0);
        TEST_ASSERT(handle > 0);
        const char byte = static_cast<char>('a' + index);
        uint32_t written = 0;
        TEST_ASSERT(fm->Write(handle, &byte, 1, &written) == 1 && written == 1);
        TEST_ASSERT(fm->Close(handle) == 1);
    }

    const int32_t last = fm->Create("last.dat", 0);
    TEST_ASSERT(last > 0);
    const char payload[] = "last-payload";
    uint32_t written = 0;
    TEST_ASSERT(fm->Write(last, payload, sizeof(payload) - 1, &written) == 1);
    TEST_ASSERT(written == sizeof(payload) - 1);
    TEST_ASSERT(fm->Close(last) == 1);
    TEST_ASSERT(fm->CloseContainer() == 1);

    TEST_ASSERT(fm->OpenContainer(path.c_str(), kPassword, 0) == 1);
    for (int index = 0; index < 20; ++index) {
        char name[32]{};
        std::snprintf(name, sizeof(name), "fill%02d.dat", index);
        TEST_ASSERT(fm->FileExists(name, 0) == 0);
    }
    const int32_t read = fm->Open("last.dat", 0x80000000u, 0);
    TEST_ASSERT(read > 0);
    char readBack[sizeof(payload)]{};
    uint32_t got = 0;
    TEST_ASSERT(fm->Read(read, readBack, sizeof(payload) - 1, &got) == 1);
    TEST_ASSERT(got == sizeof(payload) - 1 &&
                std::memcmp(readBack, payload, sizeof(payload) - 1) == 0);
    TEST_ASSERT(fm->Close(read) == 1);
    TEST_ASSERT(fm->CloseContainer() == 1);

    std::remove(path.c_str());
    return 0;
}

int CheckChainCycle(IFileManager* fm) {
    const fs::path archive = fs::temp_directory_path() / "test_gfx_fm_cycle.pk2";
    const std::string path = archive.string();
    std::remove(path.c_str());

    TEST_ASSERT(fm->CreateContainer(path.c_str(), kPassword, 1) == 1);
    const int32_t handle = fm->Create("cycle.dat", 0);
    TEST_ASSERT(handle > 0);
    uint32_t written = 0;
    TEST_ASSERT(fm->Write(handle, "x", 1, &written) == 1 && written == 1);
    TEST_ASSERT(fm->Close(handle) == 1);
    TEST_ASSERT(fm->CloseContainer() == 1);

    TEST_ASSERT(PatchRootEntry(archive, 19, [](gfx::fm::SPackObj& entry) {
        entry.nextChain = sizeof(gfx::fm::SPK2Header);
    }));

    TEST_ASSERT(fm->OpenContainer(path.c_str(), kPassword, 0) == 1);
    gfx::fm::SFindFileData data{};
    void* search = fm->FindFirstFile(nullptr, "*", &data);
    TEST_ASSERT(search != nullptr);
    TEST_ASSERT(fm->FindClose(search) == 1);
    TEST_ASSERT(fm->CloseContainer() == 1);

    std::remove(path.c_str());
    return 0;
}

int CheckEntryBounds(IFileManager* fm) {
    const fs::path archive = fs::temp_directory_path() / "test_gfx_fm_bounds.pk2";
    const std::string path = archive.string();
    std::remove(path.c_str());

    TEST_ASSERT(fm->CreateContainer(path.c_str(), kPassword, 1) == 1);
    const int32_t handle = fm->Create("huge.bin", 0);
    TEST_ASSERT(handle > 0);
    uint32_t written = 0;
    TEST_ASSERT(fm->Write(handle, "data", 4, &written) == 1 && written == 4);
    TEST_ASSERT(fm->Close(handle) == 1);
    TEST_ASSERT(fm->CloseContainer() == 1);

    TEST_ASSERT(PatchRootEntry(archive, 1, [](gfx::fm::SPackObj& entry) {
        entry.size = 0xFFFFFFFFu;
    }));

    TEST_ASSERT(fm->OpenContainer(path.c_str(), kPassword, 0) == 1);
    TEST_ASSERT(fm->Open("huge.bin", 0x80000000u, 0) == -1);
    TEST_ASSERT(fm->FileExists("huge.bin", 0) == 0);
    TEST_ASSERT(fm->CloseContainer() == 1);

    std::remove(path.c_str());
    return 0;
}

} // namespace

// Vendor error reporting capture (Phase 67): the handler returns 1 (handled),
// which suppresses the message box exactly as the reference pattern allows.
struct CapturedError {
    int         code;
    std::string text;
    std::string context;
};
std::vector<CapturedError> g_capturedErrors;

int CaptureError(int code, const char* message, const char* context) {
    g_capturedErrors.push_back({code, message ? message : "", context ? context : ""});
    return 1;
}

bool CapturedTextIs(const char* expected) {
    return std::any_of(g_capturedErrors.begin(), g_capturedErrors.end(),
                       [expected](const CapturedError& e) { return e.text == expected; });
}

int main() {
    std::cout << std::unitbuf;
    _putenv("GFXFM_NO_MSGBOX=1");
    std::cout << "[1] Testing CBlowFish + Joymax PK2 key derivation...\n";
    std::array<uint8_t, CBlowFish::kMaxKeyLen> key{};
    const size_t keyLen = CBlowFish::DerivePK2Key("169841", key);
    TEST_ASSERT(keyLen == 6);

    CBlowFish bf;
    bf.Initialize(key.data(), keyLen);
    uint8_t plain[16] = "Joymax Pak File";
    uint8_t enc[16]{};
    uint8_t dec[16]{};
    bf.Encode(plain, enc, sizeof(plain));
    bf.Decode(enc, dec, sizeof(enc));
    TEST_ASSERT(std::memcmp(plain, dec, sizeof(plain)) == 0);
    std::cout << "    Blowfish round-trip OK.\n";

    std::cout << "[2] Testing GFXDllCreateObject for Modes 1, 2, 3 and version check...\n";
    IFileManager* badVer = reinterpret_cast<IFileManager*>(0x1);
    GFXDllCreateObject(1, &badVer, 0x1006);
    TEST_ASSERT(badVer == nullptr);

    IFileManager* fm1 = nullptr;
    IFileManager* fm2 = nullptr;
    IFileManager* fm3 = nullptr;
    GFXDllCreateObject(1, &fm1, 0x1007);
    GFXDllCreateObject(2, &fm2, 0x1007);
    GFXDllCreateObject(3, &fm3, 0x1007);
    TEST_ASSERT(fm1 && fm1->Mode() == 1 && fm1->GetVersion() == 0x1007 && fm1->CheckVersion(0x1007) == 1);
    TEST_ASSERT(fm2 && fm2->Mode() == 2 && fm2->GetVersion() == 0x1007);
    TEST_ASSERT(fm3 && fm3->Mode() == 3 && fm3->GetVersion() == 0x1007);
    fm1->RegisterErrorHandler(&CaptureError);
    fm2->RegisterErrorHandler(&CaptureError);
    fm3->RegisterErrorHandler(&CaptureError);

    TEST_ASSERT(fm2->ConfigSet(2, 1) == 0);
    TEST_ASSERT(fm2->Open("nonexistent_host_file_123.bin", 0x80000000u, 0) == -1);
    TEST_ASSERT(fm2->FileExists("nonexistent_host_file_123.bin", 0) == -1);
    // CW bad-handle reads report the vendor text through the handler, no box.
    g_capturedErrors.clear();
    TEST_ASSERT(fm2->GetFileSize(4242, nullptr) == 0xFFFFFFFFu);
    TEST_ASSERT(CapturedTextIs("\xC0\xAF\xC8\xBF\xC7\xCF\xC1\xF6 \xBE\xCA\xC0\xBA \xC6\xC4\xC0\xCF \xB0\xB4\xC3\xBC "
                               "\xC0\xCC\xB4\xD9."));
    {
        const auto wdir = std::filesystem::temp_directory_path() / "test_gfx_fm_win32_dir";
        std::filesystem::remove_all(wdir);
        const std::string wdirStr = wdir.string();
        TEST_ASSERT(fm2->CreateContainer(wdirStr.c_str(), nullptr, 0) == 1);
        const int32_t hw = fm2->Create("sample.txt", 0);
        TEST_ASSERT(hw > 0);
        uint32_t wwritten = 0;
        const char* wmsg = "win32mode";
        TEST_ASSERT(fm2->Write(hw, wmsg, 9, &wwritten) == 1 && wwritten == 9);
        TEST_ASSERT(fm2->Close(hw) == 1);
        TEST_ASSERT(fm2->FileExists("sample.txt", 0) == 0);
        uint8_t callerSearchW[gfx::fm::kSearchHandleSize]{};
        gfx::fm::SFindFileData wfd{};
        void* wsh = fm2->FindFirstFile(callerSearchW, "*.txt", &wfd);
        TEST_ASSERT(wsh == callerSearchW && std::string(wfd.fileName) == "sample.txt" && wfd.entryType == 2);
        TEST_ASSERT(fm2->FindClose(wsh) == 1);
        TEST_ASSERT(fm2->CloseContainer() == 1);
        std::filesystem::remove_all(wdir);
    }
    TEST_ASSERT(fm3->Open("nonexistent_net_file_123.bin", 0x80000000u, 0) == -1);
    TEST_ASSERT(fm3->FileExists("nonexistent_net_file_123.bin", 0) == -1);

    GFXDllReleaseObject(fm2);
    GFXDllReleaseObject(fm3);
    std::cout << "    Factory & mode checks OK.\n";

    std::cout << "[3] Testing CPFileManager encrypted PK2 container round-trip...\n";
    const std::filesystem::path pk2File = std::filesystem::temp_directory_path() / "test_gfx_fm_x64.pk2";
    const std::string pk2PathStr = pk2File.string();
    const char* pk2Path = pk2PathStr.c_str();
    std::remove(pk2Path);

    TEST_ASSERT(fm1->CreateContainer(pk2Path, "169841", 1) == 1);
    TEST_ASSERT(fm1->IsOpenContainer() == 1);

    int32_t encFlag = 0;
    TEST_ASSERT(fm1->ConfigGet(3, &encFlag) == 1 && encFlag == 1);

    gfx::fm::GFXFMInfoEntry info{};
    GFXFMInfo(&info, 0);
    TEST_ASSERT(info.activeFlag == 1 && info.mode == 1);

    TEST_ASSERT(fm1->DirectoryCreate("server_dep\\silkroad") == 1);
    const int32_t hWrite = fm1->Create("server_dep\\silkroad\\type.txt", 0);
    TEST_ASSERT(hWrite > 0);
    const std::string payload = "Language = \"English\"\nVersion = 188\n";
    uint32_t written = 0;
    TEST_ASSERT(fm1->Write(hWrite, payload.data(), static_cast<uint32_t>(payload.size()), &written) == 1);
    TEST_ASSERT(written == payload.size());
    TEST_ASSERT(fm1->Close(hWrite) == 1);
    TEST_ASSERT(fm1->CloseContainer() == 1);

    // Reject wrong password (reported through the handler, no box).
    g_capturedErrors.clear();
    TEST_ASSERT(fm1->OpenContainer(pk2Path, "wrong_pass", 0) == 0);
    TEST_ASSERT(CapturedTextIs("\xBE\xCF\xC8\xA3\xB0\xA1 \xC6\xB2\xB8\xB3\xB4\xCF\xB4\xD9."));
    // Open with correct password
    TEST_ASSERT(fm1->OpenContainer(pk2Path, "169841", 0) == 1);
    // CRT _access semantics: 0 = exists, -1 = missing
    TEST_ASSERT(fm1->FileExists("server_dep\\silkroad\\type.txt", 0) == 0);
    TEST_ASSERT(fm1->FileExists("server_dep\\silkroad\\missing.txt", 0) == -1);
    TEST_ASSERT(fm1->Open("server_dep\\silkroad\\missing.txt", 0x80000000u, 0) == -1);

    // PrepareIndex / ReleaseIndex (slot [53] / [54])
    TEST_ASSERT(fm1->PrepareIndex(2) == 1);
    TEST_ASSERT(fm1->PrepareIndex(2) == 0); // already indexed
    TEST_ASSERT(fm1->FileExists("server_dep\\silkroad\\type.txt", 0) == 0);

    // CJArchiveFm OpenArchive (slot [10])
    CJArchiveFm ar{};
    TEST_ASSERT(fm1->OpenArchive(&ar, "server_dep\\silkroad\\type.txt", 0x80000000u, 0) == 1);
    TEST_ASSERT(ar.IsOpen() && !ar.IsWriteMode() && ar.m_pFM == fm1);
    TEST_ASSERT(fm1->Close(ar.m_hFile) == 1);
    ar.m_hFile = -1;

    const int32_t hRead = fm1->Open("server_dep\\silkroad\\type.txt", 0x80000000u, 0);
    TEST_ASSERT(hRead > 0);
    TEST_ASSERT(fm1->GetFileSize(hRead, nullptr) == payload.size());

    std::string readBack(payload.size(), '\0');
    uint32_t bytesRead = 0;
    TEST_ASSERT(fm1->Read(hRead, readBack.data(), static_cast<uint32_t>(readBack.size()), &bytesRead) == 1);
    TEST_ASSERT(bytesRead == payload.size() && readBack == payload);

    // Seek test
    TEST_ASSERT(fm1->Seek(hRead, 11, 0) == 11);
    char snippet[10]{};
    TEST_ASSERT(fm1->Read(hRead, snippet, 9, &bytesRead) == 1);
    TEST_ASSERT(std::string(snippet, 9) == "\"English\"");
    TEST_ASSERT(fm1->Close(hRead) == 1);

    // [8] Vendor error reporting: bad-handle and seek failures reach the
    // handler with the original CP949 texts (and no box: handler returns 1).
    std::cout << "[8] Testing vendor error reporting...\n";
    {
        g_capturedErrors.clear();
        char probeBuf[8]{};
        uint32_t probeRead = 0;
        TEST_ASSERT(fm1->Read(9999, probeBuf, sizeof(probeBuf), &probeRead) == 0);
        TEST_ASSERT(CapturedTextIs("\xC0\xAF\xC8\xBF\xC7\xCF\xC1\xF6 \xBE\xCA\xC0\xBA \xC6\xC4\xC0\xCF \xB0\xB4\xC3\xBC "
                                   "\xC0\xCC\xB4\xD9."));

        const int32_t hSeek = fm1->Open("server_dep\\silkroad\\type.txt", 0x80000000u, 0);
        TEST_ASSERT(hSeek > 0);
        g_capturedErrors.clear();
        TEST_ASSERT(fm1->Seek(hSeek, 100000, 0) == 0xFFFFFFFFu);
        TEST_ASSERT(CapturedTextIs("\xC6\xC4\xC0\xCF \xC6\xF7\xC0\xCE\xC5\xCD\xB0\xA1 \xB3\xA1 \xC0\xA7\xC4\xA1\xB8\xA6 "
                                   "\xB9\xFE\xBE\xEE \xB3\xB5\xB4\xD9."));
        g_capturedErrors.clear();
        TEST_ASSERT(fm1->Seek(hSeek, 0, 9) == 0xFFFFFFFFu);
        TEST_ASSERT(CapturedTextIs("dwMoveMethod \xB0\xA1 \xBE\xCB\xB7\xC1\xC1\xF6\xC1\xF6 \xBE\xCA\xC0\xBA \xB0\xAA\xC0\xCC"
                                   "\xB4\xD9."));
        g_capturedErrors.clear();
        TEST_ASSERT(fm1->Seek(hSeek, -5, 0) == 0xFFFFFFFFu);
        TEST_ASSERT(CapturedTextIs("\xC6\xC4\xC0\xCF \xC6\xF7\xC0\xCE\xC5\xCD\xB0\xA1 \xBD\xC3\xC0\xDB \xC0\xA7\xC4\xA1\xB8\xA6 "
                                   "\xB9\xFE\xBE\xEE \xB3\xB5\xB4\xD9."));
        TEST_ASSERT(fm1->Close(hSeek) == 1);
    }

    // Current path arg order test [28] (bufSize, outBuf) & directory navigation
    TEST_ASSERT(fm1->SetDirectory("server_dep\\silkroad") == 1);
    char curPath[260]{};
    TEST_ASSERT(fm1->GetCurrentPath(sizeof(curPath), curPath) > 0);
    TEST_ASSERT(std::string(curPath) == "Z:\\server_dep\\silkroad\\");
    TEST_ASSERT(fm1->ResetDirectory() == 1);

    // Caller-owned 0x390 search buffer + OpenByEntry (slot [09])
    uint8_t callerSearch[gfx::fm::kSearchHandleSize]{};
    gfx::fm::SFindFileData fd{};
    void* sh = fm1->FindFirstFile(callerSearch, "server_dep\\silkroad\\*.txt", &fd);
    TEST_ASSERT(sh == callerSearch && callerSearch[0] == 1);
    TEST_ASSERT(std::string(fd.fileName) == "type.txt" && fd.entryType == 2);
    const int32_t hEntry = fm1->OpenByEntry(&fd);
    TEST_ASSERT(hEntry > 0);
    TEST_ASSERT(fm1->Close(hEntry) == 1);
    TEST_ASSERT(fm1->FindClose(sh) == 1);

    TEST_ASSERT(fm1->ReleaseIndex() == 1);
    TEST_ASSERT(fm1->CloseContainer() == 1);
    std::remove(pk2Path);

    // Non-destructive read-only test on real Media.pk2 if present
    const char* realMedia = "C:\\Users\\ImPro\\Downloads\\Client\\Media.pk2";
    if (std::filesystem::exists(realMedia)) {
        std::cout << "[4] Testing read-only against real Media.pk2...\n";
        TEST_ASSERT(fm1->OpenContainer(realMedia, "169841", 0) == 1);
        TEST_ASSERT(fm1->PrepareIndex(2) == 1);
        TEST_ASSERT(fm1->FileExists("divisioninfo.txt", 0) == 0);
        TEST_ASSERT(fm1->FileExists("nonexistent_canary_file_xyz.txt", 0) == -1);
        TEST_ASSERT(fm1->Open("nonexistent_canary_file_xyz.txt", 0x80000000u, 0) == -1);

        const int32_t hDiv = fm1->Open("divisioninfo.txt", 0x80000000u, 0);
        TEST_ASSERT(hDiv > 0);
        const uint32_t divSize = fm1->GetFileSize(hDiv, nullptr);
        TEST_ASSERT(divSize > 0 && divSize != 0xFFFFFFFFu);
        std::vector<uint8_t> divBytes(divSize);
        uint32_t divRead = 0;
        TEST_ASSERT(fm1->Read(hDiv, divBytes.data(), divSize, &divRead) == 1 && divRead == divSize);
        TEST_ASSERT(fm1->Close(hDiv) == 1);
        TEST_ASSERT(fm1->ReleaseIndex() == 1);
        TEST_ASSERT(fm1->CloseContainer() == 1);
        std::cout << "    Real Media.pk2 read (" << divSize << " bytes of divisioninfo.txt) OK.\n";
    }

    std::cout << "[5] Testing Create past a full 20-entry folder chain...\n";
    TEST_ASSERT(CheckChainFullCreate(fm1) == 0);
    std::cout << "[6] Testing chain-cycle guard...\n";
    TEST_ASSERT(CheckChainCycle(fm1) == 0);
    std::cout << "[7] Testing file-entry bounds validation...\n";
    TEST_ASSERT(CheckEntryBounds(fm1) == 0);

    GFXDllReleaseObject(fm1);
    std::cout << "ALL TESTS PASSED!\n";
    return 0;
}
