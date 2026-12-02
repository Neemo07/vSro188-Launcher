#include "LauncherEntries.h"

#include "BlowFish.h"
#include "Pk2Archive.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace pk2tool {
namespace {

constexpr char kSvtKey[] = "SILKROAD";

bool IsSpace(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\v' || ch == '\f';
}

std::string Trim(std::string_view text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && IsSpace(text[begin])) {
        ++begin;
    }
    while (end > begin && IsSpace(text[end - 1])) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

std::string UntilNul(std::string_view blob) {
    const size_t nul = blob.find('\0');
    return std::string(blob.substr(0, nul == std::string_view::npos ? blob.size() : nul));
}

// Python's int() over a stripped ASCII token: optional sign, then digits.
bool ParseInteger(const std::string& text, int64_t& value) {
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
    uint64_t magnitude = 0;
    for (; pos < text.size(); ++pos) {
        const char ch = text[pos];
        if (ch < '0' || ch > '9') {
            return false;
        }
        if (magnitude > (UINT64_MAX - 9u) / 10u) {
            return false;
        }
        magnitude = magnitude * 10u + static_cast<uint64_t>(ch - '0');
    }
    if (negative) {
        if (magnitude > static_cast<uint64_t>(INT64_MAX) + 1u) {
            return false;
        }
        value = magnitude == static_cast<uint64_t>(INT64_MAX) + 1u
                    ? INT64_MIN
                    : -static_cast<int64_t>(magnitude);
    } else {
        if (magnitude > static_cast<uint64_t>(INT64_MAX)) {
            return false;
        }
        value = static_cast<int64_t>(magnitude);
    }
    return true;
}

void AppendU32(std::string& out, uint32_t value) {
    out.push_back(static_cast<char>(value & 0xFFu));
    out.push_back(static_cast<char>((value >> 8u) & 0xFFu));
    out.push_back(static_cast<char>((value >> 16u) & 0xFFu));
    out.push_back(static_cast<char>((value >> 24u) & 0xFFu));
}

bool ReadU32(std::string_view blob, size_t pos, uint32_t& value) {
    if (pos + 4 > blob.size()) {
        return false;
    }
    value = static_cast<uint32_t>(static_cast<unsigned char>(blob[pos])) |
            (static_cast<uint32_t>(static_cast<unsigned char>(blob[pos + 1])) << 8u) |
            (static_cast<uint32_t>(static_cast<unsigned char>(blob[pos + 2])) << 16u) |
            (static_cast<uint32_t>(static_cast<unsigned char>(blob[pos + 3])) << 24u);
    return true;
}

} // namespace

bool DecodeSvt(std::string_view blob, uint32_t& version, std::string& error) {
    if (blob.size() < 8) {
        error = "SV.T is shorter than one header and block";
        return false;
    }
    uint32_t length = 0;
    ReadU32(blob, 0, length);
    if (length == 0 || length > blob.size()) {
        error = "SV.T declares " + std::to_string(length) + " bytes in a " +
                std::to_string(blob.size()) + "-byte entry";
        return false;
    }
    const size_t blocks = ((static_cast<size_t>(length) + 7u) / 8u) * 8u;
    if (blocks + 4u > blob.size()) {
        error = "SV.T is truncated";
        return false;
    }
    std::string plain(blocks, '\0');
    CBlowFish cipher;
    cipher.Initialize(reinterpret_cast<const uint8_t*>(kSvtKey), 8);
    cipher.Decode(reinterpret_cast<const uint8_t*>(blob.data()) + 4, 
                  reinterpret_cast<uint8_t*>(plain.data()), length);

    const std::string text = Trim(UntilNul(plain));
    int64_t value = 0;
    if (!ParseInteger(text, value) || value < 0 ||
        static_cast<uint64_t>(value) > UINT32_MAX) {
        error = "SV.T does not hold a number: " + text;
        return false;
    }
    version = static_cast<uint32_t>(value);
    return true;
}

