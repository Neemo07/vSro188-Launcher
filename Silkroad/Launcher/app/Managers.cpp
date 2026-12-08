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
// LauncherConfig.cpp:11-13 in the reference: service identity read from type.txt.
int         g_language = 0;
std::string g_serviceName = "Silkroad";
// True once GameType matched a table entry, so ApplicationName can tell a
// configured service from the built-in default.
bool        g_serviceNamed = false;
// LauncherConfig.cpp:11 g_nServiceType: the Country line, starting at the
// reference's zero (Korea) until the table matches.
ELauncherService g_serviceType = ELauncherService::Korea;
bool        g_serviceTypeNamed = false;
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
    // BSClientDlg.cpp:1180 GetJoymaxRegistryKey in the reference keys the Joymax
    // registry path on g_strServiceName, which type.txt's GameType sets. A
    // launcher without that file keeps deriving the name from the division-info
    // type byte, so saved selections made before type.txt existed still resolve.
    if (g_serviceNamed) {
        return g_serviceName.c_str();
    }
    return ClientContentName(type);
}

// BSClientDlg.cpp:409-419 in the reference: the division-info content byte
// selects the client directory under server_dep. Only the type byte is read here
// — type.txt has no say in it.
const char* ClientContentName(uint8_t type) {
    if (type == 1) {
        return "Silkroad_TestIn";
    }
    if (type == 6) {
        return "Silkroad_TestExt";
    }
    return "Silkroad";
}

// BSClientDlg.cpp:409 LoadDivisionInfo in the reference names the divisions from
// the client's own text table, so the table has to be loaded before the entries
// are parsed. The type byte is the first byte of divisioninfo.txt.
bool PeekDivisionContentType(IFileManager* files, uint8_t& type) {
    if (!files) {
        return false;
    }
    const int32_t handle = files->Open("divisioninfo.txt", 0x80000000, 0);
    if (handle < 0) {
        return false;
    }
    uint8_t value = 0;
    uint32_t read = 0;
    const bool ok = files->Read(handle, &value, sizeof(value), &read) && read == sizeof(value);
    files->Close(handle);
    if (!ok) {
        return false;
    }
    type = value;
    return true;
}

// TextStringManager.cpp:38 in the reference: the text of a language lives in
// this column of textuisystem.txt (0 = the key's own field).
int LanguageColumn(int language) {
    switch (language) {
        case 0:  return 1;
        case 1:  return 4;
        case 2:  return 5;
        case 3:  return 6;
        case 4:  return 7;
        case 5:  return 8;
        default: return 0;
    }
}

int LanguageIndex() {
    return g_language;
}

// LauncherConfig.cpp:89 in the reference. type.txt is a list of
// `Key = "Value"` lines; the keys compare case-insensitively and the table
// values case-sensitively with the last match winning. The three keys the
// reference reads are Language, GameType and Country.
bool LoadServiceType(IFileManager* files) {
    if (!files) {
        return false;
    }
    const int32_t handle = files->Open("type.txt", 0x80000000, 0);
    if (handle < 0) {
        return false;
    }
    const uint32_t size = files->GetFileSize(handle, nullptr);
    std::string text(size, '\0');
    uint32_t read = 0;
    files->Read(handle, text.data(), size, &read);
    files->Close(handle);
    text.resize(read);

    struct SNameValue {
        const char* name;
        int         value;
    };
    static constexpr SNameValue kLanguages[] = {
        {"Korean", 0}, {"Chinese", 1}, {"Taiwan", 2},
        {"Japan", 3}, {"English", 4}, {"Vietnam", 5},
    };
    static constexpr const char* kServiceNames[] = {
        "Silkroad", "Silkroad_TestIn", "Silkroad_TestExt",
    };
    static constexpr SNameValue kCountries[] = {
        {"Korea",   static_cast<int>(ELauncherService::Korea)},
        {"Chinese", static_cast<int>(ELauncherService::Chinese)},
        {"Taiwan",  static_cast<int>(ELauncherService::Taiwan)},
        {"Japan",   static_cast<int>(ELauncherService::Japan)},
        {"Global",  static_cast<int>(ELauncherService::Global)},
        {"Vietnam", static_cast<int>(ELauncherService::Vietnam)},
    };

    for (const auto& rawLine : SplitLines(ConvertAnsi(text))) {
        const size_t equals = rawLine.find('=');
        if (equals == std::string::npos) {
            continue;
        }
        std::string key = rawLine.substr(0, equals);
        key.erase(key.begin(), std::find_if(key.begin(), key.end(),
                                           [](unsigned char ch) { return ch != ' ' && ch != '\t'; }));
        key.erase(std::find_if(key.rbegin(), key.rend(),
                               [](unsigned char ch) { return ch != ' ' && ch != '\t'; }).base(),
                  key.end());
        const size_t open = rawLine.find('"', equals);
        if (open == std::string::npos) {
            continue;
        }
        const size_t close = rawLine.find('"', open + 1);
        const std::string value = rawLine.substr(open + 1, close == std::string::npos
                                                               ? std::string::npos
                                                               : close - open - 1);
        if (_stricmp(key.c_str(), "Language") == 0) {
            for (const auto& entry : kLanguages) {
                if (value == entry.name) {
                    g_language = entry.value;
                }
            }
        } else if (_stricmp(key.c_str(), "GameType") == 0) {
            for (const char* name : kServiceNames) {
                if (value == name) {
                    g_serviceName = name;
                    g_serviceNamed = true;
                }
            }
        } else if (_stricmp(key.c_str(), "Country") == 0) {
            // LauncherConfig.cpp:123-128: the key compares case-insensitively,
            // the value case-sensitively, and the last match wins.
            for (const auto& entry : kCountries) {
                if (value == entry.name) {
                    g_serviceType = static_cast<ELauncherService>(entry.value);
                    g_serviceTypeNamed = true;
                }
            }
        }
    }
    return true;
}

