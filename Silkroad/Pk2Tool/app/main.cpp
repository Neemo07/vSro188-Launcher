#include "EditorWindow.h"
#include "LauncherEntries.h"
#include "Pk2Rebuild.h"

#include <windows.h>

#include <cstdio>
#include <exception>
#include <filesystem>
#include <string>
#include <string_view>

namespace {

constexpr char kTitle[] = "PK2ipinput";

std::string NumberOrNull(const auto& value) {
    return value ? std::to_string(*value) : std::string("null");
}

bool StdoutUsable() {
    const HANDLE handle = ::GetStdHandle(STD_OUTPUT_HANDLE);
    return handle != nullptr && handle != INVALID_HANDLE_VALUE;
}

// This is a GUI binary: double-clicking it must not open a console window.  A
// shell started with --dump/--restore gives the process no console, so attach to
// the parent one; scripts and pipes already pass a valid stdout handle.
void PrepareOutput() {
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

// Writes to the console or pipe when there is one, otherwise shows the text in
// a message box (started from Explorer, where nothing is connected).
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
        "usage: PK2ipinput [-h] [--pk2 PK2] [--dump ARCHIVE] [--restore ARCHIVE]\n"
        "                     [--rebuild ARCHIVE [--out PATH] [--password PASS]]\n"
        "\n"
        "Edit the launcher entries inside Media.pk2.\n"
        "\n"
        "options:\n"
        "  -h, --help            show this help message and exit\n"
        "  --pk2 PK2             archive to open in the window\n"
        "  --dump ARCHIVE        print the entries as JSON\n"
        "  --restore ARCHIVE     restore the last backup\n"
        "  --rebuild ARCHIVE     write a compacted copy of the archive\n"
        "  --out PATH            rebuild destination (default: <archive>.rebuilt)\n"
        "  --password PASS       archive password (default: 169841)\n";
}

int Rebuild(const std::filesystem::path& archive, const std::filesystem::path& output,
            const std::string& password) {
    pk2tool::RebuildStats stats;
    std::string error;
    try {
        if (!pk2tool::RebuildArchive(archive, output, password, stats, error)) {
            Emit("FAIL: " + error + "\n", true);
            return 1;
        }
    } catch (const std::exception& exc) {
        Emit("FAIL: " + std::string(exc.what()) + "\n", true);
        return 1;
    }

    std::string json = "{\n";
    json += "  \"source\": " + pk2tool::JsonQuote(archive.string()) + ",\n";
    json += "  \"output\": " + pk2tool::JsonQuote(output.string()) + ",\n";
    json += "  \"files\": " + std::to_string(stats.files) + ",\n";
    json += "  \"folders\": " + std::to_string(stats.folders) + ",\n";
    json += "  \"payload_bytes\": " + std::to_string(stats.payloadBytes) + ",\n";
    json += "  \"source_bytes\": " + std::to_string(stats.sourceBytes) + ",\n";
    json += "  \"output_bytes\": " + std::to_string(stats.outputBytes) + "\n";
    json += "}\n";
    Emit(json);
    return 0;
}

int Dump(const std::filesystem::path& archive) {
    pk2tool::LauncherEntries entries;
    std::string error;
    try {
        if (!pk2tool::LoadEntries(archive, entries, error)) {
            Emit("FAIL: " + error + "\n", true);
            return 1;
        }
    } catch (const std::exception& exc) {
        Emit("FAIL: " + std::string(exc.what()) + "\n", true);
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
    Emit(json);
    return 0;
}

enum class Take {
    No,
    Yes,
    Error,
};

// Matches --name=value as well as --name value.
Take TakeValue(std::string_view argument, std::string_view name, int argc, char** argv,
               int& index, std::string& out) {
    if (argument == name) {
        if (index + 1 >= argc) {
            Emit("FAIL: " + std::string(name) + " expects a value\n", true);
            return Take::Error;
        }
        out = argv[++index];
        return Take::Yes;
    }
    const std::string prefix = std::string(name) + "=";
    if (argument.size() > prefix.size() && argument.substr(0, prefix.size()) == prefix) {
        out = std::string(argument.substr(prefix.size()));
        return Take::Yes;
    }
    return Take::No;
}

} // namespace

int main(int argc, char** argv) {
    std::string pk2;
    std::string dump;
    std::string restore;
    std::string rebuild;
    std::string out;
    std::string password = pk2tool::kDefaultPassword;
    bool havePk2 = false;
    bool haveDump = false;
    bool haveRestore = false;
    bool haveRebuild = false;
    bool haveOut = false;
    bool havePassword = false;

    PrepareOutput();
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        if (argument == "-h" || argument == "--help") {
            Emit(UsageText());
            return 0;
        }
        const Take pk2Take = TakeValue(argument, "--pk2", argc, argv, index, pk2);
        const Take dumpTake = TakeValue(argument, "--dump", argc, argv, index, dump);
        const Take restoreTake = TakeValue(argument, "--restore", argc, argv, index, restore);
        const Take rebuildTake = TakeValue(argument, "--rebuild", argc, argv, index, rebuild);
        const Take outTake = TakeValue(argument, "--out", argc, argv, index, out);
        const Take passwordTake = TakeValue(argument, "--password", argc, argv, index, password);
        if (pk2Take == Take::Error || dumpTake == Take::Error || restoreTake == Take::Error ||
            rebuildTake == Take::Error || outTake == Take::Error || passwordTake == Take::Error) {
            return 2;
        }
        if (pk2Take == Take::Yes) {
            havePk2 = true;
            continue;
        }
        if (dumpTake == Take::Yes) {
            haveDump = true;
            continue;
        }
        if (restoreTake == Take::Yes) {
            haveRestore = true;
            continue;
        }
        if (rebuildTake == Take::Yes) {
            haveRebuild = true;
            continue;
        }
        if (outTake == Take::Yes) {
            haveOut = true;
            continue;
        }
        if (passwordTake == Take::Yes) {
            havePassword = true;
            continue;
        }
        Emit("FAIL: unrecognized argument: " + std::string(argument) + "\n" + UsageText(),
             true);
        return 2;
    }

    if (!haveRebuild && (haveOut || havePassword)) {
        Emit("FAIL: --out and --password require --rebuild\n" + UsageText(), true);
        return 2;
    }
    if (haveRebuild && (haveDump || haveRestore || havePk2)) {
        Emit("FAIL: --rebuild cannot be combined with --pk2, --dump or --restore\n" +
                 UsageText(),
             true);
        return 2;
    }

    if (haveRebuild) {
        const std::filesystem::path source(rebuild);
        const std::filesystem::path target = haveOut ? std::filesystem::path(out)
                                                     : std::filesystem::path(rebuild + ".rebuilt");
        return Rebuild(source, target, password);
    }
    if (haveDump) {
        return Dump(std::filesystem::path(dump));
    }
    if (haveRestore) {
        try {
            std::string error;
            if (!pk2tool::RestoreEntries(std::filesystem::path(restore), error)) {
                Emit("FAIL: " + error + "\n", true);
                return 1;
            }
        } catch (const std::exception& exc) {
            Emit("FAIL: " + std::string(exc.what()) + "\n", true);
            return 1;
        }
        Emit("restored\n");
        return 0;
    }

    const std::filesystem::path archive(pk2);
    return pk2tool::RunEditor(havePk2 ? &archive : nullptr);
}
