#include "LaunchFrame.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <string_view>

namespace launcher {
namespace {

std::string_view Trim(std::string_view value) {
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front())) != 0) {
        value.remove_prefix(1);
    }
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back())) != 0) {
        value.remove_suffix(1);
    }
    return value;
}

std::string LowerAscii(std::string_view value) {
    std::string lowered;
    lowered.reserve(value.size());
    for (const char ch : value) {
        const auto byte = static_cast<unsigned char>(ch);
        lowered.push_back(byte >= 'A' && byte <= 'Z' ? static_cast<char>(byte + ('a' - 'A')) : ch);
    }
    return lowered;
}

bool StartsWithInsensitive(std::string_view value, std::string_view prefix) {
    if (value.size() < prefix.size()) {
        return false;
    }
    for (size_t i = 0; i < prefix.size(); ++i) {
        const auto left = static_cast<unsigned char>(value[i]);
        const auto right = static_cast<unsigned char>(prefix[i]);
        const auto lowerLeft = left >= 'A' && left <= 'Z' ? left + ('a' - 'A') : left;
        const auto lowerRight = right >= 'A' && right <= 'Z' ? right + ('a' - 'A') : right;
        if (lowerLeft != lowerRight) {
            return false;
        }
    }
    return true;
}

bool HasUrlUnsafeBytes(std::string_view value) {
    return std::any_of(value.begin(), value.end(), [](char ch) {
        const auto byte = static_cast<unsigned char>(ch);
        return byte <= 0x20 || byte == 0x7F;
    });
}

bool IsHttpUrl(const std::string& url) {
    const std::string_view value = Trim(url);
    if (HasUrlUnsafeBytes(value)) {
        return false;
    }
    const size_t scheme = StartsWithInsensitive(value, "https://") ? 8
                          : StartsWithInsensitive(value, "http://") ? 7
                                                                     : 0;
    if (scheme == 0 || value.size() == scheme) {
        return false;
    }
    const size_t authorityEnd = value.find_first_of("/?#", scheme);
    const std::string_view authority = value.substr(
        scheme, authorityEnd == std::string_view::npos ? authorityEnd : authorityEnd - scheme);
    return !authority.empty() && authority.find('@') == std::string_view::npos;
}

bool IsYouTubeHost(const std::string& host) {
    return host == "youtube.com" || host == "www.youtube.com" || host == "m.youtube.com" ||
           host == "youtu.be" || host == "www.youtu.be" ||
           host == "youtube-nocookie.com" || host == "www.youtube-nocookie.com";
}

bool ValidVideoId(std::string_view id) {
    if (id.size() < 6 || id.size() > 20) {
        return false;
    }
    return std::all_of(id.begin(), id.end(), [](char ch) {
        const auto byte = static_cast<unsigned char>(ch);
        return (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
               (byte >= '0' && byte <= '9') || ch == '_' || ch == '-';
    });
}

std::string VideoIdFromQuery(std::string_view query) {
    while (!query.empty()) {
        const size_t amp = query.find('&');
        const std::string_view pair = query.substr(0, amp);
        const size_t equals = pair.find('=');
        if (pair.substr(0, equals) == "v") {
            return std::string(pair.substr(equals == std::string_view::npos ? pair.size()
                                                                          : equals + 1));
        }
        if (amp == std::string_view::npos) {
            break;
        }
        query.remove_prefix(amp + 1);
    }
    return {};
}

} // namespace

bool ParseLaunchFrameBool(const std::string& value, bool& result) {
    const std::string normalized = LowerAscii(Trim(value));
    if (normalized == "true" || normalized == "1" || normalized == "yes" || normalized == "on") {
        result = true;
        return true;
    }
    if (normalized == "false" || normalized == "0" || normalized == "no" || normalized == "off") {
        result = false;
        return true;
    }
    return false;
}