bool ServiceTypeConfigured() {
    return g_serviceTypeNamed;
}

ELauncherService ServiceType() {
    return g_serviceType;
}

// BSClientApp.cpp:57-65 in the reference: the agreement gate runs only for the
// Taiwan service, before the launcher window exists, and the run is aborted
// unless it ends accepted. Kept as a policy function so the branch is provable
// without a window.
bool RequiresAgreementGate(ELauncherService service, bool configured) {
    return configured && service == ELauncherService::Taiwan;
}

// BSClientDlg.cpp:884-893 in the reference: the home page button opens a chooser
// between two home page links for Korea and the plain link for everything else.
// There is no "configured" half here: the reference compares the raw value, and
// an unparsed type.txt leaves it at Korea, so that case shows the chooser too.
bool UsesHomePageChooser(ELauncherService service) {
    return service == ELauncherService::Korea;
}

// BSClientDlg.cpp:548-549 in the reference creates the bar only for Korea, and
// ToolBarManager.cpp:27 creates the start-page button alone. An unparsed
// type.txt leaves the service at Korea, so it gets the bar too.
bool UsesToolBar(ELauncherService service) {
    return service == ELauncherService::Korea;
}

// ToolBarManager.cpp:48-56: the first button sits on spec 12 and every further
// one steps down by the spec height.
CRect ToolBarButtonRect(int32_t index) {
    const int32_t offset = index * kToolBarHeight;
    return CRect(kToolBarLeft, kToolBarTop + offset, kToolBarLeft + kToolBarWidth,
                 kToolBarTop + offset + kToolBarHeight);
}

// ToolBarButton.cpp:19-23 stores this caption as code-page-949 bytes because the
// native build is MBCS. This build compiles without _UNICODE too, so the bytes
// are handed to DrawTextA unchanged: the code page of the running system decides
// how they render, exactly as it does for the reference.
const char* ToolBarButtonText(int32_t index) {
    static constexpr char kStartPage[] =
        "\xBD\xC7\xC5\xA9\xB7\xCE\xB5\xE5\xB8\xA6 \xBD\xC3\xC0\xDB\xC6\xE4\xC0\xCC\xC1\xF6\xB7\xCE";
    return index == 0 ? kStartPage : nullptr;
}

// ToolBarManager.cpp:117-127: RegOpenKeyExA on the Internet Explorer Main key
// with KEY_WRITE, then RegSetValueExA "Start Page" as REG_SZ. The reference
// writes length + 1 bytes, i.e. it includes the terminating NUL; std::string's
// own buffer provides it.
bool WriteInternetExplorerStartPage(const std::string& url) {
    HKEY key = nullptr;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Microsoft\\Internet Explorer\\Main", 0,
                      KEY_WRITE, &key) != ERROR_SUCCESS) {
        return false;
    }
    const LSTATUS status =
        RegSetValueExA(key, "Start Page", 0, REG_SZ,
                       reinterpret_cast<const BYTE*>(url.c_str()),
                       static_cast<DWORD>(url.size() + 1));
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

// ConfigWindow.cpp:390-391 in the reference returns before creating the combo
// unless the service is Global.
bool UsesLanguageCombo(ELauncherService service) {
    return service == ELauncherService::Global;
}

// BSClientDlg.cpp:271-275 and 589-590 in the reference guard the review window
// on the raw service value, so an unparsed type.txt (which leaves it at Korea)
// takes the branch too. The picture itself decides whether anything appears.
bool UsesReviewWindow(ELauncherService service) {
    return service == ELauncherService::Korea;
}

// ConfigWindow.cpp:265-276: _makepath of server_dep\<client>\TextData\manylanguage.txt.
std::string ManyLanguagePath(uint8_t contentType) {
    return std::string("server_dep\\") + ClientContentName(contentType) +
           "\\TextData\\manylanguage.txt";
}

