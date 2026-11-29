#include "GFXFileManager/JMDataSafe/CStringProcess.hpp"

#include <algorithm>
#include <cctype>

std::string CStringProcess::NormalizePath(std::string_view path) {
    std::string out;
    out.reserve(path.size());
    bool lastWasSlash = false;
    for (char c : path) {
        if (c == '/') c = '\\';
        if (c == '\\') {
            if (!lastWasSlash) {
                out.push_back(c);
                lastWasSlash = true;
            }
        } else {
            out.push_back(c);
            lastWasSlash = false;
        }
    }
    while (!out.empty() && out.back() == '\\') {
        out.pop_back();
    }
    return out;
}

std::vector<std::string> CStringProcess::SplitPath(std::string_view path) {
    std::vector<std::string> parts;
    std::string cur;
    for (char c : path) {
        if (c == '\\' || c == '/') {
            if (!cur.empty()) {
                if (cur != ".") {
                    parts.push_back(std::move(cur));
                }
                cur.clear();
            }
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty() && cur != ".") {
        parts.push_back(std::move(cur));
    }
    return parts;
}

bool CStringProcess::EqualsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

bool CStringProcess::WildcardMatch(std::string_view pattern, std::string_view text) noexcept {
    size_t p = 0;
    size_t t = 0;
    size_t starIdx = std::string_view::npos;
    size_t matchIdx = 0;

    while (t < text.size()) {
        if (p < pattern.size() &&
            (pattern[p] == '?' ||
             std::tolower(static_cast<unsigned char>(pattern[p])) ==
                 std::tolower(static_cast<unsigned char>(text[t])))) {
            ++p;
            ++t;
        } else if (p < pattern.size() && pattern[p] == '*') {
            starIdx = p++;
            matchIdx = t;
        } else if (starIdx != std::string_view::npos) {
            p = starIdx + 1;
            t = ++matchIdx;
        } else {
            return false;
        }
    }

    while (p < pattern.size() && pattern[p] == '*') {
        ++p;
    }
    return p == pattern.size();
}

std::string CStringProcess::Trim(std::string_view text) {
    size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) {
        ++start;
    }
    size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return std::string(text.substr(start, end - start));
}
