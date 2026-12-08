#pragma once

// Native File: Silkroad/Launcher/app/Managers.cpp (header companion)
// RTTI classes: CAutoFileManager, CStringProcess, CMemBufManager, CTextStringManager,
// CArticleManager, CDivisionManager, CToolBarManager, CDownloadMgr.

#include <afxwin.h>

#include "ClientNet.h"

#include <cstdint>
#include <list>
#include <map>
#include <optional>
#include <string>
#include <vector>

class IFileManager;
class CToolBarButton;
class CDIB;

class CAutoFileManager {
public:
    CAutoFileManager() noexcept = default;
    ~CAutoFileManager() = default;

    bool LoadText(const std::string& path, std::string& out);
    bool SaveText(const std::string& path, const std::string& text);
};

namespace launcher {

std::string ConvertAnsi(const std::string& input);
std::string StripLineEndings(const std::string& input);
std::vector<std::string> SplitLines(const std::string& text);

// byte_4BAF66: one of bg_1/bg_2/bg_3 for the main window and the matching
// bg_division_1/bg_division_2/bg_division_3 for the division window.
uint8_t BackgroundVariant();
void SetBackgroundVariant(uint8_t variant);

// byte_4BAF65: selected division persisted at
// HKLM\SOFTWARE\Joymax\<application>\Division, where <application> is
// "Silkroad", "Silkroad_TestIn" or "Silkroad_TestExt" chosen by the
// division-info type byte. 0xFF means "no saved selection".
constexpr uint8_t kNoDivision = 0xFF;
uint8_t ReadSavedDivision(const std::string& application);
bool WriteSavedDivision(const std::string& application, uint8_t index);
const char* DivisionApplicationName(uint8_t type);
// BSClientDlg.cpp:409 in the reference: the division-info content byte names the
// client directory under server_dep; type.txt plays no part in it.
const char* ClientContentName(uint8_t type);

// BSClientDlg.cpp:409 LoadDivisionInfo in the reference reads the content byte
// first, loads that client's text table, and only then names the divisions from
// it. The table therefore has to be in place before CDivisionManager::Load
// resolves the DIV0N captions, so the type byte is read here on its own.
bool PeekDivisionContentType(IFileManager* files, uint8_t& type);

// LauncherConfig.h:24-42 in the reference. type.txt carries the launcher
// language, the service name and the service (Country); the language selects
// the textuisystem column and the service name keys the Joymax registry path.
bool LoadServiceType(IFileManager* files);
int LanguageIndex();
// TextStringManager.cpp:38: the textuisystem.txt column of a language.
int LanguageColumn(int language);

// LauncherConfig.h:13-21 in the reference: the Country value of type.txt, in
// the reference's order and with its numeric values.
enum class ELauncherService : int {
    Korea   = 0,
    Chinese = 1,
    Taiwan  = 2,
    Japan   = 3,
    Global  = 4,
    Vietnam = 5,
};
// True once the Country line matched a table entry. The reference starts
// g_nServiceType at zero (Korea) and only ever overwrites it from the table, so
// an unparsed type.txt looks like Korea; ServiceTypeConfigured lets a caller
// tell the two apart.
bool ServiceTypeConfigured();
ELauncherService ServiceType();
// BSClientApp.cpp:57-65 in the reference: the agreement gate runs before the
// launcher window when the service is Taiwan, and declining ends the run.
// `configured` is false when type.txt never named a Country, in which case the
// value is the reference's zero (Korea) and no gate runs.
bool RequiresAgreementGate(ELauncherService service, bool configured);
// BSClientDlg.cpp:884-893 in the reference: the home page button opens a chooser
// between the two home page links for the Korean service and the plain link for
// every other one. Unlike the agreement gate this has no "configured" half: the
// reference compares the raw value, and an unparsed type.txt leaves it at Korea.
bool UsesHomePageChooser(ELauncherService service);
// ToolBarManager.cpp:42-58 in the reference: the Korean service gets a tool bar
// of owner-draw buttons laid out from spec 12 { 505, 70, 180, 17 }, each further
// button one spec height lower. The shipped bar creates the start-page button
// alone (ToolBarManager.cpp:27), so the count is one.
bool UsesToolBar(ELauncherService service);
constexpr int32_t kToolBarLeft = 505;
constexpr int32_t kToolBarTop = 70;
constexpr int32_t kToolBarWidth = 180;
constexpr int32_t kToolBarHeight = 17;
constexpr int32_t kToolBarButtonCount = 1;
// ToolBarManager.cpp:53 creates the single button with control id 0, which is
// what the dialog binds ON_BN_CLICKED to. Shared here so the create and the bind
// cannot drift apart.
constexpr int32_t kToolBarButtonCommand = 0;
// ToolBarButton.cpp:25-26: buttons 0 and 1 use this green; the caption's shadow
// is black at +3/+2.
constexpr COLORREF kToolBarTextColor = RGB(0xE6, 0xFF, 0x82);
// ToolBarManager.cpp:20-24: the bar reads link 1 of reflinkurl.txt.
constexpr uint16_t kToolBarStartPageLink = 1;
CRect ToolBarButtonRect(int32_t index);
// ToolBarButton.cpp:94-106: the caption ships as code-page-949 bytes
// ("Make Silkroad the start page"); it is decoded once so the paint code can
// draw it with DrawTextA like the reference's MBCS build.
const char* ToolBarButtonText(int32_t index);
// ToolBarManager.cpp:117-127: writes <url> to the Internet Explorer start page
// under HKCU, REG_SZ with the terminating NUL. Returns false when the key
// cannot be opened for writing.
bool WriteInternetExplorerStartPage(const std::string& url);

// ConfigWindow.cpp:263-329 in the reference: the Global service offers a
// language combo filled from server_dep\<client>\TextData\manylanguage.txt, one
// language id per line. The shipped client has no such file, so the port takes
// the same guarded shape: no ids, no combo. `service` is the raw type.txt value,
// so an unparsed file (which leaves it at Korea) gets no combo either.
bool UsesLanguageCombo(ELauncherService service);
// ConfigWindow.cpp:265-276: the client folder under server_dep is chosen by the
// division-info content byte (1 -> Silkroad_TestIn, 6 -> Silkroad_TestExt, else
// Silkroad), then TextData\manylanguage.txt below it.
std::string ManyLanguagePath(uint8_t contentType);
// ConfigWindow.cpp:298-327: UTF-16 payload, one decimal id per line. The
// reference reads the whole file and starts at `pwszText + 1`, so the first
// UTF-16 unit is always skipped - that is the byte order mark in the shipped
// shape. Blank or unparsable lines stop the list, matching the reference's
// `break` on an empty token.
std::vector<int32_t> ParseManyLanguageIds(const std::vector<std::byte>& bytes);

// BSClientDlg.cpp:587-616 in the reference: the Korean service shows a review
// picture over the launcher for REVIEW_TIME milliseconds, hide the home page
// button while it is up and restores it with OnNotices afterwards. The picture
// comes from Launcher\LauncherReview.dat, which the shipped client does not
// carry, so the branch loads it when present and does nothing when absent.
bool UsesReviewWindow(ELauncherService service);
constexpr int32_t kReviewWidth = 700;
constexpr int32_t kReviewHeight = 340;
constexpr UINT kReviewTimerClose = 190;
constexpr UINT kReviewTimerShow = 191;
constexpr UINT kReviewTimeMs = 3000;
constexpr UINT kReviewIntervalMs = 3600000;

// SV.T is a length-prefixed Blowfish blob keyed with "SILKROAD"; GATEPORT.TXT
// is the ASCII gateway port (sub_439AD0).
struct SClientVersionInfo {
    uint16_t gatePort{0};
    uint32_t version{0};
};

enum class EClientVersionError {
    None,
    VersionFile,
    PortFile,
    PortInvalid,
};

bool DecodeClientVersion(const void* svtBytes, size_t bytes, uint32_t& version);
bool LoadClientVersionInfo(IFileManager* files, SClientVersionInfo& out,
                           EClientVersionError& error);

} // namespace launcher

