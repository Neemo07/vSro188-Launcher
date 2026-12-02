// Self-test: launcher entry codecs, backup/restore, and a throwaway archive
// round-trip through the shipped GFXFileManager.dll.

#include "LauncherEntries.h"
#include "Pk2Archive.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#ifndef PK2TOOL_TEST_DLL
#error "PK2TOOL_TEST_DLL must point at the built GFXFileManager.dll"
#endif

namespace fs = std::filesystem;
using namespace pk2tool;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
            return 1;                                                            \
        }                                                                        \
    } while (false)

namespace {

std::string FromHex(std::string_view hex) {
    const auto value = [](char ch) {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        return -1;
    };
    std::string bytes;
    bytes.reserve(hex.size() / 2);
    for (size_t pos = 0; pos + 1 < hex.size(); pos += 2) {
        const int high = value(hex[pos]);
        const int low = value(hex[pos + 1]);
        if (high < 0 || low < 0) {
            return {};
        }
        bytes.push_back(static_cast<char>((high << 4) | low));
    }
    return bytes;
}

int TestSvt() {
    std::string error;
    uint32_t version = 0;
    const std::string golden = FromHex("01000000926d5a1d247f5b9f");
    CHECK(!golden.empty());

    CHECK(DecodeSvt(golden, version, error));
    CHECK(version == 2);

    std::string padded = golden;
    padded.resize(kSvtEntryBytes, '\0');
    CHECK(DecodeSvt(padded, version, error));
    CHECK(version == 2);

    const std::string encoded = EncodeSvt(2);
    CHECK(encoded.size() == kSvtEntryBytes);
    CHECK(encoded.compare(0, golden.size(), golden) == 0);
    CHECK(encoded[kSvtEntryBytes - 1] == '\0');

    const std::string larger = FromHex("050000005ba60a11c47ec7a0");
    CHECK(DecodeSvt(larger, version, error));
    CHECK(version == 12345);

    CHECK(!DecodeSvt(std::string(8, '\0'), version, error));
    CHECK(!DecodeSvt(FromHex("01000000926d5a1d"), version, error));
    CHECK(!DecodeSvt(FromHex("ffffffff926d5a1d247f5b9f"), version, error));
    return 0;
}

int TestPort() {
    std::string error;
    uint16_t port = 0;
    const std::string golden = FromHex("3135373739000000");
    CHECK(DecodePort(golden, port, error));
    CHECK(port == 15779);
    CHECK(EncodePort(15779) == golden);
    CHECK(EncodePort(1) == std::string("1\0\0\0\0\0\0\0", 8));

    for (const char* bad : {"0", "65536", "abc", "", "  "}) {
        CHECK(!DecodePort(bad, port, error));
    }
    port = 0;
    CHECK(DecodePort(" 15779 ", port, error));
    CHECK(port == 15779);
    return 0;
}

int TestDivisionInfo() {
    std::string error;
    const std::string golden = FromHex(
        "16020500000044495630310002090000003132372e302e302e3100"
        "0d0000003139322e3136382e312e31323000"
        "05000000444956303200010800000031302e302e302e3500");
    CHECK(!golden.empty());

    uint8_t contentId = 0;
    std::vector<Division> divisions;
    CHECK(DecodeDivisionInfo(golden, contentId, divisions, error));
    CHECK(contentId == 22);
    CHECK(divisions.size() == 2);
    CHECK(divisions[0].name == "DIV01");
    CHECK((divisions[0].addresses ==
           std::vector<std::string>{"127.0.0.1", "192.168.1.120"}));
    CHECK(divisions[1].name == "DIV02");
    CHECK(divisions[1].addresses == std::vector<std::string>{"10.0.0.5"});

    CHECK(EncodeDivisionInfo(contentId, divisions) == golden);

    const std::string empty = std::string("\0\0", 2);
    CHECK(DecodeDivisionInfo(empty, contentId, divisions, error));
    CHECK(contentId == 0);
    CHECK(divisions.empty());
    CHECK(EncodeDivisionInfo(0, {}) == empty);

    CHECK(!DecodeDivisionInfo(golden + "x", contentId, divisions, error));
    CHECK(!DecodeDivisionInfo(golden.substr(0, golden.size() - 1), contentId, divisions,
                              error));
    CHECK(!DecodeDivisionInfo(std::string("\x16", 1), contentId, divisions, error));
    return 0;
}

int TestJson() {
    CHECK(JsonQuote("C:\\a") == "\"C:\\\\a\"");
    CHECK(JsonQuote("a\"b") == "\"a\\\"b\"");
    CHECK(JsonQuote("DIV01") == "\"DIV01\"");
    return 0;
}

struct TempDir {
    fs::path path;

