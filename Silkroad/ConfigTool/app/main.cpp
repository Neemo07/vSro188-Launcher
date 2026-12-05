// SroCfg: standalone reader/editor for the two client config files that live
// beside Silkroad.exe:
//
//   silkcfg.dat       23-byte launcher config (format/version/resolution/tail)
//   SilkRoadGlobal.ini encoded container (payload + embedded name + trailer)
//
// Run with no arguments to open the window.  The headless switches exist so the
// verifier and operators can inspect or edit a client folder without a UI.

#include "ConfigCodec.h"
#include "ConfigWindow.h"
#include "FileUtil.h"
#include "GlobalIni.h"

#include <windows.h>

#include <cstdio>
#include <exception>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr char kTitle[] = "SroCfg";
constexpr char kConfigName[] = "silkcfg.dat";
constexpr char kIniName[] = "SilkRoadGlobal.ini";

// GUI binary: double-clicking must not open a console.  A shell gives the
// process no console, so attach to the parent one; pipes already work.
void Emit(const std::string& text, bool isError = false) {
    if (StdoutUsable()) {
        std::fwrite(text.data(), 1, text.size(), stdout);
        std::fflush(stdout);
        return;
    }
    std::string message = text;
    while (!message.empty() && (message.back() == '\n' || message.back() == '\r')) {
        message.pop_back();
    }
    ::MessageBoxA(nullptr, message.c_str(), kTitle,
                  MB_OK | (isError ? MB_ICONERROR : MB_ICONINFORMATION));
}

std::string UsageText() {
    return
        "usage: SroCfg [-h] [--dir DIR] [--dump] [--set KEY=VALUE ...] [--restore]\n"
        "                 [--ini PATH] [--ini-name NAME]\n"
        "                 [--ini-payload-out FILE] [--ini-payload-in FILE]\n"
        "                 [--ini-trailer-out FILE] [--ini-trailer-in FILE]\n"
        "                 [--ini-text FILE] [--ini-replace FILE]\n"
        "\n"
        "Read and edit silkcfg.dat and SilkRoadGlobal.ini.\n"
        "\n"
        "options:\n"
        "  -h, --help            show this help message and exit\n"
        "  --dir DIR             client folder (default: the SroCfg folder)\n"
        "  --dump                print both files as JSON\n"
        "  --set KEY=VALUE       set a silkcfg field (repeatable)\n"
        "  --restore             put both files back from their .bak copies\n"
        "  --ini PATH            print one SilkRoadGlobal.ini as JSON\n"
        "  --ini-name NAME       rename the embedded container name\n"
        "  --ini-payload-out FILE   write the container payload\n"
        "  --ini-payload-in FILE    replace the container payload\n"
        "  --ini-trailer-out FILE   write the container trailer\n"
        "  --ini-trailer-in FILE    replace the container trailer\n"
        "  --ini-text FILE       write a plain-text INI from FILE\n"
        "  --ini-replace FILE    replace the whole INI with FILE\n"
        "\n"
        "silkcfg keys: format version width height graphic brightness sound\n"
        "              language graphic2 graphic1_check\n";
}

std::string JsonQuote(std::string_view text) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string quoted = "\"";
    for (const char raw : text) {
        const auto value = static_cast<unsigned char>(raw);
        switch (value) {
            case '"':
                quoted += "\\\"";
                break;
            case '\\':
                quoted += "\\\\";
                break;
            case '\b':
                quoted += "\\b";
                break;
            case '\f':
                quoted += "\\f";
                break;
            case '\n':
                quoted += "\\n";
                break;
            case '\r':
                quoted += "\\r";
                break;
            case '\t':
                quoted += "\\t";
                break;
            default:
                if (value < 0x20) {
                    quoted += "\\u00";
                    quoted += kDigits[value >> 4];
                    quoted += kDigits[value & 0x0Fu];
                } else {
                    quoted += raw;
                }
                break;
        }
    }
    quoted += "\"";
    return quoted;
}