std::string YouTubeEmbedUrl(const std::string& url) {
    const std::string_view value = Trim(url);
    if (HasUrlUnsafeBytes(value)) {
        return {};
    }
    const size_t scheme = StartsWithInsensitive(value, "https://") ? 8
                          : StartsWithInsensitive(value, "http://") ? 7
                                                                     : 0;
    if (scheme == 0 || value.size() == scheme) {
        return {};
    }

    const size_t authorityEnd = value.find_first_of("/?#", scheme);
    const std::string_view authority = value.substr(
        scheme, authorityEnd == std::string_view::npos ? authorityEnd : authorityEnd - scheme);
    if (authority.empty() || authority.find('@') != std::string_view::npos) {
        return {};
    }

    std::string host = LowerAscii(authority);
    const size_t colon = host.find(':');
    if (colon != std::string::npos) {
        const std::string_view port(host.data() + colon + 1, host.size() - colon - 1);
        if (port.empty() || !std::all_of(port.begin(), port.end(), [](char ch) {
                return ch >= '0' && ch <= '9';
            })) {
            return {};
        }
        host.resize(colon);
    }
    if (!IsYouTubeHost(host)) {
        return {};
    }

    std::string_view pathAndQuery = authorityEnd == std::string_view::npos
                                        ? std::string_view()
                                        : value.substr(authorityEnd);
    const size_t fragment = pathAndQuery.find('#');
    if (fragment != std::string_view::npos) {
        pathAndQuery = pathAndQuery.substr(0, fragment);
    }

    std::string id;
    if (host == "youtu.be" || host == "www.youtu.be") {
        const size_t start = pathAndQuery.starts_with('/') ? 1u : 0u;
        const size_t pathEnd = pathAndQuery.find_first_of("/?", start);
        id = std::string(pathAndQuery.substr(start, pathEnd == std::string_view::npos
                                                        ? pathEnd
                                                        : pathEnd - start));
    } else {
        const size_t queryAt = pathAndQuery.find('?');
        const std::string_view path = pathAndQuery.substr(0, queryAt);
        const std::string_view query = queryAt == std::string_view::npos
                                           ? std::string_view()
                                           : pathAndQuery.substr(queryAt + 1);
        if (path == "/watch") {
            id = VideoIdFromQuery(query);
        } else {
            for (const std::string_view prefix : {"/embed/", "/shorts/", "/live/"}) {
                if (!path.starts_with(prefix)) {
                    continue;
                }
                const size_t slash = path.find('/', prefix.size());
                id = std::string(path.substr(prefix.size(), slash == std::string_view::npos
                                                                ? slash
                                                                : slash - prefix.size()));
                break;
            }
        }
    }
    if (!ValidVideoId(id)) {
        return {};
    }
    return "https://www.youtube.com/embed/" + id;
}

std::string ResolveLaunchFramePicturePath(const std::string& configuredPath) {
    const std::string_view value = Trim(configuredPath);
    if (value.empty()) {
        return {};
    }
    try {
        const std::filesystem::path configured{std::string(value)};
        if (configured.is_absolute()) {
            return configured.lexically_normal().make_preferred().string();
        }
        if (configured.has_root_name() || configured.has_root_directory()) {
            return {};
        }
        const std::filesystem::path normalized = configured.lexically_normal();
        if (normalized.empty() || normalized == "." ||
            normalized.native().find(L':') != std::filesystem::path::string_type::npos) {
            return {};
        }
        for (const auto& part : normalized) {
            if (part == "..") {
                return {};
            }
        }
        return (std::filesystem::path("resinfo") / normalized).make_preferred().string();
    } catch (const std::filesystem::filesystem_error&) {
        return {};
    }
}

SLaunchFrameConfig ParseLaunchFrameConfig(const std::string& text) {
    std::map<std::string, std::string> values;
    size_t position = text.starts_with("\xEF\xBB\xBF") ? 3u : 0u;
    while (position <= text.size()) {
        const size_t newline = text.find('\n', position);
        const std::string_view line = Trim(std::string_view(text).substr(
            position, newline == std::string::npos ? std::string::npos : newline - position));
        position = newline == std::string::npos ? text.size() + 1 : newline + 1;
        if (line.empty() || line.front() == '#' || line.front() == ';') {
            continue;
        }
        const size_t equals = line.find('=');
        if (equals == std::string_view::npos) {
            continue;
        }
        const std::string key = LowerAscii(Trim(line.substr(0, equals)));
        const std::string value(Trim(line.substr(equals + 1)));
        if (key == "youtube" || key == "picture") {
            bool enabled = false;
            if (!ParseLaunchFrameBool(value, enabled)) {
                return {};
            }
            values[key] = enabled ? "true" : "false";
        } else if (key == "youtube_url" || key == "picture_url" || key == "picture_file") {
            values[key] = value;
        }
    }

    const bool youtube = values["youtube"] == "true";
    const bool picture = values["picture"] == "true";
    if (youtube == picture) {
        return {};
    }

    SLaunchFrameConfig config;
    if (youtube) {
        const auto url = values.find("youtube_url");
        const std::string embed = url == values.end() ? std::string() : YouTubeEmbedUrl(url->second);
        if (embed.empty()) {
            return {};
        }
        config.mode = ELaunchFrameMode::YouTube;
        config.youtubeUrl = url->second;
        config.youtubeEmbedUrl = embed;
        return config;
    }

    const auto url = values.find("picture_url");
    const auto file = values.find("picture_file");
    const std::string resolved = file == values.end()
                                     ? std::string()
                                     : ResolveLaunchFramePicturePath(file->second);
    if (url == values.end() || !IsHttpUrl(url->second) || resolved.empty()) {
        return {};
    }
    config.mode = ELaunchFrameMode::Picture;
    config.pictureUrl = url->second;
    config.pictureFile = resolved;
    return config;
}

} // namespace launcher