    TempDir() {
        const auto stamp =
            std::chrono::high_resolution_clock::now().time_since_epoch().count();
        path = fs::temp_directory_path() /
               ("pk2tool_selftest_" + std::to_string(stamp));
        fs::create_directories(path);
    }

    ~TempDir() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
};

int TestArchive() {
    TempDir temp;
    const fs::path dll = fs::path(PK2TOOL_TEST_DLL);
    CHECK(fs::is_regular_file(dll));
    CHECK(fs::copy_file(dll, temp.path / "GFXFileManager.dll"));
    const fs::path archive = temp.path / "Media.pk2";
    std::string error;

    if (!Pk2Archive::CreateContainer(archive, fs::path(PK2TOOL_TEST_DLL), error)) {
        std::printf("CreateContainer failed: %s\n", error.c_str());
        return 1;
    }

    {
        LauncherEntries loaded;
        CHECK(LoadEntries(archive, loaded, error));
        CHECK(!loaded.present[0] && !loaded.present[1] && !loaded.present[2]);
        CHECK(!loaded.version && !loaded.port && !loaded.contentId);
        CHECK(loaded.divisions.empty());
    }

    const std::vector<Division> divisions = {
        {"DIV01", {"192.168.1.120"}},
        {"DIV02", {"10.0.0.5"}},
    };
    CHECK(SaveEntries(archive, 7, 15779, 22, divisions, error));
    {
        LauncherEntries loaded;
        CHECK(LoadEntries(archive, loaded, error));
        CHECK(loaded.version && *loaded.version == 7);
        CHECK(loaded.port && *loaded.port == 15779);
        CHECK(loaded.contentId && *loaded.contentId == 22);
        CHECK(loaded.divisions == divisions);
        CHECK(loaded.raw[0].size() == kSvtEntryBytes);
        CHECK(loaded.raw[1].size() == 8);
    }

    const fs::path backup = archive.string() + kBackupSuffix;
    CHECK(fs::is_regular_file(backup));
    {
        std::ifstream in(backup, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        CHECK(text.rfind("{\n  \"archive\": \"", 0) == 0);
        CHECK(text.find("\"entries\": {") != std::string::npos);
        CHECK(text.find("\"SV.T\": null") != std::string::npos);
    }

    // The all-null backup parses and writes nothing.
    CHECK(RestoreEntries(archive, error));

    CHECK(SaveEntries(archive, 8, 1234, 1, {{"DIV09", {"127.0.0.1"}}}, error));
    CHECK(RestoreEntries(archive, error));
    {
        LauncherEntries restored;
        CHECK(LoadEntries(archive, restored, error));
        CHECK(restored.version && *restored.version == 7);
        CHECK(restored.port && *restored.port == 15779);
        CHECK(restored.contentId && *restored.contentId == 22);
        CHECK(restored.divisions == divisions);
    }

    CHECK(!SaveEntries(archive, 1, 0, 0, divisions, error));
    CHECK(!RestoreEntries(temp.path / "missing.pk2", error));
    return 0;
}

} // namespace

int main() {
    std::printf("pk2tool selftest\n");
    if (TestSvt() != 0 || TestPort() != 0 || TestDivisionInfo() != 0 ||
        TestJson() != 0 || TestArchive() != 0) {
        return 1;
    }
    std::printf("all ok\n");
    return 0;
}
