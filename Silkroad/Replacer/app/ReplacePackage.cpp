#include "ReplacePackage.h"

#include "ReplacerTexts.h"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace replacer {
namespace {

bool ReadU32(const std::vector<std::uint8_t>& bytes, std::size_t& pos, std::uint32_t& value) {
    if (bytes.size() - pos < sizeof(value)) {
        return false;
    }
    std::memcpy(&value, bytes.data() + pos, sizeof(value));
    pos += sizeof(value);
    return true;
}

// sub_403910: u32 length, then length+1 bytes including the terminator. A zero
// length leaves the destination untouched.
bool ReadString(const std::vector<std::uint8_t>& bytes, std::size_t& pos, std::string& value,
                std::string& error) {
    std::uint32_t length = 0;
    if (!ReadU32(bytes, pos, length)) {
        error = "truncated string length";
        return false;
    }
    if (length == 0) {
        return true;
    }
    const std::size_t needed = static_cast<std::size_t>(length) + 1u;
    if (needed > bytes.size() - pos) {
        error = "truncated string payload";
        return false;
    }
    const char* text = reinterpret_cast<const char*>(bytes.data() + pos);
    std::size_t chars = 0;
    while (chars < length && text[chars] != '\0') {
        ++chars;
    }
    value.assign(text, chars);
    pos += needed;
    return true;
}

bool EqualsNoCase(const std::string& a, const char* b) {
    const std::size_t length = std::strlen(b);
    if (a.size() != length) {
        return false;
    }
    for (std::size_t i = 0; i < length; ++i) {
        auto fold = [](unsigned char c) -> unsigned char {
            return (c >= 'A' && c <= 'Z') ? static_cast<unsigned char>(c + ('a' - 'A')) : c;
        };
        if (fold(static_cast<unsigned char>(a[i])) != fold(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

} // namespace

EPackageResult LoadReplacePackage(const std::string& path, SReplacePackage& package,
                                  std::string& error) {
    package.records.clear();
    error.clear();

    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return EPackageResult::Missing;
    }
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(input),
                                          std::istreambuf_iterator<char>()};
    // The native reader loads [1] and then the loop-entry marker into the same
    // byte; a marker of 3 means the package has no records.
    if (bytes.size() < 2) {
        error = "Replace.pk is shorter than its two-byte preamble";
        return EPackageResult::Malformed;
    }
    if (bytes[1] == 3) {
        return EPackageResult::Loaded;
    }

    std::size_t pos = 2;
    std::string currentPath;
    std::string currentFile;
    bool ended = false;
    while (pos < bytes.size()) {
        if (!ReadString(bytes, pos, currentPath, error) ||
            !ReadString(bytes, pos, currentFile, error)) {
            return EPackageResult::Malformed;
        }
        if (pos >= bytes.size()) {
            error = "Replace.pk ends before a record marker";
            return EPackageResult::Malformed;
        }
        // sub_401AF0 + the loop in sub_404680: the marker is read before the
        // record is staged, so the record terminated by [3] is applied too.
        // Breaking on the marker first would drop the last file of every patch.
        const std::uint8_t marker = bytes[pos++];
        if (!EqualsNoCase(currentFile, texts::kReplacerExe)) {
            package.records.push_back(SReplaceRecord{currentPath, currentFile});
        }
        if (marker == 3) {
            ended = true;
            break;
        }
    }
    if (!ended) {
        error = "Replace.pk has no end marker";
        return EPackageResult::Malformed;
    }

    return EPackageResult::Loaded;
}

} // namespace replacer