std::string ToHex(std::span<const uint8_t> bytes) {
    static constexpr char kDigits[] = "0123456789ABCDEF";
    std::string text;
    text.reserve(bytes.size() * 2);
    for (const uint8_t byte : bytes) {
        text.push_back(kDigits[byte >> 4]);
        text.push_back(kDigits[byte & 0x0Fu]);
    }
    return text;
}

// Trims surrounding blanks and one layer of quotes, so pasted Explorer paths
// ("C:\Client") work as well as typed ones.
std::string CleanPath(std::string text) {
    const auto blank = [](char ch) {
        return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
    };
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && blank(text[begin])) {
        ++begin;
    }
    while (end > begin && blank(text[end - 1])) {
        --end;
    }
    std::string cleaned = text.substr(begin, end - begin);
    if (cleaned.size() >= 2 && cleaned.front() == '"' && cleaned.back() == '"') {
        cleaned = cleaned.substr(1, cleaned.size() - 2);
    }
    return cleaned;
}

bool ParseWhole(std::string_view raw, long long& value) {
    std::string text = CleanPath(std::string(raw));
    if (text.empty()) {
        return false;
    }
    size_t pos = 0;
    bool negative = false;
    if (text[pos] == '+' || text[pos] == '-') {
        negative = text[pos] == '-';
        ++pos;
    }
    if (pos == text.size()) {
        return false;
    }
    unsigned long long magnitude = 0;
    for (; pos < text.size(); ++pos) {
        const char ch = text[pos];
        if (ch < '0' || ch > '9') {
            return false;
        }
        magnitude = magnitude * 10ull + static_cast<unsigned long long>(ch - '0');
        if (magnitude > 0xFFFFFFFFull) {
            return false;
        }
    }
    value = negative ? -static_cast<long long>(magnitude) : static_cast<long long>(magnitude);
    return true;
}

std::filesystem::path ConfigPath(const std::filesystem::path& directory) {
    return directory / kConfigName;
}

std::filesystem::path IniPath(const std::filesystem::path& directory) {
    return directory / kIniName;
}

std::string ConfigJson(const LauncherConfig& config) {
    std::string json = "{\n";
    json += "    \"format\": " + std::to_string(config.format) + ",\n";
    json += "    \"version\": " + std::to_string(config.version) + ",\n";
    json += "    \"width\": " + std::to_string(config.width) + ",\n";
    json += "    \"height\": " + std::to_string(config.height) + ",\n";
    json += "    \"graphic\": " + std::to_string(config.graphic) + ",\n";
    json += "    \"brightness\": " + std::to_string(config.brightness) + ",\n";
    json += "    \"changed\": " + std::to_string(config.changed) + ",\n";
    json += "    \"sound\": " + std::to_string(config.sound) + ",\n";
    json += "    \"language\": " + std::to_string(config.language) + ",\n";
    json += "    \"graphic2\": " + std::to_string(config.graphic2) + ",\n";
    json += "    \"graphic1_check\": " + std::to_string(config.graphic1Check) + "\n";
    json += "  }";
    return json;
}

std::string IniJson(const GlobalIni& ini) {
    const char* kind = ini.kind == GlobalIniKind::Encoded
                           ? "encoded"
                           : (ini.kind == GlobalIniKind::Text ? "text" : "unknown");
    std::string json = "{\n";
    json += "    \"kind\": ";
    json += JsonQuote(kind);
    json += ",\n";
    json += "    \"size\": " + std::to_string(ini.Bytes().size()) + ",\n";
    if (ini.kind == GlobalIniKind::Encoded) {
        json += "    \"name\": " + JsonQuote(ini.name) + ",\n";
        json += "    \"name_len\": " + std::to_string(ini.nameLen) + ",\n";
        json += "    \"payload_len\": " + std::to_string(ini.payloadLen) + ",\n";
        json += "    \"trailer_len\": " + std::to_string(ini.trailerLen) + ",\n";
        json += "    \"magic1\": " + JsonQuote(ToHex(std::span<const uint8_t>(
                                    reinterpret_cast<const uint8_t*>(&ini.magic1), 4))) + ",\n";
        json += "    \"magic2\": " + JsonQuote(ToHex(std::span<const uint8_t>(
                                    reinterpret_cast<const uint8_t*>(&ini.magic2), 4))) + "\n";
    } else {
        json += "    \"text_bytes\": " + std::to_string(ini.Bytes().size()) + "\n";
    }
    json += "  }";
    return json;
}

