// Self-test: silkcfg.dat codecs, save/backup/restore, the encoded
// SilkRoadGlobal.ini container, and plain-text INI handling.

#include "ConfigCodec.h"
#include "FileUtil.h"
#include "GlobalIni.h"

#include <windows.h>

#include <array>
#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
            return 1;                                                            \
        }                                                                        \
    } while (false)

namespace {

void PutU32(std::vector<uint8_t>& out, uint32_t value) {
    out.push_back(static_cast<uint8_t>(value & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 24) & 0xFFu));
}

std::vector<uint8_t> Pattern(size_t size, uint32_t multiplier, uint32_t addend) {
    std::vector<uint8_t> bytes(size);
    for (size_t index = 0; index < size; ++index) {
        bytes[index] = static_cast<uint8_t>((index * multiplier + addend) & 0xFFu);
    }
    return bytes;
}

std::vector<uint8_t> MakeFormat1(uint32_t width, uint32_t height,
                                 std::array<uint8_t, 4> tail) {
    std::vector<uint8_t> bytes;
    PutU32(bytes, 1);
    PutU32(bytes, 1);
    PutU32(bytes, width);
    PutU32(bytes, height);
    bytes.insert(bytes.end(), tail.begin(), tail.end());
    return bytes;
}

std::vector<uint8_t> MakeFormat2(uint32_t version, uint32_t width, uint32_t height,
                                 std::array<uint8_t, 5> tail) {
    std::vector<uint8_t> bytes;
    PutU32(bytes, 2);
    PutU32(bytes, version);
    PutU32(bytes, width);
    PutU32(bytes, height);
    bytes.insert(bytes.end(), tail.begin(), tail.end());
    return bytes;
}

std::vector<uint8_t> MakeFormat3(uint32_t version, uint32_t width, uint32_t height,
                                 std::array<uint8_t, 7> tail) {
    std::vector<uint8_t> bytes;
    PutU32(bytes, 3);
    PutU32(bytes, version);
    PutU32(bytes, width);
    PutU32(bytes, height);
    bytes.insert(bytes.end(), tail.begin(), tail.end());
    return bytes;
}

std::vector<uint8_t> MakeEncodedIni(std::string_view name = "SilkRoadGlobal.ini",
                                    size_t payloadSize = 305,
                                    size_t trailerSize = 64) {
    std::vector<uint8_t> bytes = Pattern(payloadSize, 37, 11);
    bytes.insert(bytes.end(), name.begin(), name.end());
    // The shipped file stores the name NUL-terminated: 19 bytes for
    // "SilkRoadGlobal.ini", which is 18 characters.
    bytes.push_back(0);
    const std::vector<uint8_t> trailer = Pattern(trailerSize, 13, 7);
    bytes.insert(bytes.end(), trailer.begin(), trailer.end());
    PutU32(bytes, 0x32812622u);
    PutU32(bytes, static_cast<uint32_t>(name.size() + 1));
    PutU32(bytes, static_cast<uint32_t>(trailerSize));
    PutU32(bytes, 0x32812621u);
    return bytes;
}

bool SameConfig(const LauncherConfig& a, const LauncherConfig& b) {
    return a.format == b.format && a.version == b.version && a.width == b.width &&
           a.height == b.height && a.graphic == b.graphic &&
           a.brightness == b.brightness && a.changed == b.changed && a.sound == b.sound &&
           a.language == b.language && a.graphic2 == b.graphic2 &&
           a.graphic1Check == b.graphic1Check;
}