std::string EncodeSvt(uint32_t version) {
    const std::string text = std::to_string(version);
    const size_t blocks = ((text.size() + 7u) / 8u) * 8u;
    std::string cipher(blocks, '\0');
    CBlowFish blowfish;
    blowfish.Initialize(reinterpret_cast<const uint8_t*>(kSvtKey), 8);
    blowfish.Encode(reinterpret_cast<const uint8_t*>(text.data()),
                    reinterpret_cast<uint8_t*>(cipher.data()), text.size());

    std::string out;
    out.reserve(kSvtEntryBytes);
    AppendU32(out, static_cast<uint32_t>(text.size()));
    out.append(cipher);
    out.resize(kSvtEntryBytes, '\0');
    return out;
}

bool DecodePort(std::string_view blob, uint16_t& port, std::string& error) {
    const std::string text = Trim(UntilNul(blob));
    int64_t value = 0;
    if (!ParseInteger(text, value)) {
        error = "GATEPORT.TXT does not hold a number: " + text;
        return false;
    }
    if (value <= 0 || value >= 65536) {
        error = "GATEPORT.TXT is out of range: " + std::to_string(value);
        return false;
    }
    port = static_cast<uint16_t>(value);
    return true;
}

std::string EncodePort(uint16_t port) {
    // The shipped file is 8 bytes: the digits, NUL padded, as the launcher writes it.
    std::string out = std::to_string(port);
    out.resize(8, '\0');
    return out;
}

bool DecodeDivisionInfo(std::string_view blob, uint8_t& contentId,
                        std::vector<Division>& divisions, std::string& error) {
    size_t pos = 0;

    const auto need = [&](size_t count) {
        if (pos + count > blob.size()) {
            error = "DIVISIONINFO.TXT is truncated";
            return false;
        }
        return true;
    };
    const auto readByte = [&](uint8_t& value) {
        if (!need(1)) {
            return false;
        }
        value = static_cast<uint8_t>(blob[pos]);
        ++pos;
        return true;
    };
    const auto readString = [&](std::string& value) {
        uint32_t length = 0;
        if (!ReadU32(blob, pos, length)) {
            error = "DIVISIONINFO.TXT is truncated";
            return false;
        }
        pos += 4;
        if (!need(static_cast<size_t>(length) + 1u)) {
            error = "DIVISIONINFO.TXT is truncated";
            return false;
        }
        value.assign(blob.substr(pos, length));
        pos += static_cast<size_t>(length) + 1u;
        return true;
    };

    divisions.clear();
    if (!readByte(contentId)) {
        return false;
    }
    uint8_t count = 0;
    if (!readByte(count)) {
        return false;
    }
    for (uint8_t index = 0; index < count; ++index) {
        Division division;
        if (!readString(division.name)) {
            return false;
        }
        uint8_t channels = 0;
        if (!readByte(channels)) {
            return false;
        }
        division.addresses.resize(channels);
        for (uint8_t channel = 0; channel < channels; ++channel) {
            if (!readString(division.addresses[channel])) {
                return false;
            }
        }
        divisions.push_back(std::move(division));
    }
    if (pos != blob.size()) {
        error = "DIVISIONINFO.TXT has " + std::to_string(blob.size() - pos) +
                " trailing bytes";
        return false;
    }
    return true;
}

std::string EncodeDivisionInfo(uint8_t contentId, const std::vector<Division>& divisions) {
    std::string out;
    out.push_back(static_cast<char>(contentId));
    out.push_back(static_cast<char>(divisions.size() & 0xFFu));
    for (const Division& division : divisions) {
        AppendU32(out, static_cast<uint32_t>(division.name.size()));
        out.append(division.name);
        out.push_back('\0');
        out.push_back(static_cast<char>(division.addresses.size() & 0xFFu));
        for (const std::string& address : division.addresses) {
            AppendU32(out, static_cast<uint32_t>(address.size()));
            out.append(address);
            out.push_back('\0');
        }
    }
    return out;
}

// -- backup JSON -------------------------------------------------------------
// The backup is the same document tools/pk2/pk2_editor.py writes:
//   {"archive": ..., "entries": {"SV.T": "<base64>"|null, ...}}
// Only the three launcher entries are accepted on restore.