int DumpFolder(const std::filesystem::path& directory) {
    std::string json = "{\n";
    json += "  \"dir\": " + JsonQuote(PathToUtf8(directory)) + ",\n";

    std::string error;
    LauncherConfig config;
    if (LoadConfigFile(ConfigPath(directory), config, error)) {
        json += "  \"silkcfg\": " + ConfigJson(config) + ",\n";
    } else {
        json += "  \"silkcfg\": null,\n  \"silkcfg_error\": " + JsonQuote(error) + ",\n";
    }

    GlobalIni ini;
    if (LoadGlobalIniFile(IniPath(directory), ini, error)) {
        json += "  \"global_ini\": " + IniJson(ini) + "\n";
    } else {
        json += "  \"global_ini\": null,\n  \"global_ini_error\": " + JsonQuote(error) + "\n";
    }

    json += "}\n";
    Emit(json);
    return 0;
}

bool ApplyConfigField(LauncherConfig& config, const std::string& key, long long value) {
    if (key == "format") {
        config.format = static_cast<uint32_t>(value);
    } else if (key == "version") {
        config.version = static_cast<uint32_t>(value);
    } else if (key == "width") {
        config.width = static_cast<uint32_t>(value);
    } else if (key == "height") {
        config.height = static_cast<uint32_t>(value);
    } else if (key == "graphic") {
        config.graphic = static_cast<uint8_t>(value);
    } else if (key == "brightness") {
        config.brightness = static_cast<uint8_t>(value);
    } else if (key == "sound") {
        config.sound = static_cast<uint8_t>(value);
    } else if (key == "language") {
        config.language = static_cast<uint8_t>(value);
    } else if (key == "graphic2") {
        config.graphic2 = static_cast<uint8_t>(value);
    } else if (key == "graphic1_check") {
        config.graphic1Check = static_cast<uint8_t>(value);
    } else {
        return false;
    }
    return true;
}

int SetFolder(const std::filesystem::path& directory,
              const std::vector<std::string>& assignments) {
    if (assignments.empty()) {
        Emit("FAIL: --set needs at least one KEY=VALUE\n", true);
        return 2;
    }

    std::string error;
    LauncherConfig config;
    if (!LoadConfigFile(ConfigPath(directory), config, error)) {
        Emit("FAIL: " + error + "\n", true);
        return 1;
    }

    for (const std::string& assignment : assignments) {
        const size_t equals = assignment.find('=');
        if (equals == std::string::npos) {
            Emit("FAIL: --set expects KEY=VALUE, got " + assignment + "\n", true);
            return 2;
        }
        const std::string key = CleanPath(assignment.substr(0, equals));
        long long value = 0;
        if (!ParseWhole(assignment.substr(equals + 1), value)) {
            Emit("FAIL: " + key + " needs a whole number\n", true);
            return 2;
        }
        if (!ApplyConfigField(config, key, value)) {
            Emit("FAIL: unknown silkcfg key " + key + "\n" + UsageText(), true);
            return 2;
        }
    }

    if (!SaveConfigFile(ConfigPath(directory), config, error)) {
        Emit("FAIL: " + error + "\n", true);
        return 1;
    }

    LauncherConfig saved;
    if (!LoadConfigFile(ConfigPath(directory), saved, error)) {
        Emit("FAIL: " + error + "\n", true);
        return 1;
    }
    Emit(ConfigJson(saved) + "\n");
    return 0;
}