// ConfigWindow.cpp:298-327: the reference reads the UTF-16 payload as
// CP_ACP after skipping the BOM word, then takes one atol per line and stops at
// the first empty token. Lines are split on CR/LF and the id is whatever
// strtol reads from the line's start.
std::vector<int32_t> ParseManyLanguageIds(const std::vector<std::byte>& bytes) {
    std::vector<int32_t> ids;
    if (bytes.size() < 2) {
        return ids;
    }
    // WideCharToMultiByte(CP_ACP) of the payload: keep the ASCII digits and
    // separators, drop everything else, which is all a decimal id needs.
    std::string text;
    text.reserve(bytes.size() / 2);
    const size_t chars = bytes.size() / 2;
    for (size_t i = 1; i < chars; ++i) {
        const auto low = static_cast<uint16_t>(bytes[i * 2]);
        const auto high = static_cast<uint16_t>(bytes[i * 2 + 1]) << 8;
        const uint16_t unit = static_cast<uint16_t>(low | high);
        text.push_back(unit < 0x80 ? static_cast<char>(unit) : ' ');
    }

    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find_first_of("\r\n", pos);
        if (end == std::string::npos) {
            end = text.size();
        }
        std::string line = text.substr(pos, end - pos);
        // The reference's tokenizer also splits on tab. An empty line carries no
        // token, so it is skipped rather than ending the scan.
        const size_t tab = line.find('\t');
        if (tab != std::string::npos) {
            line.resize(tab);
        }
        if (!line.empty()) {
            ids.push_back(static_cast<int32_t>(std::strtol(line.c_str(), nullptr, 10)));
        }
        // Skip the whole CRLF pair; treating them as two breaks would end the
        // list on the empty line between them.
        pos = end;
        while (pos < text.size() && (text[pos] == '\r' || text[pos] == '\n')) {
            ++pos;
        }
    }
    return ids;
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

void CTextStringManager::AddIfAbsent(std::string key, std::string text) {
    m_strings.emplace(std::move(key), std::move(text));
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

bool LoadLauncherTextStrings(IFileManager* files, const std::string& path) {
    if (!files) {
        return false;
    }
    const int32_t handle = files->Open(path.c_str(), 0x80000000, 0);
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
    // TextStringManager.cpp:68 in the reference. A row is
    // <service flag> TAB <key> TAB <col 1> .. <col N>: only rows flagged 1 are
    // loaded, and the text of g_language lives in its own column.
    const int column = launcher::LanguageColumn(launcher::LanguageIndex());
    for (const auto& line : launcher::SplitLines(text)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::vector<std::string> fields;
        size_t start = 0;
        while (true) {
            const size_t tab = line.find('\t', start);
            fields.push_back(line.substr(start, tab == std::string::npos ? std::string::npos
                                                                        : tab - start));
            if (tab == std::string::npos) {
                break;
            }
            start = tab + 1;
        }
        if (fields.size() < 2) {
            continue;
        }
        // TextStringManager.cpp:110: GetInt(NULL, true) != 1 skips the row, so a
        // row whose flag column is not the number 1 never loads.
        char* flagEnd = nullptr;
        const long flag = std::strtol(fields[0].c_str(), &flagEnd, 10);
        if (flagEnd == fields[0].c_str() || flag != 1) {
            continue;
        }
        std::string key = fields[1];
        // TextParser.cpp:48 SkipSpaces: the key never keeps leading spaces or the
        // control bytes 1..16; its own trailing bytes are left alone.
        key.erase(key.begin(), std::find_if(key.begin(), key.end(), [](unsigned char ch) {
            return ch != ' ' && !(ch > 0 && ch <= 16);
        }));
        if (key.empty()) {
            continue;
        }
        // Column 0 means "no text of its own"; column N is field 1 + N, so a
        // short row yields an empty value rather than borrowing a neighbour.
        std::string value;
        const size_t index = static_cast<size_t>(1 + column);
        if (column > 0 && index < fields.size()) {
            value = launcher::StripLineEndings(fields[index]);
            // StripQuotes (TextStringManager.cpp:18): a quoted text loses one
            // leading and one trailing quote, and an unterminated quote loses
            // only the leading one.
            if (!value.empty() && value.front() == '"') {
                value.erase(value.begin());
                if (!value.empty() && value.back() == '"') {
                    value.pop_back();
                }
            }
        }
        // TextStringManager.cpp:145 inserts with insert(), so the first text of
        // a key is the one that stays.
        strings.AddIfAbsent(key, std::move(value));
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

bool DiskSpaceCoversPending(uint64_t freeBytes, const std::list<DownloadPatchFile*>& pending) {
    // DownloadMgr.cpp:391-399 sums dwSize over the received map; the pending list
    // is the equivalent total for files still to come.
    uint64_t required = 0;
    for (const DownloadPatchFile* file : pending) {
        if (file != nullptr) {
            required += file->sizeBytes;
        }
    }
    return freeBytes >= required;
}

bool QueryFreeBytes(const std::string& clientRoot, uint64_t& outFreeBytes) {
    outFreeBytes = 0;
    if (clientRoot.empty()) {
        return false;
    }
    // DownloadMgr.cpp:405-413 splits the drive off the client path and calls
    // GetDiskFreeSpaceExA with it. The call takes any path on the volume, so the
    // client root goes through unchanged and no _splitpath is needed.
    ULARGE_INTEGER freeToCaller{};
    if (!::GetDiskFreeSpaceExA(clientRoot.c_str(), &freeToCaller, nullptr, nullptr)) {
        return false;
    }
    outFreeBytes = freeToCaller.QuadPart;
    return true;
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