class CMemBufManager {
public:
    CMemBufManager() noexcept = default;
    ~CMemBufManager() = default;

    void Reset();
    void Append(const void* data, size_t bytes);
    const std::vector<std::byte>& Buffer() const noexcept { return m_buffer; }

private:
    std::vector<std::byte> m_buffer;
};

class CTextStringManager {
public:
    CTextStringManager() noexcept = default;
    virtual ~CTextStringManager() = default;

    void Add(std::string key, std::string text);
    // TextStringManager.cpp:145: the reference inserts, so a repeated key keeps
    // the text of its first row.
    void AddIfAbsent(std::string key, std::string text);
    std::optional<std::string> Find(const std::string& key) const;
    std::string Resolve(const std::string& key) const;
    void Clear();

private:
    std::map<std::string, std::string, std::less<>> m_strings;
};

CTextStringManager& LauncherTextStrings();
// TextStringManager.cpp:68 in the reference: loads <path> and keeps the text of
// the launcher language (LauncherConfig.cpp:111) from its own column.
bool LoadLauncherTextStrings(IFileManager* files, const std::string& path);

struct SArticle {
    std::string title;
    std::string body;
    std::string date;
};

class CArticleManager {
public:
    CArticleManager() noexcept = default;
    ~CArticleManager() = default;