int RestoreFolder(const std::filesystem::path& directory) {
    std::string error;
    std::string result = "{\n";
    const bool configRestored = RestoreConfigFile(ConfigPath(directory), error);
    result += "  \"silkcfg\": " + std::string(configRestored ? "true" : "false");
    if (!configRestored) {
        result += ",\n  \"silkcfg_error\": " + JsonQuote(error);
    }

    error.clear();
    const bool iniRestored = RestoreGlobalIniFile(IniPath(directory), error);
    result += ",\n  \"global_ini\": " + std::string(iniRestored ? "true" : "false");
    if (!iniRestored) {
        result += ",\n  \"global_ini_error\": " + JsonQuote(error);
    }
    result += "\n}\n";

    Emit(result, !configRestored && !iniRestored);
    return configRestored || iniRestored ? 0 : 1;
}

int DumpIni(const std::filesystem::path& path) {
    GlobalIni ini;
    std::string error;
    if (!LoadGlobalIniFile(path, ini, error)) {
        Emit("FAIL: " + error + "\n", true);
        return 1;
    }
    Emit(IniJson(ini) + "\n");
    return 0;
}

// Applies one mutation to the container at `path`, saves it and prints the
// result.  Exactly one switch reaches here per run.
enum class IniAction { None, Name, PayloadOut, PayloadIn, TrailerOut, TrailerIn, Text, Replace };

int EditIni(const std::filesystem::path& path, IniAction action, const std::string& argument) {
    std::string error;

    if (action == IniAction::Replace) {
        std::vector<uint8_t> replacement;
        if (!ReadAllBytes(PathFromUtf8(argument), replacement, error)) {
            Emit("FAIL: " + error + "\n", true);
            return 1;
        }
        // The replacement may be an encoded container or a plain-text INI, but
        // it must be one of those; a random blob would leave the client with an
        // unreadable file.
        GlobalIni probe;
        if (!probe.Parse(replacement, error)) {
            Emit("FAIL: " + error + "\n", true);
            return 1;
        }
        if (!probe.Validate(error)) {
            Emit("FAIL: " + error + "\n", true);
            return 1;
        }

        GlobalIni current;
        if (!LoadGlobalIniFile(path, current, error)) {
            Emit("FAIL: " + error + "\n", true);
            return 1;
        }
        current = std::move(probe);
        if (!SaveGlobalIniFile(path, current, error)) {
            Emit("FAIL: " + error + "\n", true);
            return 1;
        }
        Emit(IniJson(current) + "\n");
        return 0;
    }

    GlobalIni ini;
    if (!LoadGlobalIniFile(path, ini, error)) {
        Emit("FAIL: " + error + "\n", true);
        return 1;
    }

    switch (action) {
        case IniAction::Name:
            if (!ini.SetName(argument, error)) {
                Emit("FAIL: " + error + "\n", true);
                return 1;
            }
            break;
        case IniAction::PayloadOut: {
            const std::vector<uint8_t> payload = ini.Payload();
            if (!WriteAllBytes(PathFromUtf8(argument), payload, error)) {
                Emit("FAIL: " + error + "\n", true);
                return 1;
            }
            Emit("{\n  \"payload_bytes\": " + std::to_string(payload.size()) + "\n}\n");
            return 0;
        }
        case IniAction::PayloadIn: {
            std::vector<uint8_t> payload;
            if (!ReadAllBytes(PathFromUtf8(argument), payload, error)) {
                Emit("FAIL: " + error + "\n", true);
                return 1;
            }
            if (!ini.SetPayload(payload, error)) {
                Emit("FAIL: " + error + "\n", true);
                return 1;
            }
            break;
        }
        case IniAction::TrailerOut: {
            const std::vector<uint8_t> trailer = ini.Trailer();
            if (!WriteAllBytes(PathFromUtf8(argument), trailer, error)) {
                Emit("FAIL: " + error + "\n", true);
                return 1;
            }
            Emit("{\n  \"trailer_bytes\": " + std::to_string(trailer.size()) + "\n}\n");
            return 0;
        }
        case IniAction::TrailerIn: {
            std::vector<uint8_t> trailer;
            if (!ReadAllBytes(PathFromUtf8(argument), trailer, error)) {
                Emit("FAIL: " + error + "\n", true);
                return 1;
            }
            if (!ini.SetTrailer(trailer, error)) {
                Emit("FAIL: " + error + "\n", true);
                return 1;
            }
            break;
        }
        case IniAction::Text: {
            std::vector<uint8_t> bytes;
            if (!ReadAllBytes(PathFromUtf8(argument), bytes, error)) {
                Emit("FAIL: " + error + "\n", true);
                return 1;
            }
            if (!ini.SetText(std::string_view(reinterpret_cast<const char*>(bytes.data()),
                                             bytes.size()),
                             error)) {
                Emit("FAIL: " + error + "\n", true);
                return 1;
            }
            break;
        }
        default:
            Emit("FAIL: no INI action\n", true);
            return 2;
    }

    if (!SaveGlobalIniFile(path, ini, error)) {
        Emit("FAIL: " + error + "\n", true);
        return 1;
    }
    Emit(IniJson(ini) + "\n");
    return 0;
}