int TestConfigDecode() {
    std::string error;

    const std::vector<uint8_t> format3 = MakeFormat3(1, 1024, 768, {0, 2, 1, 1, 4, 2, 1});
    LauncherConfig config;
    CHECK(DecodeLauncherConfig(format3, config, error));
    CHECK(config.format == 3);
    CHECK(config.version == 1);
    CHECK(config.width == 1024);
    CHECK(config.height == 768);
    CHECK(config.graphic == 0);
    CHECK(config.brightness == 2);
    CHECK(config.changed == 1);
    CHECK(config.sound == 1);
    CHECK(config.language == 4);
    CHECK(config.graphic2 == 2);
    CHECK(config.graphic1Check == 1);
    CHECK(EncodeLauncherConfig(config) == format3);

    // Extra bytes past the read size are ignored, exactly like the client.
    std::vector<uint8_t> padded = format3;
    padded.insert(padded.end(), {0xAA, 0xBB, 0xCC});
    LauncherConfig paddedConfig;
    CHECK(DecodeLauncherConfig(padded, paddedConfig, error));
    CHECK(SameConfig(config, paddedConfig));

    const std::vector<uint8_t> format2 = MakeFormat2(7, 800, 600, {4, 3, 1, 0, 2});
    LauncherConfig config2;
    CHECK(DecodeLauncherConfig(format2, config2, error));
    CHECK(config2.format == 2);
    CHECK(config2.version == 7);
    CHECK(config2.width == 800);
    CHECK(config2.height == 600);
    CHECK(config2.graphic == 4);
    CHECK(config2.brightness == 3);
    CHECK(config2.changed == 1);
    CHECK(config2.sound == 0);
    CHECK(config2.language == 2);
    CHECK(config2.graphic2 == 1);
    CHECK(config2.graphic1Check == 1);
    const std::vector<uint8_t> format2Wide = EncodeLauncherConfig(config2);
    CHECK(format2Wide.size() == 23);
    LauncherConfig config2Back;
    CHECK(DecodeLauncherConfig(format2Wide, config2Back, error));
    CHECK(SameConfig(config2, config2Back));

    const std::vector<uint8_t> format1 = MakeFormat1(640, 480, {3, 1, 1, 1});
    LauncherConfig config1;
    CHECK(DecodeLauncherConfig(format1, config1, error));
    CHECK(config1.format == 1);
    CHECK(config1.version == 1);
    CHECK(config1.width == 640);
    CHECK(config1.height == 480);
    CHECK(config1.graphic == 3);
    CHECK(config1.brightness == 1);
    CHECK(config1.changed == 1);
    CHECK(config1.sound == 1);
    CHECK(config1.language == 0);
    CHECK(config1.graphic2 == 1);
    CHECK(config1.graphic1Check == 1);
    const std::vector<uint8_t> format1Wide = EncodeLauncherConfig(config1);
    CHECK(format1Wide.size() == 23);
    LauncherConfig config1Back;
    CHECK(DecodeLauncherConfig(format1Wide, config1Back, error));
    CHECK(SameConfig(config1, config1Back));

    CHECK(!DecodeLauncherConfig(std::vector<uint8_t>{}, config, error));
    CHECK(!DecodeLauncherConfig(std::vector<uint8_t>(format1.begin(), format1.begin() + 19),
                                config, error));
    CHECK(!DecodeLauncherConfig(std::vector<uint8_t>(format2.begin(), format2.begin() + 20),
                                config, error));
    CHECK(!DecodeLauncherConfig(std::vector<uint8_t>(format3.begin(), format3.begin() + 22),
                                config, error));

    // A format-1 block must start with the tag 1 again.
    std::vector<uint8_t> badFormat1 = format1;
    badFormat1[4] = 2;
    CHECK(!DecodeLauncherConfig(badFormat1, config, error));

    std::vector<uint8_t> unsupported;
    PutU32(unsupported, 0);
    CHECK(!DecodeLauncherConfig(unsupported, config, error));
    unsupported.clear();
    PutU32(unsupported, 4);
    CHECK(!DecodeLauncherConfig(unsupported, config, error));
    return 0;
}

