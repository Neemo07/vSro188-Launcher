// Native File: Silkroad/Launcher/app/Managers.cpp
// Anchors:
//   0x00401090 CAutoFileManager slot 0
//   0x00446C80 CBlowFish slot 0
//   0x0044B150 CTextStringManager slot 0
//   0x00432E60 / 0x004332A0 singleton lock helpers
//   0x004326E0 config\agreement.txt loader
//   0x00439170 DIVISIONINFO.TXT parser

#include "Managers.h"

#include "BlowFish.h"
#include "GFXFileManager/IFileManager.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

#include <vector>

namespace launcher {

namespace {
// byte_4BAF66 is a single launcher-wide value; 0xFF means "not drawn yet".
uint8_t g_backgroundVariant = 0xFF;
} // namespace

std::string ConvertAnsi(const std::string& input) {
    std::string result;
    result.reserve(input.size());
    for (char ch : input) {
        const auto value = static_cast<unsigned char>(ch);
        if (value >= 0x80) {
            wchar_t wide[2]{};
            int written = MultiByteToWideChar(CP_ACP, 0, &ch, 1, wide, 1);
            char ansi[8]{};
            if (written > 0) {
                written = WideCharToMultiByte(CP_UTF8, 0, wide, written, ansi, sizeof(ansi), nullptr, nullptr);
            }
            if (written > 0) {
                result.append(ansi, static_cast<size_t>(written));
                continue;
            }
        }
        result.push_back(ch);
    }
    return result;
}

std::string StripLineEndings(const std::string& input) {
    size_t end = input.size();
    while (end > 0 && (input[end - 1] == '\r' || input[end - 1] == '\n')) {
        --end;
    }
    return input.substr(0, end);
}

std::vector<std::string> SplitLines(const std::string& text) {
    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos < text.size()) {
        const size_t next = text.find('\n', pos);
        const size_t end = (next == std::string::npos) ? text.size() : next;
        lines.push_back(StripLineEndings(text.substr(pos, end - pos)));
        if (next == std::string::npos) {
            break;
        }
        pos = next + 1;
    }
    return lines;
}

uint8_t BackgroundVariant() {
    if (g_backgroundVariant == 0xFF) {
        g_backgroundVariant = static_cast<uint8_t>(std::rand() % 3);
    }
    return g_backgroundVariant;
}

void SetBackgroundVariant(uint8_t variant) {
    if (variant < 3) {
        g_backgroundVariant = variant;
    }
}

const char* DivisionApplicationName(uint8_t type) {
    if (type == 1) {
        return "Silkroad_TestIn";
    }
    if (type == 6) {
        return "Silkroad_TestExt";
    }
    return "Silkroad";
}

} // namespace launcher

uint8_t launcher::ReadSavedDivision(const std::string& application) {
    const std::string subkey = "SOFTWARE\\Joymax\\" + application;
    HKEY key = nullptr;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, subkey.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return kNoDivision;
    }
    DWORD type = REG_DWORD;
    DWORD size = sizeof(DWORD);
    DWORD value = 0;
    const LSTATUS status =
        RegQueryValueExA(key, "Division", nullptr, &type, reinterpret_cast<BYTE*>(&value), &size);
    RegCloseKey(key);
    if (status != ERROR_SUCCESS) {
        return kNoDivision;
    }
    return static_cast<uint8_t>(value);
}

bool launcher::WriteSavedDivision(const std::string& application, uint8_t index) {
    const std::string subkey = "SOFTWARE\\Joymax\\" + application;
    HKEY key = nullptr;
    if (RegCreateKeyExA(HKEY_LOCAL_MACHINE, subkey.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr,
                        &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const DWORD value = index;
    const LSTATUS status = RegSetValueExA(key, "Division", 0, REG_DWORD,
                                          reinterpret_cast<const BYTE*>(&value), sizeof(value));
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

bool CAutoFileManager::LoadText(const std::string& path, std::string& out) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return false;
    }
    out.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    return true;
}

bool CAutoFileManager::SaveText(const std::string& path, const std::string& text) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file.is_open()) {
        return false;
    }
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    return file.good();
}

void CMemBufManager::Reset() {
    m_buffer.clear();
}

void CMemBufManager::Append(const void* data, size_t bytes) {
    if (!data || bytes == 0) {
        return;
    }
    const auto* bytesPtr = static_cast<const std::byte*>(data);
    m_buffer.insert(m_buffer.end(), bytesPtr, bytesPtr + bytes);
}

void CTextStringManager::Add(std::string key, std::string text) {
    m_strings[std::move(key)] = std::move(text);
}