namespace {

std::string ToUtf8(const std::filesystem::path& path) {
    const std::string narrow = path.string();
    if (narrow.empty()) {
        return narrow;
    }
    const int wideLength = ::MultiByteToWideChar(CP_ACP, 0, narrow.data(),
                                                 static_cast<int>(narrow.size()), nullptr, 0);
    if (wideLength <= 0) {
        return narrow;
    }
    std::wstring wide(static_cast<size_t>(wideLength), L'\0');
    ::MultiByteToWideChar(CP_ACP, 0, narrow.data(), static_cast<int>(narrow.size()),
                          wide.data(), wideLength);
    const int utf8Length = ::WideCharToMultiByte(CP_UTF8, 0, wide.data(), wideLength,
                                                 nullptr, 0, nullptr, nullptr);
    if (utf8Length <= 0) {
        return narrow;
    }
    std::string utf8(static_cast<size_t>(utf8Length), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, wide.data(), wideLength, utf8.data(), utf8Length,
                          nullptr, nullptr);
    return utf8;
}

std::string JsonString(std::string_view text) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out = "\"";
    for (const char raw : text) {
        const auto ch = static_cast<unsigned char>(raw);
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (ch < 0x20) {
                    out += "\\u00";
                    out.push_back(kHex[ch >> 4]);
                    out.push_back(kHex[ch & 0x0F]);
                } else {
                    out.push_back(raw);
                }
                break;
        }
    }
    out.push_back('"');
    return out;
}

std::string Base64Encode(std::string_view bytes) {
    static constexpr char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((bytes.size() + 2u) / 3u) * 4u);
    for (size_t pos = 0; pos < bytes.size(); pos += 3) {
        const uint32_t b0 = static_cast<unsigned char>(bytes[pos]);
        const uint32_t b1 = pos + 1 < bytes.size() ? static_cast<unsigned char>(bytes[pos + 1]) : 0;
        const uint32_t b2 = pos + 2 < bytes.size() ? static_cast<unsigned char>(bytes[pos + 2]) : 0;
        const uint32_t group = (b0 << 16u) | (b1 << 8u) | b2;
        out.push_back(kAlphabet[(group >> 18u) & 0x3Fu]);
        out.push_back(kAlphabet[(group >> 12u) & 0x3Fu]);
        out.push_back(pos + 1 < bytes.size() ? kAlphabet[(group >> 6u) & 0x3Fu] : '=');
        out.push_back(pos + 2 < bytes.size() ? kAlphabet[group & 0x3Fu] : '=');
    }
    return out;
}

int Base64Value(char ch) {
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
    if (ch >= '0' && ch <= '9') return ch - '0' + 52;
    if (ch == '+') return 62;
    if (ch == '/') return 63;
    return -1;
}

bool Base64Decode(std::string_view text, std::string& out) {
    out.clear();
    if (text.empty()) {
        return true;
    }
    if (text.size() % 4u != 0) {
        return false;
    }
    for (size_t pos = 0; pos < text.size(); pos += 4) {
        const bool last = pos + 4 == text.size();
        const int c0 = Base64Value(text[pos]);
        const int c1 = Base64Value(text[pos + 1]);
        const int c2 = text[pos + 2] == '=' ? -2 : Base64Value(text[pos + 2]);
        const int c3 = text[pos + 3] == '=' ? -2 : Base64Value(text[pos + 3]);
        if (c0 < 0 || c1 < 0 || c2 == -1 || c3 == -1) {
            return false;
        }
        if ((c2 == -2 && c3 != -2) || !last && (c2 == -2 || c3 == -2)) {
            return false;
        }
        const uint32_t group = (static_cast<uint32_t>(c0) << 18u) |
                               (static_cast<uint32_t>(c1) << 12u) |
                               (static_cast<uint32_t>(c2 < 0 ? 0 : c2) << 6u) |
                               static_cast<uint32_t>(c3 < 0 ? 0 : c3);
        out.push_back(static_cast<char>((group >> 16u) & 0xFFu));
        if (c2 != -2) {
            out.push_back(static_cast<char>((group >> 8u) & 0xFFu));
        }
        if (c3 != -2) {
            out.push_back(static_cast<char>(group & 0xFFu));
        }
    }
    return true;
}