int TestConfigValidation() {
    std::string error;
    LauncherConfig config;
    config.format = 3;
    config.version = 1;
    config.width = 1024;
    config.height = 768;
    config.graphic = 0;
    config.brightness = 2;
    config.changed = 0;
    config.sound = 1;
    config.language = 4;
    config.graphic2 = 2;
    config.graphic1Check = 1;
    CHECK(ValidateLauncherConfig(config, error));

    LauncherConfig bad = config;
    bad.width = 0;
    CHECK(!ValidateLauncherConfig(bad, error));
    bad = config;
    bad.height = 16385;
    CHECK(!ValidateLauncherConfig(bad, error));
    bad = config;
    bad.graphic = 5;
    CHECK(!ValidateLauncherConfig(bad, error));
    bad = config;
    bad.sound = 2;
    CHECK(!ValidateLauncherConfig(bad, error));
    bad = config;
    bad.graphic1Check = 0;
    CHECK(!ValidateLauncherConfig(bad, error));
    bad = config;
    bad.format = 4;
    CHECK(!ValidateLauncherConfig(bad, error));
    bad = config;
    bad.format = 1;
    bad.version = 2;
    CHECK(!ValidateLauncherConfig(bad, error));

    LauncherConfig format1 = config;
    format1.format = 1;
    format1.version = 5;
    format1.changed = 0;
    format1.language = 3;
    format1.graphic2 = 4;
    format1.graphic1Check = 2;
    CHECK(PrepareLauncherConfigForSave(format1, error));
    CHECK(format1.version == 1);
    CHECK(format1.changed == 1);
    CHECK(format1.language == 0);
    CHECK(format1.graphic2 == 1);
    CHECK(format1.graphic1Check == 1);

    LauncherConfig format2 = config;
    format2.format = 2;
    format2.changed = 0;
    format2.graphic2 = 4;
    format2.graphic1Check = 2;
    CHECK(PrepareLauncherConfigForSave(format2, error));
    CHECK(format2.changed == 1);
    CHECK(format2.language == 4);
    CHECK(format2.graphic2 == 1);
    CHECK(format2.graphic1Check == 1);
    return 0;
}

int TestConfigFiles(const fs::path& directory) {
    std::string error;
    const fs::path path = directory / "silkcfg.dat";
    const std::vector<uint8_t> original = MakeFormat3(1, 1024, 768, {0, 2, 1, 1, 4, 2, 1});
    CHECK(WriteAllBytes(path, original, error));

    LauncherConfig loaded;
    CHECK(LoadConfigFile(path, loaded, error));
    CHECK(loaded.width == 1024 && loaded.height == 768);

    LauncherConfig edited = loaded;
    edited.width = 1280;
    edited.height = 720;
    edited.graphic = 4;
    edited.sound = 0;
    CHECK(SaveConfigFile(path, edited, error));

    std::vector<uint8_t> backup;
    CHECK(ReadAllBytes(BackupPath(path), backup, error));
    CHECK(backup == original);

    LauncherConfig saved;
    CHECK(LoadConfigFile(path, saved, error));
    CHECK(saved.width == 1280);
    CHECK(saved.height == 720);
    CHECK(saved.graphic == 4);
    CHECK(saved.sound == 0);
    CHECK(saved.changed == 1);

    CHECK(RestoreConfigFile(path, error));
    std::vector<uint8_t> restored;
    CHECK(ReadAllBytes(path, restored, error));
    CHECK(restored == original);

    // A brand-new file gets no backup; the next save backs up the first write.
    const fs::path fresh = directory / "fresh.dat";
    LauncherConfig first = loaded;
    first.width = 800;
    first.height = 600;
    CHECK(SaveConfigFile(fresh, first, error));
    CHECK(!fs::exists(BackupPath(fresh)));
    std::vector<uint8_t> firstBytes;
    CHECK(ReadAllBytes(fresh, firstBytes, error));

    LauncherConfig second = first;
    second.width = 1024;
    CHECK(SaveConfigFile(fresh, second, error));
    CHECK(fs::exists(BackupPath(fresh)));
    CHECK(ReadAllBytes(BackupPath(fresh), backup, error));
    CHECK(backup == firstBytes);

    // Invalid values are refused before the file is touched.
    LauncherConfig invalid = loaded;
    invalid.width = 0;
    CHECK(!SaveConfigFile(path, invalid, error));
    CHECK(ReadAllBytes(path, restored, error));
    CHECK(restored == original);

    CHECK(!RestoreConfigFile(directory / "missing.dat", error));
    CHECK(!LoadConfigFile(directory / "missing.dat", loaded, error));
    return 0;
}

