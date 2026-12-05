#include "GlobalIni.h"

#include "FileUtil.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <utility>

namespace {

constexpr uint32_t kLiveMagic1 = 0x32812622u;
constexpr uint32_t kLiveMagic2 = 0x32812621u;
constexpr uint32_t kMaxNameBytes = 260;
constexpr uint32_t kMaxTrailerBytes = 1024u * 1024u;

uint32_t ReadU32(const uint8_t* p) noexcept {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

void AppendU32(std::vector<uint8_t>& out, uint32_t value) {
    out.push_back(static_cast<uint8_t>(value & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 24) & 0xFFu));
}

bool IsPrintableAscii(uint8_t c) noexcept {
    return c >= 0x20 && c <= 0x7E;
}

bool EndsWithIni(std::string_view text) noexcept {
    if (text.size() < 4) {
        return false;
    }
    const std::string_view suffix = text.substr(text.size() - 4);
    return (suffix[0] == '.') &&
           (suffix[1] == 'i' || suffix[1] == 'I') &&
           (suffix[2] == 'n' || suffix[2] == 'N') &&
           (suffix[3] == 'i' || suffix[3] == 'I');
}

bool LooksLikeText(std::span<const uint8_t> bytes) noexcept {
    if (bytes.empty()) {
        return false;
    }
    for (const uint8_t c : bytes) {
        if (c == 0) {
            return false;
        }
        if (c == '\t' || c == '\n' || c == '\r') {
            continue;
        }
        if (!IsPrintableAscii(c)) {
            return false;
        }
    }
    return true;
}

// A name region may carry one trailing NUL, which is how the shipped file
// stores "SilkRoadGlobal.ini" in 19 bytes.
bool IsPrintableName(std::span<const uint8_t> bytes, size_t offset, size_t length) noexcept {
    if (length == 0 || offset > bytes.size() || length > bytes.size() - offset) {
        return false;
    }
    size_t end = length;
    if (bytes[offset + length - 1] == 0) {
        end = length - 1;
    }
    for (size_t i = 0; i < end; ++i) {
        if (!IsPrintableAscii(bytes[offset + i])) {
            return false;
        }
    }
    return end > 0;
}

// Splits a raw name region into the display name and the terminator flag.
std::string NameFromRegion(std::span<const uint8_t> bytes, size_t offset, size_t length,
                           bool& terminated) {
    terminated = length > 0 && bytes[offset + length - 1] == 0;
    const size_t textLength = terminated ? length - 1 : length;
    return std::string(reinterpret_cast<const char*>(bytes.data() + offset), textLength);
}

bool ValidName(std::string_view name, std::string& error) {
    if (name.empty()) {
        error = "embedded name cannot be empty";
        return false;
    }
    if (name.size() + 1 > kMaxNameBytes) {
        error = "embedded name is longer than 259 bytes";
        return false;
    }
    for (const char c : name) {
        const auto uc = static_cast<unsigned char>(c);
        if (!IsPrintableAscii(uc)) {
            error = "embedded name must be printable ASCII";
            return false;
        }
    }
    if (!EndsWithIni(name)) {
        error = "embedded name must end in .ini";
        return false;
    }
    return true;
}

// The name region as stored: the text plus one NUL when the file carries one.
std::vector<uint8_t> NameRegion(std::string_view name, bool terminated) {
    std::vector<uint8_t> region(name.begin(), name.end());
    if (terminated) {
        region.push_back(0);
    }
    return region;
}

// Rebuilds the whole container from its parts and reparses it.
bool Rebuild(std::span<const uint8_t> payload, std::span<const uint8_t> nameRegion,
             std::span<const uint8_t> trailer, uint32_t magic1, uint32_t magic2,
             GlobalIni& target, std::string& error) {
    std::vector<uint8_t> image;
    image.reserve(payload.size() + nameRegion.size() + trailer.size() + 16);
    image.insert(image.end(), payload.begin(), payload.end());
    image.insert(image.end(), nameRegion.begin(), nameRegion.end());
    image.insert(image.end(), trailer.begin(), trailer.end());
    AppendU32(image, magic1);
    AppendU32(image, static_cast<uint32_t>(nameRegion.size()));
    AppendU32(image, static_cast<uint32_t>(trailer.size()));
    AppendU32(image, magic2);

    if (!target.Parse(image, error)) {
        return false;
    }
    if (target.kind != GlobalIniKind::Encoded) {
        error = "rebuilt container no longer parses as an encoded INI";
        return false;
    }
    return true;
}

} // namespace