void AppendUtf8(std::string& out, uint32_t codePoint) {
    if (codePoint < 0x80u) {
        out.push_back(static_cast<char>(codePoint));
    } else if (codePoint < 0x800u) {
        out.push_back(static_cast<char>(0xC0u | (codePoint >> 6u)));
        out.push_back(static_cast<char>(0x80u | (codePoint & 0x3Fu)));
    } else if (codePoint < 0x10000u) {
        out.push_back(static_cast<char>(0xE0u | (codePoint >> 12u)));
        out.push_back(static_cast<char>(0x80u | ((codePoint >> 6u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (codePoint & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | (codePoint >> 18u)));
        out.push_back(static_cast<char>(0x80u | ((codePoint >> 12u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((codePoint >> 6u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (codePoint & 0x3Fu)));
    }
}

int EntryIndex(std::string_view name) {
    for (size_t index = 0; index < kEntryNames.size(); ++index) {
        if (name == kEntryNames[index]) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

class JsonCursor {
public:
    explicit JsonCursor(std::string_view text) : text_(text) {}

    bool ParseBackup(std::array<std::optional<std::string>, 3>& entries, std::string& error) {
        SkipWs();
        if (!Expect('{')) {
            return Finish(error);
        }
        for (;;) {
            SkipWs();
            if (Peek('}')) {
                ++cursor_;
                break;
            }
            std::string key;
            if (!ParseString(key)) return Finish(error);
            SkipWs();
            if (!Expect(':')) return Finish(error);
            if (key == "entries") {
                if (!ParseEntries(entries)) return Finish(error);
                sawEntries_ = true;
            } else if (!SkipValue()) {
                return Finish(error);
            }
            SkipWs();
            if (Peek(',')) {
                ++cursor_;
                continue;
            }
            if (!Expect('}')) return Finish(error);
            break;
        }
        SkipWs();
        if (cursor_ != text_.size()) {
            Fail("trailing data");
            return Finish(error);
        }
        if (!sawEntries_) {
            Fail("backup has no entries object");
            return Finish(error);
        }
        return true;
    }

private:
    bool ParseEntries(std::array<std::optional<std::string>, 3>& entries) {
        SkipWs();
        if (!Expect('{')) {
            return false;
        }
        for (;;) {
            SkipWs();
            if (Peek('}')) {
                ++cursor_;
                return true;
            }
            std::string name;
            if (!ParseString(name)) return false;
            SkipWs();
            if (!Expect(':')) return false;
            SkipWs();
            const int index = EntryIndex(name);
            if (index < 0) {
                return Fail("backup names an unknown entry: " + name);
            }
            if (Peek('n')) {
                if (!ParseLiteral("null")) return false;
                entries[static_cast<size_t>(index)].reset();
            } else {
                std::string encoded;
                std::string bytes;
                if (!ParseString(encoded)) return false;
                if (!Base64Decode(encoded, bytes)) {
                    return Fail("entry is not base64: " + name);
                }
                entries[static_cast<size_t>(index)] = std::move(bytes);
            }
            SkipWs();
            if (Peek(',')) {
                ++cursor_;
                continue;
            }
            if (!Expect('}')) return false;
            return true;
        }
    }

    bool SkipValue() {
        SkipWs();
        if (cursor_ >= text_.size()) {
            return Fail("unexpected end of input");
        }
        const char ch = text_[cursor_];
        if (ch == '"') {
            std::string ignored;
            return ParseString(ignored);
        }
        if (ch == '{') {
            ++cursor_;
            for (;;) {
                SkipWs();
                if (Peek('}')) {
                    ++cursor_;
                    return true;
                }
                std::string key;
                if (!ParseString(key)) return false;
                SkipWs();
                if (!Expect(':')) return false;
                if (!SkipValue()) return false;
                SkipWs();
                if (Peek(',')) {
                    ++cursor_;
                    continue;
                }
                if (!Expect('}')) return false;
                return true;
            }
        }
        if (ch == '[') {
            ++cursor_;
            for (;;) {
                SkipWs();
                if (Peek(']')) {
                    ++cursor_;
                    return true;
                }
                if (!SkipValue()) return false;
                SkipWs();
                if (Peek(',')) {
                    ++cursor_;
                    continue;
                }
                if (!Expect(']')) return false;
                return true;
            }
        }
        if (ch == 't') return ParseLiteral("true");
        if (ch == 'f') return ParseLiteral("false");
        if (ch == 'n') return ParseLiteral("null");
        return SkipNumber();
    }

    bool SkipNumber() {
        const size_t start = cursor_;
        if (Peek('-')) {
            ++cursor_;
        }
        while (cursor_ < text_.size() && text_[cursor_] >= '0' && text_[cursor_] <= '9') {
            ++cursor_;
        }
        if (cursor_ == start || (cursor_ == start + 1 && text_[start] == '-')) {
            cursor_ = start;
            return Fail("unexpected token");
        }
        return true;
    }

    bool ParseString(std::string& out) {
        if (!Expect('"')) {
            return false;
        }
        out.clear();
        while (cursor_ < text_.size()) {
            const char ch = text_[cursor_++];
            if (ch == '"') {
                return true;
            }
            if (ch != '\\') {
                if (static_cast<unsigned char>(ch) < 0x20) {
                    return Fail("control character in string");
                }
                out.push_back(ch);
                continue;
            }
            if (cursor_ >= text_.size()) {
                return Fail("unterminated escape");
            }
            const char escape = text_[cursor_++];
            switch (escape) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    uint32_t codePoint = 0;
                    if (!ParseHex4(codePoint)) return false;
                    if (codePoint >= 0xD800u && codePoint <= 0xDBFFu) {
                        if (!Expect('\\') || !Expect('u')) {
                            return Fail("unpaired surrogate");
                        }
                        uint32_t low = 0;
                        if (!ParseHex4(low) || low < 0xDC00u || low > 0xDFFFu) {
                            return Fail("unpaired surrogate");
                        }
                        codePoint = 0x10000u + ((codePoint - 0xD800u) << 10u) + (low - 0xDC00u);
                    } else if (codePoint >= 0xDC00u && codePoint <= 0xDFFFu) {
                        return Fail("unpaired surrogate");
                    }
                    AppendUtf8(out, codePoint);
                    break;
                }
                default:
                    return Fail("invalid escape");
            }
        }
        return Fail("unterminated string");
    }

    bool ParseHex4(uint32_t& value) {
        value = 0;
        for (int digit = 0; digit < 4; ++digit) {
            if (cursor_ >= text_.size()) {
                return Fail("truncated unicode escape");
            }
            const char ch = text_[cursor_++];
            value <<= 4u;
            if (ch >= '0' && ch <= '9') {
                value |= static_cast<uint32_t>(ch - '0');
            } else if (ch >= 'a' && ch <= 'f') {
                value |= static_cast<uint32_t>(ch - 'a' + 10);
            } else if (ch >= 'A' && ch <= 'F') {
                value |= static_cast<uint32_t>(ch - 'A' + 10);
            } else {
                return Fail("invalid unicode escape");
            }
        }
        return true;
    }

    bool ParseLiteral(std::string_view literal) {
        if (text_.substr(cursor_, literal.size()) != literal) {
            return Fail("unexpected token");
        }
        cursor_ += literal.size();
        return true;
    }

    void SkipWs() {
        while (cursor_ < text_.size()) {
            const char ch = text_[cursor_];
            if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') {
                break;
            }
            ++cursor_;
        }
    }

    bool Peek(char ch) const {
        return cursor_ < text_.size() && text_[cursor_] == ch;
    }

    bool Expect(char ch) {
        if (!Peek(ch)) {
            return Fail(std::string("expected '") + ch + "'");
        }
        ++cursor_;
        return true;
    }

    bool Fail(const std::string& message) {
        if (error_.empty()) {
            error_ = message + " at byte " + std::to_string(cursor_);
        }
        return false;
    }

    bool Finish(std::string& error) {
        error = error_.empty() ? "backup is not valid JSON" : error_;
        return false;
    }

    std::string_view text_;
    size_t cursor_{0};
    bool sawEntries_{false};
    std::string error_;
};

bool WriteBackup(const std::filesystem::path& archive, std::filesystem::path& target,
                 std::string& error) {
    LauncherEntries state;
    if (!LoadEntries(archive, state, error)) {
        return false;
    }
    std::string json = "{\n";
    json += "  \"archive\": " + JsonString(ToUtf8(archive)) + ",\n";
    json += "  \"entries\": {\n";
    for (size_t index = 0; index < kEntryNames.size(); ++index) {
        json += "    " + JsonString(kEntryNames[index]) + ": ";
        json += state.present[index]
                    ? JsonString(Base64Encode(state.raw[index]))
                    : std::string("null");
        json += index + 1 < kEntryNames.size() ? ",\n" : "\n";
    }
    json += "  }\n}";

    target = archive;
    target += kBackupSuffix;
    std::ofstream out(target, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "cannot write the backup: " + target.filename().string();
        return false;
    }
    out.write(json.data(), static_cast<std::streamsize>(json.size()));
    if (!out) {
        error = "cannot write the backup: " + target.filename().string();
        return false;
    }
    return true;
}

} // namespace

std::string JsonQuote(std::string_view text) {
    return JsonString(text);
}

bool LoadEntries(const std::filesystem::path& archive, LauncherEntries& out,
                 std::string& error) {
    out = {};
    Pk2Archive pk2;
    if (!pk2.Open(archive, error)) {
        return false;
    }
    for (size_t index = 0; index < kEntryNames.size(); ++index) {
        const ReadResult result = pk2.Read(kEntryNames[index], out.raw[index], error);
        if (result == ReadResult::Failed) {
            return false;
        }
        out.present[index] = result == ReadResult::Ok;
    }
    if (out.present[0]) {
        uint32_t version = 0;
        if (!DecodeSvt(out.raw[0], version, error)) {
            return false;
        }
        out.version = version;
    }
    if (out.present[1]) {
        uint16_t port = 0;
        if (!DecodePort(out.raw[1], port, error)) {
            return false;
        }
        out.port = port;
    }
    if (out.present[2]) {
        uint8_t contentId = 0;
        if (!DecodeDivisionInfo(out.raw[2], contentId, out.divisions, error)) {
            return false;
        }
        out.contentId = contentId;
    }
    return true;
}

bool SaveEntries(const std::filesystem::path& archive, uint32_t version, uint16_t port,
                 uint8_t contentId, const std::vector<Division>& divisions,
                 std::string& error) {
    if (port == 0) {
        error = "port must be between 1 and 65535";
        return false;
    }
    if (divisions.size() > 255) {
        error = "at most 255 divisions fit in the archive";
        return false;
    }
    for (const Division& division : divisions) {
        if (division.addresses.empty()) {
            error = "division " + division.name + " has no address";
            return false;
        }
        if (division.addresses.size() > 255) {
            error = "division " + division.name + " has more than 255 addresses";
            return false;
        }
    }
    std::filesystem::path backup;
    if (!WriteBackup(archive, backup, error)) {
        return false;
    }

    const std::array<std::string, 3> payload = {
        EncodeSvt(version),
        EncodePort(port),
        EncodeDivisionInfo(contentId, divisions),
    };
    {
        Pk2Archive pk2;
        if (!pk2.Open(archive, error)) {
            return false;
        }
        if (!pk2.Reopen(true, error)) {
            return false;
        }
        for (size_t index = 0; index < kEntryNames.size(); ++index) {
            if (!pk2.Write(kEntryNames[index], payload[index], error)) {
                return false;
            }
        }
    }

    // Read back through a fresh handle: the file the client will open.
    LauncherEntries check;
    if (!LoadEntries(archive, check, error)) {
        return false;
    }
    if (!check.version || *check.version != version || !check.port || *check.port != port) {
        error = "the archive did not keep the values that were written";
        return false;
    }
    if (!check.contentId || *check.contentId != contentId || check.divisions != divisions) {
        error = "the division list did not survive the write";
        return false;
    }
    return true;
}

bool RestoreEntries(const std::filesystem::path& archive, std::string& error) {
    std::filesystem::path source = archive;
    source += kBackupSuffix;
    if (!std::filesystem::is_regular_file(source)) {
        error = "no backup beside the archive: " + source.filename().string();
        return false;
    }
    std::ifstream in(source, std::ios::binary);
    if (!in) {
        error = "cannot read the backup: " + source.filename().string();
        return false;
    }
    const std::string text((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    std::array<std::optional<std::string>, 3> entries;
    JsonCursor cursor(text);
    if (!cursor.ParseBackup(entries, error)) {
        return false;
    }

    Pk2Archive pk2;
    if (!pk2.Open(archive, error)) {
        return false;
    }
    if (!pk2.Reopen(true, error)) {
        return false;
    }
    for (size_t index = 0; index < kEntryNames.size(); ++index) {
        if (entries[index] && !pk2.Write(kEntryNames[index], *entries[index], error)) {
            return false;
        }
    }
    return true;
}

} // namespace pk2tool
