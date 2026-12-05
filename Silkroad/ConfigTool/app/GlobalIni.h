#pragma once

// SilkRoadGlobal.ini is a self-describing container in the shipped client:
//
//   [payload: N bytes][embedded name: nameLen bytes][trailer: trailerLen bytes]
//   [u32 magic1][u32 nameLen][u32 trailerLen][u32 magic2]
//
// The live 404-byte file measures 305 + 19 + 64 + 16: the name is
// "SilkRoadGlobal.ini", magic1 is 0x32812622 and magic2 is 0x32812621.
// No binary in the client folder references the name, so the payload is opaque.
// The tool can still expose it, rename the embedded name, replace the payload
// or trailer, and replace the whole file.  A plain-text INI is recognized too,
// so a server that ships one gets normal text editing.

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

enum class GlobalIniKind { Unknown, Text, Encoded };

struct GlobalIni {
    GlobalIniKind kind{GlobalIniKind::Unknown};
    std::vector<uint8_t> bytes;

    // Encoded-container fields (zero for Text/Unknown).
    uint32_t magic1{0};
    uint32_t nameLen{0};
    uint32_t trailerLen{0};
    uint32_t magic2{0};
    size_t nameOffset{0};
    size_t payloadLen{0};
    std::string name;
    // The shipped file stores the name NUL-terminated (19 bytes for the
    // 18-character "SilkRoadGlobal.ini").  Keep that shape on rebuild.
    bool nameTerminated{false};

    // Classifies bytes.  Returns false only for an internal size problem; an
    // unclassified file is a successful parse with kind == Unknown so the GUI
    // can still show it.
    bool Parse(std::span<const uint8_t> input, std::string& error);

    // Encoded-container mutations.  Each rebuilds the whole image and reparses.
    bool SetName(std::string_view newName, std::string& error);
    bool SetPayload(std::span<const uint8_t> newPayload, std::string& error);
    bool SetTrailer(std::span<const uint8_t> newTrailer, std::string& error);

    // Plain-text mutation.  Rejects NUL bytes and empty text.
    bool SetText(std::string_view text, std::string& error);

    [[nodiscard]] std::vector<uint8_t> Payload() const;
    [[nodiscard]] std::vector<uint8_t> Trailer() const;
    [[nodiscard]] std::string Text() const;

    [[nodiscard]] const std::vector<uint8_t>& Bytes() const noexcept { return bytes; }

    bool Validate(std::string& error) const;
};

bool LoadGlobalIniFile(const std::filesystem::path& path, GlobalIni& ini, std::string& error);
bool SaveGlobalIniFile(const std::filesystem::path& path, GlobalIni& ini, std::string& error);
bool RestoreGlobalIniFile(const std::filesystem::path& path, std::string& error);