bool GlobalIni::Parse(std::span<const uint8_t> input, std::string& error) {
    bytes.assign(input.begin(), input.end());
    kind = GlobalIniKind::Unknown;
    magic1 = 0;
    nameLen = 0;
    trailerLen = 0;
    magic2 = 0;
    nameOffset = 0;
    payloadLen = 0;
    name.clear();
    nameTerminated = false;
    error.clear();

    if (bytes.size() >= 16) {
        const size_t footer = bytes.size() - 16;
        magic1 = ReadU32(bytes.data() + footer);
        nameLen = ReadU32(bytes.data() + footer + 4);
        trailerLen = ReadU32(bytes.data() + footer + 8);
        magic2 = ReadU32(bytes.data() + footer + 12);

        const bool magicMatch = magic1 == kLiveMagic1 && magic2 == kLiveMagic2;
        if (nameLen >= 1 && nameLen <= kMaxNameBytes && nameLen <= footer &&
            trailerLen <= footer - nameLen) {
            const size_t candidateOffset = footer - nameLen - trailerLen;
            if (IsPrintableName(bytes, candidateOffset, nameLen)) {
                bool terminated = false;
                std::string candidate = NameFromRegion(bytes, candidateOffset, nameLen,
                                                       terminated);
                if (magicMatch || EndsWithIni(candidate)) {
                    kind = GlobalIniKind::Encoded;
                    nameOffset = candidateOffset;
                    payloadLen = candidateOffset;
                    name = std::move(candidate);
                    nameTerminated = terminated;
                    return true;
                }
            }
        }
    }

    if (LooksLikeText(bytes)) {
        kind = GlobalIniKind::Text;
    }
    return true;
}

std::vector<uint8_t> GlobalIni::Payload() const {
    if (kind != GlobalIniKind::Encoded || payloadLen > bytes.size()) {
        return {};
    }
    return std::vector<uint8_t>(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(payloadLen));
}

std::vector<uint8_t> GlobalIni::Trailer() const {
    if (kind != GlobalIniKind::Encoded) {
        return {};
    }
    const size_t begin = nameOffset + nameLen;
    if (begin > bytes.size() || trailerLen > bytes.size() - begin) {
        return {};
    }
    return std::vector<uint8_t>(bytes.begin() + static_cast<std::ptrdiff_t>(begin),
                                bytes.begin() + static_cast<std::ptrdiff_t>(begin + trailerLen));
}

std::string GlobalIni::Text() const {
    if (kind != GlobalIniKind::Text) {
        return {};
    }
    return std::string(bytes.begin(), bytes.end());
}

bool GlobalIni::SetName(std::string_view newName, std::string& error) {
    if (kind != GlobalIniKind::Encoded) {
        error = "embedded name is only present in an encoded container";
        return false;
    }
    if (!ValidName(newName, error)) {
        return false;
    }

    const std::vector<uint8_t> payload = Payload();
    const std::vector<uint8_t> trailer = Trailer();
    return Rebuild(payload, NameRegion(newName, nameTerminated), trailer, magic1, magic2, *this,
                   error);
}

bool GlobalIni::SetPayload(std::span<const uint8_t> newPayload, std::string& error) {
    if (kind != GlobalIniKind::Encoded) {
        error = "payload editing is only available for an encoded container";
        return false;
    }
    if (newPayload.size() > 0xFFFFFFFFull) {
        error = "payload is too large";
        return false;
    }

    const std::vector<uint8_t> trailer = Trailer();
    const auto nameBegin = bytes.begin() + static_cast<std::ptrdiff_t>(nameOffset);
    const std::vector<uint8_t> nameBytes(nameBegin,
                                         nameBegin + static_cast<std::ptrdiff_t>(nameLen));
    return Rebuild(newPayload, nameBytes, trailer, magic1, magic2, *this, error);
}

bool GlobalIni::SetTrailer(std::span<const uint8_t> newTrailer, std::string& error) {
    if (kind != GlobalIniKind::Encoded) {
        error = "trailer editing is only available for an encoded container";
        return false;
    }
    if (newTrailer.size() > kMaxTrailerBytes) {
        error = "trailer is larger than 1 MiB";
        return false;
    }

    const std::vector<uint8_t> payload = Payload();
    const auto nameBegin = bytes.begin() + static_cast<std::ptrdiff_t>(nameOffset);
    const std::vector<uint8_t> nameBytes(nameBegin,
                                         nameBegin + static_cast<std::ptrdiff_t>(nameLen));
    return Rebuild(payload, nameBytes, newTrailer, magic1, magic2, *this, error);
}