int TestEncodedIni() {
    std::string error;
    const std::vector<uint8_t> image = MakeEncodedIni();
    GlobalIni ini;
    CHECK(ini.Parse(image, error));
    CHECK(ini.kind == GlobalIniKind::Encoded);
    CHECK(ini.name == "SilkRoadGlobal.ini");
    CHECK(ini.nameLen == 19);
    CHECK(ini.nameTerminated);
    CHECK(ini.payloadLen == 305);
    CHECK(ini.trailerLen == 64);
    CHECK(ini.magic1 == 0x32812622u);
    CHECK(ini.magic2 == 0x32812621u);
    CHECK(ini.Payload() == Pattern(305, 37, 11));
    CHECK(ini.Trailer() == Pattern(64, 13, 7));
    CHECK(ini.Text().empty());
    CHECK(ini.Validate(error));

    CHECK(ini.SetName("Global_Test.ini", error));
    CHECK(ini.kind == GlobalIniKind::Encoded);
    CHECK(ini.name == "Global_Test.ini");
    CHECK(ini.nameTerminated);
    CHECK(ini.nameLen == 16);
    CHECK(ini.Bytes().size() == 305 + 16 + 64 + 16);
    CHECK(ini.Payload() == Pattern(305, 37, 11));
    CHECK(ini.Trailer() == Pattern(64, 13, 7));
    CHECK(ini.Validate(error));

    CHECK(ini.SetPayload(Pattern(10, 5, 1), error));
    CHECK(ini.Bytes().size() == 10 + 16 + 64 + 16);
    CHECK(ini.Payload() == Pattern(10, 5, 1));
    CHECK(ini.Trailer() == Pattern(64, 13, 7));
    CHECK(ini.Validate(error));

    CHECK(ini.SetTrailer(Pattern(8, 3, 2), error));
    CHECK(ini.Bytes().size() == 10 + 16 + 8 + 16);
    CHECK(ini.Payload() == Pattern(10, 5, 1));
    CHECK(ini.Trailer() == Pattern(8, 3, 2));
    CHECK(ini.Validate(error));

    // A container that stored the name without a terminator keeps that shape.
    {
        std::vector<uint8_t> unterminated = Pattern(12, 3, 1);
        const std::string shortName = "Global.ini";
        unterminated.insert(unterminated.end(), shortName.begin(), shortName.end());
        const std::vector<uint8_t> shortTrailer = Pattern(4, 7, 3);
        unterminated.insert(unterminated.end(), shortTrailer.begin(), shortTrailer.end());
        PutU32(unterminated, 0x32812622u);
        PutU32(unterminated, static_cast<uint32_t>(shortName.size()));
        PutU32(unterminated, 4);
        PutU32(unterminated, 0x32812621u);

        GlobalIni plain;
        CHECK(plain.Parse(unterminated, error));
        CHECK(plain.kind == GlobalIniKind::Encoded);
        CHECK(plain.name == shortName);
        CHECK(!plain.nameTerminated);
        CHECK(plain.nameLen == 10);
        CHECK(plain.Validate(error));
        CHECK(plain.SetName("Other.ini", error));
        CHECK(plain.name == "Other.ini");
        CHECK(!plain.nameTerminated);
        CHECK(plain.Bytes().size() == 12 + 9 + 4 + 16);
    }

    GlobalIni fresh;
    CHECK(fresh.Parse(image, error));
    CHECK(!fresh.SetName("Global.txt", error));
    CHECK(!fresh.SetName("Global\nTest.ini", error));
    CHECK(!fresh.SetName(std::string(259, 'a') + ".ini", error));
    CHECK(!fresh.SetName("", error));
    CHECK(fresh.Validate(error));
    CHECK(!fresh.SetTrailer(std::vector<uint8_t>(1024u * 1024u + 1), error));
    CHECK(!fresh.SetText("[Global]\r\n", error));

    // An empty payload is structurally valid: it is just a container whose
    // payload region is zero bytes.
    CHECK(fresh.SetPayload({}, error));
    CHECK(fresh.Payload().empty());
    CHECK(fresh.Validate(error));
    CHECK(fresh.Bytes().size() == 19 + 64 + 16);

    GlobalIni text;
    const std::string textBytes = "[Global]\r\nCountry=1\r\n";
    CHECK(text.Parse(std::vector<uint8_t>(textBytes.begin(), textBytes.end()), error));
    CHECK(text.kind == GlobalIniKind::Text);
    CHECK(text.Text() == textBytes);
    CHECK(!text.SetName("Global.ini", error));
    CHECK(!text.SetPayload(Pattern(4, 1, 0), error));
    CHECK(!text.SetTrailer(Pattern(4, 1, 0), error));
    return 0;
}