    void Clear();
    void Add(SArticle article);
    const std::vector<SArticle>& Articles() const noexcept { return m_articles; }

private:
    std::vector<SArticle> m_articles;
};

struct SDivisionEntry {
    std::string name;
    std::string innerIp;
    std::string outerIp;
    uint16_t    port{0};
    bool        test{false};
    // +60 in the native 64-byte record; 100000.0f renders as "N/A".
    float       ping{100000.0f};
};

namespace launcher {

// sub_438330: one gateway list node per division channel, in file order.
std::list<DivisionEntry> BuildGatewayCandidates(const SDivisionEntry& entry);

// sub_44BEE0: headline caption "%d.%d %s" from the article month/day and title.
std::string FormatArticleCaption(uint16_t month, uint16_t day, const std::string& title);

// DownloadMgr.h:43-48 in the reference: the CDownloadMgr::Start result that
// OnPatchResult prints verbatim in "Download Manager Init Failed ... (%d)".
constexpr int kDownloadStartNoDisk = 3;

// DownloadMgr.cpp:148 in the reference gates the transfer on the free space of
// the client volume. Its own CheckDiskSpace (DownloadMgr.cpp:403-418) compares
// that space against the files already received rather than the ones still
// pending — BUG(LD-106): GetTotalSize walks m_mapFiles, which RemoveReceived
// has just pruned — so a resumed download can never pass it. This sums what is
// actually still to download.
bool DiskSpaceCoversPending(uint64_t freeBytes, const std::list<DownloadPatchFile*>& pending);

// Free bytes on the volume that holds clientRoot. False when the path is empty
// or the volume cannot be queried; the reference's CheckDiskSpace treats the
// failed query as no space as well.
bool QueryFreeBytes(const std::string& clientRoot, uint64_t& outFreeBytes);

} // namespace launcher

class CDivisionManager {
public:
    CDivisionManager() noexcept = default;
    ~CDivisionManager() = default;

    static CDivisionManager& Instance();

    void Clear();
    bool Load(IFileManager* files, const std::string& path);
    const std::vector<SDivisionEntry>& Entries() const noexcept { return m_entries; }
    uint8_t Type() const noexcept { return m_type; }

private:
    std::vector<SDivisionEntry> m_entries;
    uint8_t m_type{0};
};

struct SToolBarButtonSpec {
    std::string image;
    int32_t     command{0};
    CRect       rect{};
};

class CToolBarManager {
public:
    CToolBarManager() noexcept = default;
    ~CToolBarManager() = default;

    static CToolBarManager& Instance();

    void Clear();
    void Add(SToolBarButtonSpec spec);
    const std::vector<SToolBarButtonSpec>& Buttons() const noexcept { return m_buttons; }

private:
    std::vector<SToolBarButtonSpec> m_buttons;
};


class CDownloadMgr {
public:
    CDownloadMgr() noexcept = default;
    virtual ~CDownloadMgr() = default;

    virtual bool Start(IFileManager* files, const std::string& url, const std::string& target);
    virtual void Cancel();
    void Reset() noexcept {
        m_done = false;
        m_received = 0;
    }
    virtual bool IsDone() const noexcept { return m_done; }
    virtual int64_t BytesReceived() const noexcept { return m_received; }

protected:
    bool    m_done{false};
    int64_t m_received{0};
};