bool GlobalIni::SetText(std::string_view text, std::string& error) {
    if (kind != GlobalIniKind::Text) {
        error = "text editing is only available for a plain-text INI";
        return false;
    }
    if (text.empty()) {
        error = "refusing to write an empty INI";
        return false;
    }
    if (text.find('\0') != std::string_view::npos) {
        error = "text contains a NUL byte";
        return false;
    }
    std::vector<uint8_t> candidate(text.begin(), text.end());
    if (!LooksLikeText(candidate)) {
        error = "text contains non-printable bytes; use Replace file instead";
        return false;
    }
    bytes = std::move(candidate);
    return true;
}

bool GlobalIni::Validate(std::string& error) const {
    if (kind == GlobalIniKind::Unknown) {
        error = "unknown container; replace the whole file with a valid INI or encoded image";
        return false;
    }
    if (kind == GlobalIniKind::Text) {
        if (bytes.empty() || !LooksLikeText(bytes)) {
            error = "plain-text INI is empty or contains non-printable bytes";
            return false;
        }
        return true;
    }

    if (bytes.size() < 16) {
        error = "encoded container is shorter than its 16-byte footer";
        return false;
    }
    if (payloadLen + nameLen + trailerLen + 16 != bytes.size()) {
        error = "encoded container lengths do not add up to the file size";
        return false;
    }
    if (name.size() + (nameTerminated ? 1u : 0u) != nameLen) {
        error = "embedded name length does not match nameLen";
        return false;
    }
    const size_t trailerBegin = nameOffset + nameLen;
    if (nameOffset != payloadLen || trailerBegin > bytes.size() ||
        trailerLen > bytes.size() - trailerBegin) {
        error = "encoded container offsets are out of range";
        return false;
    }
    const size_t footer = bytes.size() - 16;
    if (ReadU32(bytes.data() + footer) != magic1 ||
        ReadU32(bytes.data() + footer + 4) != nameLen ||
        ReadU32(bytes.data() + footer + 8) != trailerLen ||
        ReadU32(bytes.data() + footer + 12) != magic2) {
        error = "encoded container footer does not match the parsed fields";
        return false;
    }
    if (!ValidName(name, error)) {
        return false;
    }

    GlobalIni check;
    std::string parseError;
    if (!check.Parse(bytes, parseError)) {
        error = parseError;
        return false;
    }
    if (check.kind != GlobalIniKind::Encoded || check.Payload() != Payload() ||
        check.Trailer() != Trailer() || check.name != name ||
        check.nameTerminated != nameTerminated) {
        error = "encoded container does not round-trip through the parser";
        return false;
    }
    return true;
}

bool LoadGlobalIniFile(const std::filesystem::path& path, GlobalIni& ini, std::string& error) {
    std::vector<uint8_t> bytes;
    if (!ReadAllBytes(path, bytes, error)) {
        return false;
    }
    return ini.Parse(bytes, error);
}

bool SaveGlobalIniFile(const std::filesystem::path& path, GlobalIni& ini, std::string& error) {
    if (!ini.Validate(error)) {
        return false;
    }

    std::error_code existsError;
    const bool existed = std::filesystem::exists(path, existsError);
    if (existsError) {
        error = "cannot inspect " + PathToUtf8(path) + ": " + existsError.message();
        return false;
    }
    if (!SaveBytesVerified(path, ini.bytes, error)) {
        return false;
    }

    GlobalIni check;
    std::string readError;
    if (!LoadGlobalIniFile(path, check, readError) || check.bytes != ini.bytes) {
        std::string detail = "saved INI did not read back identically" +
                             (readError.empty() ? std::string() : (": " + readError));
        if (existed) {
            std::string restoreError;
            if (!RestoreFromBackup(path, restoreError)) {
                detail += "; restoring the backup failed: " + restoreError;
            }
        } else {
            std::error_code removeError;
            std::filesystem::remove(path, removeError);
            if (removeError) {
                detail += "; removing the new file failed: " + removeError.message();
            }
        }
        error = detail;
        return false;
    }
    ini = std::move(check);
    return true;
}

bool RestoreGlobalIniFile(const std::filesystem::path& path, std::string& error) {
    if (!RestoreFromBackup(path, error)) {
        return false;
    }
    GlobalIni check;
    std::string readError;
    if (!LoadGlobalIniFile(path, check, readError)) {
        error = "restored INI did not parse: " + readError;
        return false;
    }
    return true;
}