int TestIniFiles(const fs::path& directory) {
    std::string error;
    const fs::path path = directory / "SilkRoadGlobal.ini";
    const std::vector<uint8_t> original = MakeEncodedIni();
    CHECK(WriteAllBytes(path, original, error));

    GlobalIni ini;
    CHECK(LoadGlobalIniFile(path, ini, error));
    CHECK(ini.kind == GlobalIniKind::Encoded);
    CHECK(ini.SetName("Renamed.ini", error));
    CHECK(SaveGlobalIniFile(path, ini, error));

    std::vector<uint8_t> backup;
    CHECK(ReadAllBytes(BackupPath(path), backup, error));
    CHECK(backup == original);

    GlobalIni saved;
    CHECK(LoadGlobalIniFile(path, saved, error));
    CHECK(saved.name == "Renamed.ini");
    CHECK(saved.Payload() == Pattern(305, 37, 11));
    CHECK(saved.Trailer() == Pattern(64, 13, 7));

    CHECK(RestoreGlobalIniFile(path, error));
    std::vector<uint8_t> restored;
    CHECK(ReadAllBytes(path, restored, error));
    CHECK(restored == original);

    const fs::path textPath = directory / "plain.ini";
    const std::string textBytes = "[Global]\r\nCountry=1\r\n";
    CHECK(WriteAllBytes(textPath,
                        std::vector<uint8_t>(textBytes.begin(), textBytes.end()), error));
    GlobalIni text;
    CHECK(LoadGlobalIniFile(textPath, text, error));
    CHECK(text.kind == GlobalIniKind::Text);
    CHECK(text.SetText("[Global]\r\nCountry=2\r\n", error));
    CHECK(SaveGlobalIniFile(textPath, text, error));
    CHECK(ReadAllBytes(BackupPath(textPath), backup, error));
    CHECK(backup == std::vector<uint8_t>(textBytes.begin(), textBytes.end()));

    GlobalIni textSaved;
    CHECK(LoadGlobalIniFile(textPath, textSaved, error));
    CHECK(textSaved.kind == GlobalIniKind::Text);
    CHECK(textSaved.Text() == "[Global]\r\nCountry=2\r\n");
    CHECK(RestoreGlobalIniFile(textPath, error));
    CHECK(ReadAllBytes(textPath, restored, error));
    CHECK(restored == std::vector<uint8_t>(textBytes.begin(), textBytes.end()));

    const fs::path unknownPath = directory / "unknown.ini";
    CHECK(WriteAllBytes(unknownPath, std::vector<uint8_t>(64, 0), error));
    GlobalIni unknown;
    CHECK(LoadGlobalIniFile(unknownPath, unknown, error));
    CHECK(unknown.kind == GlobalIniKind::Unknown);
    CHECK(!unknown.Validate(error));
    CHECK(!SaveGlobalIniFile(unknownPath, unknown, error));

    CHECK(!RestoreGlobalIniFile(directory / "missing.ini", error));
    return 0;
}

} // namespace

int main() {
    std::printf("configtool selftest\n");

    const fs::path directory =
        fs::temp_directory_path() /
        ("srocfg_selftest_" + std::to_string(::GetCurrentProcessId()));
    std::error_code removeError;
    fs::remove_all(directory, removeError);
    std::error_code createError;
    fs::create_directories(directory, createError);
    if (createError) {
        std::printf("FAIL: cannot create %s: %s\n", directory.string().c_str(),
                    createError.message().c_str());
        return 1;
    }

    const int result = TestConfigDecode() != 0 || TestConfigValidation() != 0 ||
                               TestConfigFiles(directory) != 0 || TestEncodedIni() != 0 ||
                               TestIniFiles(directory) != 0
                           ? 1
                           : 0;

    fs::remove_all(directory, removeError);
    if (result != 0) {
        return 1;
    }
    std::printf("all ok\n");
    return 0;
}