std::optional<std::string> CTextStringManager::Find(const std::string& key) const {
    const auto it = m_strings.find(key);
    if (it == m_strings.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::string CTextStringManager::Resolve(const std::string& key) const {
    const auto value = Find(key);
    return value ? *value : key;
}

void CTextStringManager::Clear() {
    m_strings.clear();
}

CTextStringManager& LauncherTextStrings() {
    static CTextStringManager strings;
    return strings;
}

bool LoadLauncherTextStrings(IFileManager* files) {
    if (!files) {
        return false;
    }
    constexpr const char* path = "server_dep\\Silkroad\\TextData\\textuisystem.txt";
    const int32_t handle = files->Open(path, 0x80000000, 0);
    if (handle < 0) {
        return false;
    }
    const uint32_t size = files->GetFileSize(handle, nullptr);
    std::string bytes(size, '\0');
    uint32_t read = 0;
    files->Read(handle, bytes.data(), size, &read);
    files->Close(handle);
    bytes.resize(read);
    if (bytes.size() < 2) {
        return false;
    }
    const bool wide = bytes[0] == static_cast<char>(0xFF) && bytes[1] == static_cast<char>(0xFE);
    std::wstring wideText;
    std::string text;
    if (wide) {
        wideText.resize((bytes.size() - 2) / sizeof(wchar_t));
        std::memcpy(wideText.data(), bytes.data() + 2, wideText.size() * sizeof(wchar_t));
        const int length = WideCharToMultiByte(CP_UTF8, 0, wideText.data(), static_cast<int>(wideText.size()),
                                               nullptr, 0, nullptr, nullptr);
        if (length <= 0) {
            return false;
        }
        text.resize(static_cast<size_t>(length));
        WideCharToMultiByte(CP_UTF8, 0, wideText.data(), static_cast<int>(wideText.size()),
                            text.data(), length, nullptr, nullptr);
    } else {
        text = launcher::ConvertAnsi(bytes);
    }
    auto& strings = LauncherTextStrings();
    strings.Clear();
    for (const auto& line : launcher::SplitLines(text)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const size_t first = line.find('\t');
        if (first == std::string::npos) {
            continue;
        }
        const size_t second = line.find('\t', first + 1);
        if (second == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(first + 1, second - first - 1);
        if (key.empty()) {
            continue;
        }
        std::string value = launcher::StripLineEndings(line.substr(second + 1));
        value.erase(value.begin(), std::find_if(value.begin(), value.end(), [](unsigned char ch) { return ch != '\t'; }));
        strings.Add(key, std::move(value));
    }
    return true;
}

void CArticleManager::Clear() {
    m_articles.clear();
}

void CArticleManager::Add(SArticle article) {
    m_articles.push_back(std::move(article));
}

CDivisionManager& CDivisionManager::Instance() {
    static CDivisionManager instance;
    return instance;
}

void CDivisionManager::Clear() {
    m_entries.clear();
}

bool CDivisionManager::Load(IFileManager* files, const std::string& path) {
    if (!files) {
        return false;
    }
    const int32_t handle = files->Open(path.c_str(), 0x80000000, 0);
    if (handle < 0) {
        return false;
    }
    const uint32_t size = files->GetFileSize(handle, nullptr);
    std::string data(size, '\0');
    uint32_t read = 0;
    files->Read(handle, data.data(), size, &read);
    files->Close(handle);
    data.resize(read);

    // sub_439170 format: byte type, byte count, then per division a
    // length-prefixed name, a channel byte and one length-prefixed address per
    // channel. sub_435FF0 stores each string as u32 length + (length + 1) bytes.
    size_t pos = 0;
    auto read_byte = [&data, &pos](uint8_t& value) {
        if (pos >= data.size()) {
            return false;
        }
        value = static_cast<uint8_t>(data[pos++]);
        return true;
    };
    auto read_string = [&data, &pos](std::string& value) {
        if (pos + sizeof(uint32_t) > data.size()) {
            return false;
        }
        uint32_t length = 0;
        std::memcpy(&length, data.data() + pos, sizeof(length));
        pos += sizeof(length);
        if (pos + length + 1 > data.size()) {
            return false;
        }
        value.assign(data.data() + pos, length);
        pos += length + 1; // skip the trailing NUL
        return true;
    };

    uint8_t type = 0;
    uint8_t count = 0;
    m_entries.clear();
    if (!read_byte(type) || !read_byte(count)) {
        return false;
    }
    m_type = type;
    const bool test = type == 1 || type == 6;
    for (uint8_t i = 0; i < count; ++i) {
        std::string key;
        uint8_t channels = 0;
        if (!read_string(key) || !read_byte(channels)) {
            m_entries.clear();
            return false;
        }
        SDivisionEntry entry;
        const auto caption = LauncherTextStrings().Find(key);
        entry.name = caption && !caption->empty() ? *caption : "Unknown";
        for (uint8_t channel = 0; channel < channels; ++channel) {
            std::string address;
            if (!read_string(address)) {
                m_entries.clear();
                return false;
            }
            if (channel == 0) {
                entry.innerIp = std::move(address);
            } else if (channel == 1) {
                entry.outerIp = std::move(address);
            }
        }
        entry.test = test;
        m_entries.push_back(std::move(entry));
    }
    return true;
}

CToolBarManager& CToolBarManager::Instance() {
    static CToolBarManager instance;
    return instance;
}

void CToolBarManager::Clear() {
    m_buttons.clear();
}

void CToolBarManager::Add(SToolBarButtonSpec spec) {
    m_buttons.push_back(std::move(spec));
}

bool CDownloadMgr::Start(IFileManager*, const std::string&, const std::string&) {
    m_done = true;
    m_received = 0;
    return true;
}

namespace launcher {

std::list<DivisionEntry> BuildGatewayCandidates(const SDivisionEntry& entry) {
    std::list<DivisionEntry> divisions;
    const std::string* channels[2] = {&entry.innerIp, &entry.outerIp};
    for (uint8_t channel = 0; channel < 2; ++channel) {
        if (channels[channel]->empty()) {
            continue;
        }
        DivisionEntry division;
        division.name = entry.name;
        division.locale = channel;
        division.gatewayIps.push_back(*channels[channel]);
        divisions.push_back(std::move(division));
    }
    return divisions;
}

} // namespace launcher

void CDownloadMgr::Cancel() {
    m_done = true;
}

namespace {

bool ReadWholeFile(IFileManager* files, const char* path, std::vector<uint8_t>& out) {
    const int32_t handle = files->Open(path, 0x80000000, 0);
    if (handle < 0) {
        return false;
    }
    const uint32_t size = files->GetFileSize(handle, nullptr);
    out.resize(size);
    uint32_t read = 0;
    files->Read(handle, out.data(), size, &read);
    files->Close(handle);
    out.resize(read);
    return true;
}

} // namespace

bool launcher::DecodeClientVersion(const void* svtBytes, size_t bytes, uint32_t& version) {
    constexpr size_t kHeaderBytes = sizeof(uint32_t);
    constexpr size_t kBlockBytes = 8;
    if (!svtBytes || bytes < kHeaderBytes + kBlockBytes) {
        return false;
    }
    const auto* raw = static_cast<const uint8_t*>(svtBytes);
    uint32_t length = 0;
    std::memcpy(&length, raw, sizeof(length));
    if (length == 0 || length > bytes - kHeaderBytes) {
        return false;
    }
    const size_t blocks = ((static_cast<size_t>(length) + kBlockBytes - 1u) / kBlockBytes) * kBlockBytes;
    if (blocks > bytes - kHeaderBytes) {
        return false;
    }
    std::vector<uint8_t> plain(blocks + 1u, 0);
    CBlowFish cipher;
    cipher.Initialize(reinterpret_cast<const uint8_t*>("SILKROAD"), 8);
    cipher.Decode(raw + kHeaderBytes, plain.data(), length);
    version = static_cast<uint32_t>(std::strtoul(reinterpret_cast<const char*>(plain.data()), nullptr, 10));
    return true;
}

bool launcher::LoadClientVersionInfo(IFileManager* files, SClientVersionInfo& out,
                                     EClientVersionError& error) {
    error = EClientVersionError::None;
    if (!files) {
        error = EClientVersionError::VersionFile;
        return false;
    }
    std::vector<uint8_t> svt;
    if (!ReadWholeFile(files, "SV.T", svt) ||
        !DecodeClientVersion(svt.data(), svt.size(), out.version)) {
        error = EClientVersionError::VersionFile;
        return false;
    }
    std::vector<uint8_t> port;
    if (!ReadWholeFile(files, "GATEPORT.TXT", port)) {
        error = EClientVersionError::PortFile;
        return false;
    }
    std::string text(port.begin(), port.end());
    text.resize(std::strlen(text.c_str()));
    if (text.empty()) {
        error = EClientVersionError::PortInvalid;
        return false;
    }
    out.gatePort = static_cast<uint16_t>(std::strtoul(text.c_str(), nullptr, 10));
    return true;
}

// sub_44BEE0: "%d.%d %s" from the article month/day and title.
std::string launcher::FormatArticleCaption(uint16_t month, uint16_t day, const std::string& title) {
    char buffer[1024]{};
    std::snprintf(buffer, sizeof(buffer), "%u.%u %s", static_cast<unsigned>(month),
                  static_cast<unsigned>(day), title.c_str());
    return buffer;
}
