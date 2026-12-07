#pragma once

#include <string>

namespace launcher {

enum class ELaunchFrameMode {
    Article,
    YouTube,
    Picture,
};

struct SLaunchFrameConfig {
    ELaunchFrameMode mode{ELaunchFrameMode::Article};
    std::string youtubeUrl;
    std::string youtubeEmbedUrl;
    std::string pictureUrl;
    std::string pictureFile;
};

bool ParseLaunchFrameBool(const std::string& value, bool& result);
std::string YouTubeEmbedUrl(const std::string& url);
std::string ResolveLaunchFramePicturePath(const std::string& configuredPath);
SLaunchFrameConfig ParseLaunchFrameConfig(const std::string& text);

} // namespace launcher