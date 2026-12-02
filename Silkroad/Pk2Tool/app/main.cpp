#include "EditorWindow.h"
#include "LauncherEntries.h"

#include <cstdio>
#include <exception>
#include <filesystem>
#include <string>
#include <string_view>

namespace {

std::string NumberOrNull(const auto& value) {
    return value ? std::to_string(*value) : std::string("null");
}

int Dump(const std::filesystem::path& archive) {
    pk2tool::LauncherEntries entries;
    std::string error;
    try {
        if (!pk2tool::LoadEntries(archive, entries, error)) {
            std::printf("FAIL: %s\n", error.c_str());
            return 1;
        }
    } catch (const std::exception& exc) {
        std::printf("FAIL: %s\n", exc.what());
        return 1;
    }

    std::string json = "{\n";
    json += "  \"archive\": " + pk2tool::JsonQuote(archive.string()) + ",\n";
    json += "  \"present\": {\n";
    for (size_t index = 0; index < pk2tool::kEntryNames.size(); ++index) {
        json += "    " + pk2tool::JsonQuote(pk2tool::kEntryNames[index]) + ": ";
        json += entries.present[index] ? "true" : "false";
        json += index + 1 < pk2tool::kEntryNames.size() ? ",\n" : "\n";
    }
    json += "  },\n";
    json += "  \"version\": " + NumberOrNull(entries.version) + ",\n";
    json += "  \"port\": " + NumberOrNull(entries.port) + ",\n";
    json += "  \"content_id\": ";
    json += entries.contentId ? std::to_string(static_cast<unsigned>(*entries.contentId))
                              : std::string("null");
    json += ",\n";
    if (entries.divisions.empty()) {
        json += "  \"divisions\": []\n";
    } else {
        json += "  \"divisions\": [\n";
        for (size_t index = 0; index < entries.divisions.size(); ++index) {
            const pk2tool::Division& division = entries.divisions[index];
            json += "    {\n";
            json += "      \"name\": " + pk2tool::JsonQuote(division.name) + ",\n";
            if (division.addresses.empty()) {
                json += "      \"addresses\": []\n";
            } else {
                json += "      \"addresses\": [\n";
                for (size_t address = 0; address < division.addresses.size(); ++address) {
                    json += "        " + pk2tool::JsonQuote(division.addresses[address]);
                    json += address + 1 < division.addresses.size() ? ",\n" : "\n";
                }
                json += "      ]\n";
            }
            json += index + 1 < entries.divisions.size() ? "    },\n" : "    }\n";
        }
        json += "  ]\n";
    }
    json += "}\n";
    std::fputs(json.c_str(), stdout);
    return 0;
}

void PrintUsage() {
    std::fputs(
        "usage: Pk2Editor [-h] [--pk2 PK2] [--dump ARCHIVE] [--restore ARCHIVE]\n"
        "\n"
        "Edit the launcher entries inside Media.pk2.\n"
        "\n"
        "options:\n"
        "  -h, --help            show this help message and exit\n"
        "  --pk2 PK2             archive to open in the window\n"
        "  --dump ARCHIVE        print the entries as JSON\n"
        "  --restore ARCHIVE     restore the last backup\n",
        stdout);
}

// Matches --name=value as well as --name value; returns true when consumed.
bool TakeValue(std::string_view argument, std::string_view name, int argc, char** argv,
               int& index, std::string& out, bool& seen) {
    if (argument == name) {
        if (index + 1 >= argc) {
            std::printf("FAIL: %s expects a value\n", std::string(name).c_str());
            return false;
        }
        out = argv[++index];
        seen = true;
        return true;
    }
    const std::string prefix = std::string(name) + "=";
    if (argument.size() > prefix.size() && argument.substr(0, prefix.size()) == prefix) {
        out = std::string(argument.substr(prefix.size()));
        seen = true;
        return true;
    }
    return false;
}

} // namespace

int main(int argc, char** argv) {
    std::string pk2;
    std::string dump;
    std::string restore;
    bool havePk2 = false;
    bool haveDump = false;
    bool haveRestore = false;

    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        if (argument == "-h" || argument == "--help") {
            PrintUsage();
            return 0;
        }
        if (TakeValue(argument, "--pk2", argc, argv, index, pk2, havePk2) ||
            TakeValue(argument, "--dump", argc, argv, index, dump, haveDump) ||
            TakeValue(argument, "--restore", argc, argv, index, restore, haveRestore)) {
            continue;
        }
        std::printf("FAIL: unrecognized argument: %s\n", std::string(argument).c_str());
        PrintUsage();
        return 2;
    }

    if (haveDump) {
        return Dump(std::filesystem::path(dump));
    }
    if (haveRestore) {
        try {
            std::string error;
            if (!pk2tool::RestoreEntries(std::filesystem::path(restore), error)) {
                std::printf("FAIL: %s\n", error.c_str());
                return 1;
            }
        } catch (const std::exception& exc) {
            std::printf("FAIL: %s\n", exc.what());
            return 1;
        }
        std::printf("restored\n");
        return 0;
    }

    const std::filesystem::path archive(pk2);
    return pk2tool::RunEditor(havePk2 ? &archive : nullptr);
}