bool TakeValue(std::string_view argument, std::string_view name, int argc, char** argv,
               int& index, std::string& out) {
    if (argument == name) {
        if (index + 1 >= argc) {
            Emit("FAIL: " + std::string(name) + " expects a value\n", true);
            return true;
        }
        out = argv[++index];
        return true;
    }
    const std::string prefix = std::string(name) + "=";
    if (argument.size() > prefix.size() && argument.substr(0, prefix.size()) == prefix) {
        out = std::string(argument.substr(prefix.size()));
        return true;
    }
    return false;
}

} // namespace

int main(int argc, char** argv) {
    PrepareConsoleOutput();

    std::string dir;
    std::string ini;
    std::string iniName;
    std::string payloadOut;
    std::string payloadIn;
    std::string trailerOut;
    std::string trailerIn;
    std::string text;
    std::string replace;
    std::vector<std::string> assignments;
    bool haveDir = false;
    bool haveIni = false;
    bool haveName = false;
    bool havePayloadOut = false;
    bool havePayloadIn = false;
    bool haveTrailerOut = false;
    bool haveTrailerIn = false;
    bool haveText = false;
    bool haveReplace = false;
    bool wantDump = false;
    bool wantRestore = false;
    bool sawCommand = false;

    try {
        for (int index = 1; index < argc; ++index) {
            const std::string_view argument = argv[index];
            if (argument == "-h" || argument == "--help") {
                Emit(UsageText());
                return 0;
            }
            if (argument == "--dump") {
                wantDump = true;
                sawCommand = true;
                continue;
            }
            if (argument == "--restore") {
                wantRestore = true;
                sawCommand = true;
                continue;
            }

            std::string value;
            if (TakeValue(argument, "--dir", argc, argv, index, value)) {
                dir = value;
                haveDir = true;
                continue;
            }
            if (TakeValue(argument, "--ini", argc, argv, index, value)) {
                ini = value;
                haveIni = true;
                sawCommand = true;
                continue;
            }
            if (TakeValue(argument, "--ini-name", argc, argv, index, value)) {
                iniName = value;
                haveName = true;
                sawCommand = true;
                continue;
            }
            if (TakeValue(argument, "--ini-payload-out", argc, argv, index, value)) {
                payloadOut = value;
                havePayloadOut = true;
                sawCommand = true;
                continue;
            }
            if (TakeValue(argument, "--ini-payload-in", argc, argv, index, value)) {
                payloadIn = value;
                havePayloadIn = true;
                sawCommand = true;
                continue;
            }
            if (TakeValue(argument, "--ini-trailer-out", argc, argv, index, value)) {
                trailerOut = value;
                haveTrailerOut = true;
                sawCommand = true;
                continue;
            }
            if (TakeValue(argument, "--ini-trailer-in", argc, argv, index, value)) {
                trailerIn = value;
                haveTrailerIn = true;
                sawCommand = true;
                continue;
            }
            if (TakeValue(argument, "--ini-text", argc, argv, index, value)) {
                text = value;
                haveText = true;
                sawCommand = true;
                continue;
            }
            if (TakeValue(argument, "--ini-replace", argc, argv, index, value)) {
                replace = value;
                haveReplace = true;
                sawCommand = true;
                continue;
            }
            if (TakeValue(argument, "--set", argc, argv, index, value)) {
                assignments.push_back(value);
                sawCommand = true;
                continue;
            }
            Emit("FAIL: unrecognized argument: " + std::string(argument) + "\n" + UsageText(),
                 true);
            return 2;
        }

        int iniActions = 0;
        iniActions += haveName ? 1 : 0;
        iniActions += havePayloadOut ? 1 : 0;
        iniActions += havePayloadIn ? 1 : 0;
        iniActions += haveTrailerOut ? 1 : 0;
        iniActions += haveTrailerIn ? 1 : 0;
        iniActions += haveText ? 1 : 0;
        iniActions += haveReplace ? 1 : 0;
        const int commands = iniActions + (wantDump ? 1 : 0) + (wantRestore ? 1 : 0) +
                             (assignments.empty() ? 0 : 1);

        if (iniActions > 0 && !haveIni) {
            Emit("FAIL: the --ini-* switches need --ini PATH\n" + UsageText(), true);
            return 2;
        }
        if (haveIni && (wantDump || wantRestore || !assignments.empty())) {
            Emit("FAIL: --ini works on one file; drop --dump/--restore/--set\n" + UsageText(),
                 true);
            return 2;
        }
        if (iniActions > 1) {
            Emit("FAIL: use one --ini-* switch per run\n" + UsageText(), true);
            return 2;
        }
        if ((haveName || havePayloadIn || haveTrailerIn || haveText || haveReplace) && wantDump) {
            Emit("FAIL: --dump cannot be combined with an edit\n" + UsageText(), true);
            return 2;
        }
        if (commands > 1) {
            Emit("FAIL: one command per run\n" + UsageText(), true);
            return 2;
        }

        if (!sawCommand) {
            const std::filesystem::path folder =
                haveDir ? std::filesystem::path(CleanPath(dir)) : ExecutableDirectory();
            return srocfg::RunConfigWindow(&folder);
        }

        const std::filesystem::path folder =
            haveDir ? std::filesystem::path(CleanPath(dir)) : ExecutableDirectory();

        if (wantDump) {
            return DumpFolder(folder);
        }
        if (wantRestore) {
            return RestoreFolder(folder);
        }
        if (!assignments.empty()) {
            return SetFolder(folder, assignments);
        }
        if (haveName) {
            return EditIni(std::filesystem::path(CleanPath(ini)), IniAction::Name, iniName);
        }
        if (havePayloadOut) {
            return EditIni(std::filesystem::path(CleanPath(ini)), IniAction::PayloadOut,
                           CleanPath(payloadOut));
        }
        if (havePayloadIn) {
            return EditIni(std::filesystem::path(CleanPath(ini)), IniAction::PayloadIn,
                           CleanPath(payloadIn));
        }
        if (haveTrailerOut) {
            return EditIni(std::filesystem::path(CleanPath(ini)), IniAction::TrailerOut,
                           CleanPath(trailerOut));
        }
        if (haveTrailerIn) {
            return EditIni(std::filesystem::path(CleanPath(ini)), IniAction::TrailerIn,
                           CleanPath(trailerIn));
        }
        if (haveText) {
            return EditIni(std::filesystem::path(CleanPath(ini)), IniAction::Text,
                           CleanPath(text));
        }
        if (haveReplace) {
            return EditIni(std::filesystem::path(CleanPath(ini)), IniAction::Replace,
                           CleanPath(replace));
        }
        if (haveIni) {
            return DumpIni(std::filesystem::path(CleanPath(ini)));
        }
    } catch (const std::exception& exc) {
        Emit("FAIL: " + std::string(exc.what()) + "\n", true);
        return 1;
    }

    Emit("FAIL: nothing to do\n" + UsageText(), true);
    return 2;
}
