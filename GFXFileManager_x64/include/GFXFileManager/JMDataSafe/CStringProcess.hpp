#pragma once

#include <string>
#include <string_view>
#include <vector>

class CStringProcess {
public:
    CStringProcess() = default;
    virtual ~CStringProcess() = default;

    static std::string NormalizePath(std::string_view path);
    static std::vector<std::string> SplitPath(std::string_view path);
    static bool EqualsIgnoreCase(std::string_view a, std::string_view b) noexcept;
    static bool WildcardMatch(std::string_view pattern, std::string_view text) noexcept;
    static std::string Trim(std::string_view text);
};
