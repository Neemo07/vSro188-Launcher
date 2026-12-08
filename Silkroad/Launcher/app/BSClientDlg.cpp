// Native File: Silkroad/Launcher/app/BSClientDlg.cpp
// VAs:
//   0x00439E50 OnInitDialog (mutex "Silkroad Client"/"Silkroad Online Launcher",
//        sub_438DB0 bg/patch loaders, sub_439AD0 SV.T config, sub_432AA0 anti-multi-client,
//        sub_437C70 asset load, sub_434330 LauncherReview.dat, timer 0xBF)
//   0x00439AA0 destructor, 0x004342A0 DoDataExchange, 0x004320C0 OnCmdMsg,
//   0x00433530 WM_QUERYDRAGICON (0x37), handlers 1000..1012 and 0x13F0..0x13FB.

#include "BSClientDlg.h"

#include "AssetBytes.h"
#include "GFXFileManager/GFXFileManagerAPI.hpp"

#include <tlhelp32.h>

#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

CBSClientDlg* CBSClientDlg::s_instance = nullptr;

namespace {

constexpr std::array<const char*, 24> kLauncherAssets = {
    "start.dat", "option.dat", "exit.dat", "guide.dat", "movie.dat",
    "bg_1.dat", "bg_2.dat", "bg_3.dat", "patch.dat", "window_update.dat",
    "window_option.dat", "window_close.dat", "soundbox.dat", "config_box.dat",
    "config_graphic.dat", "config_resolution.dat", "config_bright.dat",
    "gauge.dat", "update_focus.dat", "update_select.dat",
    "homepage_1.dat", "homepage_2.dat", "homepage_3.dat", "bitmap_g.dat",
};

// Spec 5 in launcher\refresources.txt: { 5, 17, 21, 332, 17 } "article
// headline". sub_44C4A0 creates four rows and advances by height + 1.
constexpr int32_t kHeadlineLeft = 17;
constexpr int32_t kHeadlineTop = 21;
constexpr int32_t kHeadlineWidth = 332;
constexpr int32_t kHeadlineHeight = 17;
constexpr int32_t kHeadlineStride = kHeadlineHeight + 1;
constexpr uint8_t kHeadlineCount = 4;

// sub_44C6D0 / sub_444D40: row selection state (2 selected, 0 cleared).
constexpr UINT kRowSelectMessage = 0x464;

// sub_44C4A0 passes the row number as the control id, but the native dialog
// proc does not translate WM_COMMAND ids. MFC does: id 1 is IDOK and id 2 is
// IDCANCEL, so rows 1/2 used to end the dialog. Keep them out of that range.
constexpr int kHeadlineRowIdBase = 0xE900;

// sub_4359B0: the main buffer draws "ver %.3f" right-aligned in spec 2006 and,
// while patch state +1392 is 2, blits patch.dat over the start button at spec
// 3003. The shipped refresources.txt comments the 2006 line out, so stock
// native paints into an empty rect; the recorded geometry is kept here.
constexpr RECT kVersionTextRect{590, 49, 590 + 80, 49 + 12};
constexpr RECT kPatchOverlayRect{526, 345, 526 + 168, 345 + 31};

constexpr const char* kClientMutexName = "Silkroad Client";
constexpr const char* kLauncherMutexName = "Silkroad Online Launcher";

// Every launcher message box formats the resolved UILM_MSG_* template with the
// native sprintf arguments (sub_439000, sub_438540, sub_4379B0, sub_437B30).
// Returns the MessageBox answer so the yes/no gates can branch on it.
int ShowLauncherText(const char* key, const char* title, UINT flags, ...) {
    const std::string text = LauncherTextStrings().Resolve(key);
    char buffer[1024]{};
    va_list args;
    va_start(args, flags);
    std::vsnprintf(buffer, sizeof(buffer), text.c_str(), args);
    va_end(args);
    return ::MessageBoxA(nullptr, buffer, title, flags);
}

// sub_4359B0 loads UIC_STT_FONTNAME from the text table (UTF-8) and feeds it to
// CreateFontA, so convert to the ANSI code page first.
std::string AnsiFromUtf8(const std::string& utf8) {
    if (utf8.empty()) {
        return utf8;
    }
    const int wideLength = ::MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
    if (wideLength <= 0) {
        return utf8;
    }
    std::wstring wide(static_cast<size_t>(wideLength), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, wide.data(), wideLength);
    const int ansiLength = ::WideCharToMultiByte(CP_ACP, 0, wide.c_str(), -1,
                                                 nullptr, 0, nullptr, nullptr);
    if (ansiLength <= 0) {
        return utf8;
    }
    std::string ansi(static_cast<size_t>(ansiLength), '\0');
    ::WideCharToMultiByte(CP_ACP, 0, wide.c_str(), -1, ansi.data(), ansiLength, nullptr, nullptr);
    ansi.resize(static_cast<size_t>(ansiLength - 1));
    return ansi;
}

// sub_434990 + sub_4338F0: the native gate accepts DirectX 9.0b or newer
// (major 9, minor 0, letter >= 'b') or any DirectX 10+. sub_4331C0 asks the
// DxDiag COM provider; the registry Version string ("4.09.00.0904") that
// sub_4338F0 parses as its fallback carries the same information.
bool DirectXVersionOk() {
    char version[64]{};
    DWORD size = sizeof(version);
    LSTATUS status = ::RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\DirectX",
                                    "Version", RRF_RT_REG_SZ, nullptr, version, &size);
    if (status != ERROR_SUCCESS) {
        status = ::RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\WOW6432Node\\Microsoft\\DirectX",
                                "Version", RRF_RT_REG_SZ, nullptr, version, &size);
    }
    if (status != ERROR_SUCCESS) {
        return false;
    }
    unsigned major = 0, minor = 0, revision = 0, build = 0;
    if (std::sscanf(version, "%u.%u.%u.%u", &major, &minor, &revision, &build) != 4) {
        return false;
    }
    if (major > 4 || (major == 4 && minor >= 10)) {
        return true;
    }
    if (major != 4 || minor != 9) {
        return false;
    }
    const char letter = build >= 904 ? 'c' : build >= 902 ? 'b' : 'a';
    return letter >= 'b';
}

} // namespace

CBSClientDlg::~CBSClientDlg() {
    if (m_readyMutex) {
        CloseHandle(m_readyMutex);
        m_readyMutex = nullptr;
    }
    if (m_clientMutex) {
        CloseHandle(m_clientMutex);
        m_clientMutex = nullptr;
    }
    if (m_launcherMutex) {
        CloseHandle(m_launcherMutex);
        m_launcherMutex = nullptr;
    }
    if (s_instance == this) {
        s_instance = nullptr;
    }
}

void CBSClientDlg::DoDataExchange(CDataExchange* dx) {
    CDialog::DoDataExchange(dx);
    DDX_Control(dx, ID_LAUNCHER_START, m_startButton);
    DDX_Control(dx, ID_LAUNCHER_OPTION, m_toolbarButtons[0]);
    DDX_Control(dx, ID_LAUNCHER_GUIDE, m_toolbarButtons[1]);
    DDX_Control(dx, ID_LAUNCHER_MOVIE, m_toolbarButtons[2]);
    DDX_Control(dx, ID_LAUNCHER_EXIT, m_toolbarButtons[3]);
    DDX_Control(dx, ID_LAUNCHER_HOME, m_toolbarButtons[4]);
}
BOOL CBSClientDlg::OnInitDialog() {
    CDialog::OnInitDialog();
    s_instance = this;

    // BSClientDlg.cpp:197-215 in the reference: the launcher refuses to start a
    // second time. A running game holds "Silkroad Client" and a running launcher
    // holds "Silkroad Online Launcher"; both names report the same text and the
    // native path ends there. The reference closes the client handle immediately
    // (it only probes the name) and keeps the launcher handle for the session.
    m_clientMutex = CreateMutexA(nullptr, FALSE, kClientMutexName);
    const bool clientExists = ::GetLastError() == ERROR_ALREADY_EXISTS;
    if (m_clientMutex != nullptr) {
        CloseHandle(m_clientMutex);
        m_clientMutex = nullptr;
    }
    if (clientExists) {
        ::MessageBoxA(nullptr, "Silkroad is already executed!!", "Silkroad Online", MB_OK);
        CloseLauncher();
        return FALSE;
    }

    m_launcherMutex = CreateMutexA(nullptr, FALSE, kLauncherMutexName);
    if (::GetLastError() == ERROR_ALREADY_EXISTS) {
        ::MessageBoxA(nullptr, "Silkroad is already executed!!", "Silkroad Online", MB_OK);
        CloseLauncher();
        return FALSE;
    }

    if (!m_files) {
        AfxMessageBox(_T("Failed To Initialize FileManager."), MB_ICONSTOP);
        EndDialog(IDABORT);
        return FALSE;
    }

    CRect windowRect;
    GetWindowRect(&windowRect);
    MoveWindow(windowRect.left, windowRect.top, 700, 419, TRUE);

    char modulePath[MAX_PATH]{};
    GetModuleFileNameA(nullptr, modulePath, MAX_PATH);
    m_clientRoot = std::filesystem::path(modulePath).parent_path().string();

    LoadLauncherAssets();
    LoadBackground(m_sceneBackground);
    // sub_437C70: patch.dat is blitted into the main buffer for state 2.
    LoadDib(m_patchOverlay, "patch.dat");
    ConfigureButtons();
    // Alpha frames must composite over the scene bitmap, not over the button's
    // previous frame. Origins are the dialog-client positions the buttons keep.
    const auto attachBackdrop = [this](CDlgHoverButton& button) {
        CRect rect;
        button.GetWindowRect(&rect);
        ScreenToClient(&rect);
        button.SetBackdrop(&m_sceneBackground, CPoint(rect.left, rect.top));
    };
    attachBackdrop(m_startButton);
    for (int i = 0; i < 5; ++i) {
        attachBackdrop(m_toolbarButtons[i]);
    }
    if (!LoadServerConfig()) {
        // sub_439E50: after the specific reason, the launcher adds "client
        // information cannot be confirmed" and terminates.
        ShowLauncherError("UILM_MSG_FAILED_LOAD_CLIENT");
        EndDialog(IDABORT);
        return FALSE;
    }

    // sub_455C04: the launcher window keeps the native caption.
    SetWindowTextA("Silkroad Online Launcher");
    CreateClientWindows();
    // sub_4346C0 hides the start button while the UI is built; sub_437730 shows
    // it only after the client reports its version is current.
    m_startButton.ShowWindow(SW_HIDE);

    // sub_439E50: exactly one division connects directly; otherwise the
    // division window is shown and 0x7E8 starts the gateway handshake.
    if (CDivisionManager::Instance().Entries().size() > 1) {
        m_divisionIndex = launcher::kNoDivision;
        m_divisionWindow = new CDivisionWindow(this);
        if (m_divisionWindow->Create(CDivisionWindow::IDD, this)) {
            m_divisionWindow->ShowWindow(SW_SHOW);
        } else {
            delete m_divisionWindow;
            m_divisionWindow = nullptr;
        }
    }

    if (!DetectOtherClient()) {
        AfxMessageBox(_T("Detected Abnormal Process..(System Error)"), MB_ICONSTOP | MB_ICONEXCLAMATION);
        EndDialog(IDABORT);
        return FALSE;
    }

    if (m_divisionIndex != launcher::kNoDivision) {
        ConnectGateway();
    }

    SetTimer(kLauncherTimer, kLauncherTimerPeriodMs, nullptr);
    // BSClientDlg.cpp:271-275: the Korean service shows the review picture when
    // the launcher opens and re-arms it once an hour.
    if (launcher::UsesReviewWindow(launcher::ServiceType())) {
        ShowReviewWindow();
        ::SetTimer(GetSafeHwnd(), launcher::kReviewTimerShow, launcher::kReviewIntervalMs,
                   nullptr);
    }
    m_initialized = true;
    return TRUE;
}

BOOL CBSClientDlg::OnCmdMsg(UINT code, int id, void* extra, AFX_CMDHANDLERINFO* handler) {
    return CDialog::OnCmdMsg(code, id, extra, handler);
}

int CBSClientDlg::OnCreate(LPCREATESTRUCT create) {
    return CDialog::OnCreate(create);
}

void CBSClientDlg::OnDestroy() {
    KillTimer(kLauncherTimer);
    // BSClientDlg.cpp:774-807 releases the review picture with everything else;
    // the close timer cannot run once the window is going away.
    ::KillTimer(GetSafeHwnd(), launcher::kReviewTimerShow);
    ::KillTimer(GetSafeHwnd(), launcher::kReviewTimerClose);
    if (m_reviewWindow != nullptr) {
        m_reviewWindow->DestroyWindow();
        delete m_reviewWindow;
        m_reviewWindow = nullptr;
    }
    // ReleaseAll (BSClientDlg.cpp:774-807) reaches m_DownloadMgr.Release() ->
    // SaveInfo on every teardown, so the record must be written here rather than
    // in CloseClient: the window-close and exit-button paths end at EndDialog
    // without ever reaching that helper, and a cancel skipped the record then.
    WritePatchResumeRecord();
    m_clientNet.Shutdown();
    m_pages[1] = nullptr;
    m_pages[2] = nullptr;
    m_pages[3] = nullptr;
    if (m_downloadWindow != nullptr) {
        m_downloadWindow->DestroyWindow();
        delete m_downloadWindow;
        m_downloadWindow = nullptr;
    }
    if (m_configWindow != nullptr) {
        m_configWindow->DestroyWindow();
        delete m_configWindow;
        m_configWindow = nullptr;
    }
    if (m_articleWindow != nullptr) {
        m_articleWindow->DestroyWindow();
        delete m_articleWindow;
        m_articleWindow = nullptr;
    }
    if (m_divisionWindow != nullptr) {
        m_divisionWindow->DestroyWindow();
        delete m_divisionWindow;
        m_divisionWindow = nullptr;
    }
    // sub_4375F0: the gateway-select answer hands the restart to Replacer.exe.
    // The native helper reports a missing or broken file through two texts.
    if (m_restartOnExit) {
        const launcher::SReplacerResult result =
            launcher::LaunchReplacer(m_clientRoot, m_restartVersion);
        if (result.error == launcher::EReplacerError::MissingFile) {
            ShowLauncherText("UILM_MSG_NOTEXITS_REPLACERFILE", "Silkroad Online", MB_ICONHAND);
        } else if (result.error == launcher::EReplacerError::SpawnFailed) {
            ShowLauncherText("UILM_MSG_DETECTED_ABNORMAL_REPLACERFILE", "Silkroad Online",
                             MB_ICONHAND, static_cast<int>(result.lastError));
        }
        m_restartOnExit = false;
    }
    CDialog::OnDestroy();
}

BOOL CBSClientDlg::OnEraseBkgnd(CDC* dc) {
    CRect rect;
    GetClientRect(&rect);
    dc->FillSolidRect(&rect, RGB(0, 0, 0));
    if (m_sceneBackground.Bitmap()) {
        m_sceneBackground.Draw(dc->m_hDC, 0, 0, rect.Width(), rect.Height());
        DrawPatchStatus(dc->m_hDC);
    }
    return TRUE;
}

// sub_4359B0: every paint formats "ver %.3f" from (m_clientVersion + 1000) /
// 1000.0 in white 11x6 UIC_STT_FONTNAME, right-aligned in spec 2006; patch
// state 2 additionally blits patch.dat over the start button at spec 3003.
void CBSClientDlg::DrawPatchStatus(HDC dc) const {
    if (dc == nullptr) {
        return;
    }
    const std::string face = AnsiFromUtf8(LauncherTextStrings().Resolve("UIC_STT_FONTNAME"));
    HFONT font = ::CreateFontA(11, 6, 0, 0, 400, 0, 0, 0, 1, 0, 0, 0, 2, face.c_str());
    HGDIOBJ oldFont = font != nullptr ? ::SelectObject(dc, font) : nullptr;
    const int oldMode = ::SetBkMode(dc, TRANSPARENT);
    const COLORREF oldColor = ::SetTextColor(dc, RGB(255, 255, 255));

    char text[64]{};
    std::snprintf(text, sizeof(text), "ver %.3f",
                  static_cast<double>(m_clientVersion + 1000u) / 1000.0);
    RECT rect = kVersionTextRect;
    ::DrawTextA(dc, text, -1, &rect, DT_RIGHT);

    ::SetTextColor(dc, oldColor);
    ::SetBkMode(dc, oldMode);
    if (oldFont != nullptr) {
        ::SelectObject(dc, oldFont);
    }
    if (font != nullptr) {
        ::DeleteObject(font);
    }
    if (m_patchState == 2) {
        m_patchOverlay.Draw(dc, kPatchOverlayRect.left, kPatchOverlayRect.top,
                            kPatchOverlayRect.right - kPatchOverlayRect.left,
                            kPatchOverlayRect.bottom - kPatchOverlayRect.top);
    }
}

HCURSOR CBSClientDlg::OnQueryDragIcon() {
    return static_cast<HCURSOR>(GetIcon(FALSE));
}

BOOL CBSClientDlg::PreTranslateMessage(MSG* msg) {
    // DialogUtil.cpp:5 swallows WM_KEYDOWN/VK_ESCAPE for the main dialog and the
    // agreement, so Escape never reaches the default IDCANCEL handling.
    if (msg->message == WM_KEYDOWN && msg->wParam == VK_ESCAPE) {
        return TRUE;
    }
    return CDialog::PreTranslateMessage(msg);
}

void CBSClientDlg::OnTimer(UINT_PTR eventId) {
    if (eventId == kLauncherTimer) {
        RefreshAssets();
    }
    // BSClientDlg.cpp:1151-1176: the review picture closes itself after
    // REVIEW_TIME, and the periodic timer raises a new one every hour.
    if (eventId == launcher::kReviewTimerClose) {
        CloseReviewWindow();
    } else if (eventId == launcher::kReviewTimerShow) {
        ShowReviewWindow();
    }
}

void CBSClientDlg::OnClose() {
    if (m_launcherMutex) {
        CloseHandle(m_launcherMutex);
        m_launcherMutex = nullptr;
    }
    EndDialog(IDCANCEL);
}

void CBSClientDlg::OnStart() {
    // sub_4351D0 hides the start button before spawning sro_client.exe; the
    // button only returns with the next launcher process.
    m_startButton.ShowWindow(SW_HIDE);
    uint32_t lastError = 0;
    if (LaunchClient(lastError)) {
        EndDialog(IDOK);
        return;
    }
    // sub_4351D0: the only failure report is the CreateProcess error code.
    ShowLauncherText("UILM_MSG_FAILED_EXECUTE_CLIENT", "Silkroad Online", MB_ICONHAND,
                     static_cast<long>(static_cast<int32_t>(lastError)));
}

void CBSClientDlg::OnOption() {
    // sub_434B80: the option page is the persistent config child window.
    if (m_pageIndex == 2) {
        return;
    }
    ShowPage(2);
    if (m_configWindow != nullptr) {
        m_configWindow->Reload();
    }
}

void CBSClientDlg::OnHomePage() {
    // BSClientDlg.cpp:886-891 in the reference: the Korean service offers a
    // choice between its two home page channels; every other service opens the
    // home page link directly.
    if (launcher::UsesHomePageChooser(launcher::ServiceType())) {
        CDlgSelectHomePage dialog(this);
        dialog.DoModal();
        if (dialog.SelectedLink() != 0) {
            OpenLink(dialog.SelectedLink());
        }
        return;
    }
    OpenLink(1);
}

void CBSClientDlg::OnGuide() {
    OpenLink(3);
}

void CBSClientDlg::OnMovie() {
    OpenLink(2);
}

void CBSClientDlg::OpenLink(uint16_t index) {
    const auto it = m_linkUrls.find(index);
    if (it == m_linkUrls.end() || it->second.empty()) {
        return;
    }
    // Native launched Internet Explorer explicitly; hand the URL to the shell
    // so the user's default browser wins instead of a hardcoded engine.
    if (reinterpret_cast<intptr_t>(ShellExecuteA(nullptr, "open", it->second.c_str(),
                                                 nullptr, nullptr, SW_SHOWNORMAL)) < 32) {
        ::MessageBoxA(nullptr, "Explorer Execute ERROR", "Silkroad Online", MB_OK);
    }
}

// ToolBarButton.cpp:130-133 forwards the press to the manager with the button
// index; ToolBarManager.cpp:81-96 then writes link 1 of reflinkurl.txt as the
// Internet Explorer start page and reports it. Both halves are here because this
// build has no separate manager window.
void CBSClientDlg::OnToolBarButton() {
    if (!launcher::UsesToolBar(launcher::ServiceType())) {
        return;
    }
    const std::string url = LinkUrl(launcher::kToolBarStartPageLink);
    if (url.empty()) {
        return;
    }
    launcher::WriteInternetExplorerStartPage(url);
    const std::string message =
        LauncherTextStrings().Resolve("UILM_MSG_SILKROAD_STARTING_HOME");
    ::MessageBoxA(GetSafeHwnd(), message.c_str(), "Silkroad Online", MB_OK);
}

// BSClientDlg.cpp:587-616: the Korean review picture. The reference allocates a
// CImgStaticWnd at (0,0,700,340), loads Launcher\LauncherReview.dat into all
// three slots, switches the control to image-only, hides the home page button and
// the tool bar's first button, and arms the close timer. The shipped client has
// no LauncherReview.dat, so an absent picture leaves the launcher untouched
// rather than parking an empty black window over it.
void CBSClientDlg::ShowReviewWindow() {
    if (!launcher::UsesReviewWindow(launcher::ServiceType()) || m_reviewWindow != nullptr) {
        return;
    }
    CDIB picture;
    if (!LoadDib(picture, "LauncherReview.dat")) {
        return;
    }
    auto* window = new CImgStaticWnd();
    const CRect rect(0, 0, launcher::kReviewWidth, launcher::kReviewHeight);
    if (!window->Create("", WS_CHILD | WS_VISIBLE, rect, this, 0)) {
        delete window;
        return;
    }
    window->SetImageOnly(true);
    window->SetImages(std::move(picture), {}, {});
    window->ShowWindow(SW_SHOW);
    m_reviewWindow = window;
    ::SetTimer(GetSafeHwnd(), launcher::kReviewTimerClose, launcher::kReviewTimeMs, nullptr);
    m_toolbarButtons[4].ShowWindow(SW_HIDE);
    if (m_toolBarButton.GetSafeHwnd() != nullptr) {
        m_toolBarButton.ShowWindow(SW_HIDE);
    }
    // BSClientDlg.cpp:614-615 hides the config panel while the picture is up.
    HidePage();
}

// BSClientDlg.cpp:1157-1170: the close timer deletes the picture, kills both
// timers, restores the home page and tool bar buttons, re-runs the notice fetch
// and repaints the launcher.
void CBSClientDlg::CloseReviewWindow() {
    if (m_reviewWindow == nullptr) {
        return;
    }
    m_reviewWindow->DestroyWindow();
    delete m_reviewWindow;
    m_reviewWindow = nullptr;
    ::KillTimer(GetSafeHwnd(), launcher::kReviewTimerClose);
    m_toolbarButtons[4].ShowWindow(SW_SHOW);
    if (m_toolBarButton.GetSafeHwnd() != nullptr) {
        m_toolBarButton.ShowWindow(SW_SHOW);
    }
    ::InvalidateRect(GetSafeHwnd(), nullptr, TRUE);
}

void CBSClientDlg::OnDivision() {
    // sub_434A90 / BSClientDlg.cpp:981 in the reference: a saved division with
    // the start button already gone means the client was launched, so the list
    // must not open again.
    if (m_divisionIndex < launcher::kNoDivision && !m_startButton.IsWindowVisible()) {
        return;
    }
    CDivisionWindow dlg(this);
    dlg.DoModal();
}

// sub_437730 / BSClientDlg.cpp:727: the DirectX gate runs when the version check
// passed without a patch. A too-old runtime offers the download through
// LINK_DIRECTX (index 4 of reflinkurl.txt) and a "no" closes the launcher; a
// good one publishes the "Ready" mutex and reveals the start button.
void CBSClientDlg::CheckDirectX() {
    if (!DirectXVersionOk()) {
        if (ShowLauncherText("UILM_MSG_DETECTED_ABNORMAL_DIRECTX", "Silkroad Online",
                             MB_YESNO | MB_ICONHAND) != IDYES) {
            CloseLauncher();
            return;
        }
        OpenLink(4);
        return;
    }

    m_readyMutex = ::CreateMutexA(nullptr, FALSE, "Ready");
    if (m_readyMutex != nullptr && ::GetLastError() == ERROR_ALREADY_EXISTS) {
        // The reference treats a second publish as fatal and exits on the spot;
        // reporting it and closing keeps the same outcome without std::exit.
        ::MessageBoxA(nullptr, "Critical Error!! Mutex already created!!", "Silkroad Online",
                      MB_ICONHAND);
        CloseLauncher();
        return;
    }
    m_startButton.ShowWindow(SW_SHOW);
    ::InvalidateRect(GetSafeHwnd(), nullptr, FALSE);
}

LRESULT CBSClientDlg::OnDivisionClosed(WPARAM, LPARAM) {
    if (m_divisionWindow != nullptr) {
        m_divisionWindow->DestroyWindow();
        delete m_divisionWindow;
        m_divisionWindow = nullptr;
    }
    m_divisionIndex = launcher::ReadSavedDivision(
        launcher::DivisionApplicationName(m_divisionType));
    RefreshAssets();
    // sub_439640: the selected division starts the gateway handshake unless a
    // session is already being established.
    if (!m_clientNet.GetConnectingFlag()) {
        ConnectGateway();
    }
    return 0;
}

void CBSClientDlg::OnUpdate() {
    RefreshAssets();
}

void CBSClientDlg::OnExit() {
    // sub_434A40: while a download is in flight the cancel request is queued and
    // the exit waits for the acknowledgement, which arrives as 0x13FA in
    // OnClientShutdown; running the teardown here instead would cut the transfer
    // mid-file. The reference uses g_pClientNet->PostCancelDownload (0x402BA0);
    // the project's equivalent internal abort request is 0x2F02.
    if (m_patchState != 0 && m_clientNet.GetConnectingFlag() &&
        m_clientNet.RequestCharacterList()) {
        m_exitPending = true;
        return;
    }
    EndDialog(IDCANCEL);
}

// sub_434590 + sub_4346C0: the option page (IDD_CONFIG, id 0x9C, spec 6) and the
// article page (IDD_ARTICLE, id 0xAC, spec 3) live as hidden child windows.
void CBSClientDlg::CreateClientWindows() {
    m_launchFrame = LoadLaunchFrameConfig();

    m_configWindow = new CConfigWindow(this, m_files);
    m_configWindow->SetBackground(&m_sceneBackground, CPoint(15, 99));
    if (m_configWindow->Create(CConfigWindow::IDD, this)) {
        m_configWindow->ShowWindow(SW_HIDE);
        m_pages[2] = m_configWindow;
        m_pages[3] = m_configWindow;
    } else {
        delete m_configWindow;
        m_configWindow = nullptr;
    }

    m_articleWindow = new CArticleWindow(this);
    m_articleWindow->SetBackground(&m_sceneBackground, CPoint(15, 99));
    CDIB caption;
    if (LoadDib(caption, "window_update.dat")) {
        m_articleWindow->SetCaption(std::move(caption));
    }
    if (!m_articleWindow->SetLaunchFrame(m_launchFrame)) {
        m_launchFrame = {};
        m_articleWindow->SetLaunchFrame(m_launchFrame);
    }

    // sub_44C7C0: the four headline rows are created before the article page
    // and belong to article mode only; CreateHeadlineRows enforces the mode.
    CreateHeadlineRows();

    if (m_articleWindow->Create(CArticleWindow::IDD, this)) {
        m_articleWindow->ShowWindow(SW_HIDE);
        m_pages[1] = m_articleWindow;
    } else {
        delete m_articleWindow;
        m_articleWindow = nullptr;
    }

    if (m_launchFrame.mode != launcher::ELaunchFrameMode::Article) {
        ShowPage(1);
    }
    CreateToolBar();
}

// BSClientDlg.cpp:548-549 / ToolBarManager.cpp:42-58: only the Korean service
// builds the bar. The reference copies Launcher_Europe\bg_4.dat or bg_5.dat into
// the button's own DC; here the button slices the main window's background
// instead, because this build paints Launcher\bg_1..3.dat and the reference's
// Europe bitmaps are not in its asset set. Slicing the live background gives the
// same result - the button shows exactly the pixels underneath it.
void CBSClientDlg::CreateToolBar() {
    if (!launcher::UsesToolBar(launcher::ServiceType())) {
        return;
    }
    const CRect rect = launcher::ToolBarButtonRect(0);
    // ToolBarManager.cpp:53: BS_BITMAP | BS_OWNERDRAW, child id 0. The id is
    // shared with the ON_BN_CLICKED binding below so the two cannot drift.
    if (!m_toolBarButton.Create(nullptr, WS_CHILD | WS_VISIBLE | BS_BITMAP | BS_OWNERDRAW, rect,
                                this, launcher::kToolBarButtonCommand)) {
        return;
    }
    m_toolBarButton.SetIndex(0);
    m_toolBarButton.SetBackdrop(&m_sceneBackground, CPoint(rect.left, rect.top));
    m_toolBarButton.SetCaption(launcher::ToolBarButtonText(0), launcher::kToolBarTextColor);
    m_toolBarButton.SetFontFace(AnsiFromUtf8(LauncherTextStrings().Resolve("UIC_STT_FONTNAME")));
}

// sub_44C4A0: four hidden headline rows at spec 5. Each row paints the slice of
// the launcher background under it (sub_444E80), swaps to update_focus.dat while
// hovered and to update_select.dat while selected.
void CBSClientDlg::CreateHeadlineRows() {
    if (m_launchFrame.mode != launcher::ELaunchFrameMode::Article) {
        return;
    }
    for (uint8_t i = 0; i < kHeadlineCount; ++i) {
        const int32_t top = kHeadlineTop + static_cast<int32_t>(i) * kHeadlineStride;
        const CRect rect(kHeadlineLeft, top, kHeadlineLeft + kHeadlineWidth, top + kHeadlineHeight);
        // sub_444BF0: SS_NOTIFY makes the static answer WM_NCHITTEST with
        // HTCLIENT; without it the row is transparent and never sees a click.
        if (!m_headlineRows[i].Create(nullptr, WS_CHILD | SS_LEFT | SS_NOTIFY, rect, this,
                                      kHeadlineRowIdBase + i)) {
            continue;
        }
        CDIB background;
        LoadBackground(background);
        CDIB focus;
        LoadDib(focus, "update_focus.dat");
        CDIB selection;
        LoadDib(selection, "update_select.dat");
        m_headlineRows[i].SetRowIndex(i);
        m_headlineRows[i].SetSliceOrigin(CPoint(rect.left, rect.top));
        m_headlineRows[i].SetImages(std::move(background), std::move(focus), std::move(selection));
        m_headlineRows[i].ShowWindow(SW_HIDE);
    }
}

// sub_44C910: row captions are "%d.%d %s" from the article month/day and title.
// The native loop indexes rows 0..3 only, so extra articles are skipped.
void CBSClientDlg::FillHeadlineRows() {
    if (m_launchFrame.mode != launcher::ELaunchFrameMode::Article) {
        return;
    }
    const std::vector<ArticleEntry>* articles = m_clientNet.GetArticleList();
    if (articles == nullptr) {
        return;
    }
    uint8_t row = 0;
    for (const ArticleEntry& article : *articles) {
        if (row >= kHeadlineCount) {
            break;
        }
        m_headlineRows[row].SetRowText(
            launcher::FormatArticleCaption(article.month, article.day, article.title));
        ++row;
    }
}

// sub_44C6D0: exactly one row carries the selection plate and the article page
// renders that entry's body (sub_44DA10).
void CBSClientDlg::SelectHeadlineRow(uint8_t index) {
    if (m_launchFrame.mode != launcher::ELaunchFrameMode::Article || index >= kHeadlineCount) {
        return;
    }
    for (uint8_t i = 0; i < kHeadlineCount; ++i) {
        m_headlineRows[i].SendMessage(kRowSelectMessage, i == index ? 2 : 0, 0);
    }
    const std::vector<ArticleEntry>* articles = m_clientNet.GetArticleList();
    if (m_articleWindow != nullptr && articles != nullptr && index < articles->size()) {
        m_articleWindow->SetArticle((*articles)[index].body);
    }
}

// sub_434A30: show one page after hiding the current one.
void CBSClientDlg::ShowPage(uint8_t index) {
    if (index >= 4 || m_pages[index] == nullptr) {
        return;
    }
    if (m_pageIndex < 4 && m_pages[m_pageIndex] != nullptr) {
        HidePage();
    }
    m_pages[index]->ShowWindow(SW_SHOW);
    m_pageIndex = index;
}

// sub_434670: hide the active page and mark none selected.
void CBSClientDlg::HidePage() {
    if (m_pageIndex < 4 && m_pages[m_pageIndex] != nullptr) {
        m_pages[m_pageIndex]->ShowWindow(SW_HIDE);
    }
    m_pageIndex = 0;
}

// sub_433750: the whole client area is the window drag handle, except the
// embedded frame.  HTCAPTION turns every click there into a window drag, so a
// clickable picture or a WebView2 player never receives input - and the drag
// loop that follows faults in USER32 (0xC000041D, the fatal user callback).
LRESULT CBSClientDlg::OnNcHitTest(CPoint point) {
    if (m_launchFrame.mode != launcher::ELaunchFrameMode::Article &&
        m_articleWindow != nullptr && m_articleWindow->GetSafeHwnd() != nullptr) {
        CRect frame;
        m_articleWindow->GetWindowRect(&frame);
        if (frame.PtInRect(point)) {
            return HTCLIENT;
        }
    }
    return HTCAPTION;
}

// sub_434550: wheel input belongs to the article page when it exists.
BOOL CBSClientDlg::OnMouseWheel(UINT flags, short delta, CPoint point) {
    if (m_launchFrame.mode == launcher::ELaunchFrameMode::Article && m_articleWindow != nullptr) {
        m_articleWindow->SendMessage(WM_MOUSEWHEEL,
                                     MAKEWPARAM(flags, static_cast<WORD>(delta)),
                                     MAKELPARAM(point.x, point.y));
    }
    return CDialog::OnMouseWheel(flags, delta, point);
}

// 0x46F: page switch request.
LRESULT CBSClientDlg::OnPageShow(WPARAM wParam, LPARAM) {
    ShowPage(static_cast<uint8_t>(wParam));
    return 0;
}

// 0x470: hide the active page (posted by the option page after a commit).
LRESULT CBSClientDlg::OnPageHide(WPARAM, LPARAM) {
    HidePage();
    RefreshAssets();
    return 0;
}

// 0x471: open the article page with the requested entry.
LRESULT CBSClientDlg::OnArticleOpen(WPARAM wParam, LPARAM) {
    if (m_launchFrame.mode != launcher::ELaunchFrameMode::Article) {
        return 0;
    }
    const uint8_t index = static_cast<uint8_t>(wParam);
    if (index < 4) {
        ShowPage(1);
        SelectHeadlineRow(index);
    }
    return 0;
}

// sub_434AD0: the gateway article list fills the headline rows, then the
// article page is shown with its first entry selected. The native review-page
// guard (this+1416) is deliberately absent: sub_434330 only builds that page
// when Launcher\LauncherReview.dat exists, and no shipped archive carries it
// (verify_review_asset.py probes every pk2), so the branch is dead code.
LRESULT CBSClientDlg::OnArticleList(WPARAM, LPARAM) {
    if (m_launchFrame.mode != launcher::ELaunchFrameMode::Article) {
        ShowPage(1);
        return 0;
    }
    FillHeadlineRows();
    const std::vector<ArticleEntry>* articles = m_clientNet.GetArticleList();
    if (articles == nullptr || articles->empty()) {
        return 0;
    }
    ShowPage(1);
    SelectHeadlineRow(0);
    return 0;
}

LRESULT CBSClientDlg::OnConfigCommitted(WPARAM, LPARAM) {
    HidePage();
    RefreshAssets();
    return 0;
}

LRESULT CBSClientDlg::OnGameMessage(WPARAM, LPARAM) {
    // sub_421B50: game packets addressed to the launcher are dropped.
    return 0;
}

LRESULT CBSClientDlg::OnClientNotify(WPARAM wParam, LPARAM lParam) {
    switch (wParam) {
        case 1:
            // sub_437730: the version check passed without a patch. DirectX
            // 9.0b+ shows the start button; anything older reports the error.
            CheckDirectX();
            break;
        case 2: {
            // sub_438540: state 1 before the download manager starts.
            m_patchState = 1;
            ::InvalidateRect(GetSafeHwnd(), nullptr, TRUE);
            m_startButton.ShowWindow(SW_HIDE);
            // Reference lParam is the new version; OnPatchResult passes it into
            // CDownloadMgr::Start as the version the DNINF.dat record is keyed by
            // (BSClientDlg.cpp:1032-1033, DownloadMgr.cpp:140-141).
            m_patchVersion = static_cast<uint32_t>(lParam);
            if (m_downloadWindow == nullptr) {
                m_downloadWindow = new CDownloadWindow(this);
                if (!m_downloadWindow->Create(CDownloadWindow::IDD, this)) {
                    delete m_downloadWindow;
                    m_downloadWindow = nullptr;
                }
            }
            const std::string* gateway = m_clientNet.GetGatewayIpPtr();
            const std::list<DownloadPatchFile*>* files = m_clientNet.GetPatchFileList();
            const std::list<DownloadPatchFile*> noFiles;
            // Begin fills m_receivedFiles with the files the record says already
            // arrived, so the record written at teardown still lists them.
            m_receivedFiles.clear();
            const int started = m_downloadWindow == nullptr
                                    ? -1
                                    : m_downloadWindow->Begin(
                                          gateway != nullptr ? *gateway : std::string(),
                                          m_clientRoot, static_cast<uint32_t>(lParam), m_files,
                                          files != nullptr ? *files : noFiles, m_receivedFiles);
            if (started != 0) {
                char text[128]{};
                std::snprintf(text, sizeof(text),
                              "Download Manager Init Failed with [ error_code = (%d)]", started);
                ::MessageBoxA(nullptr, text, "Silkroad Online", MB_ICONHAND);
            }
            // No RequestShardList here: the internal 0x2F01 step destroys the
            // gateway session, which would abort the patch that just started.
            break;
        }
        case 3:
            ShowLauncherText("UILM_MSG_GATEWAY_NOT_IN_SERVICE", "Silkroad Online",
                             MB_ICONWARNING, "http://");
            break;
        case 4:
            ShowLauncherText("UILM_MSG_DETECTED_ABNORMAL_MODULE", "WARNING", MB_ICONHAND);
            break;
        case 5: {
            const std::string text = LauncherTextStrings().Resolve("UILM_MSG_DETECTED_PATCH_DIABLE");
            const int answer = ::MessageBoxA(nullptr, text.c_str(), "Silkroad Onlone",
                                             MB_YESNO | MB_ICONWARNING);
            if (answer == IDYES) {
                const auto link = m_linkUrls.find(5);
                const intptr_t opened = link == m_linkUrls.end()
                    ? 0
                    : reinterpret_cast<intptr_t>(ShellExecuteA(nullptr, "open",
                                                              link->second.c_str(), nullptr,
                                                              nullptr, SW_SHOWNORMAL));
                if (opened < 32) {
                    ShowLauncherText("UILM_MSG_FAILED_EXECUTE_EXPLORER", "Silkroad Online", MB_OK);
                }
            }
            CloseLauncher();
            break;
        }
        default:
            break;
    }
    return 0;
}

LRESULT CBSClientDlg::OnPatchReset(WPARAM, LPARAM) {
    if (m_downloadWindow != nullptr) {
        m_downloadWindow->Reset();
    }
    // sub_4344D0: sub_43E740, then +1392 = 2 and a full invalidate.
    m_patchState = 2;
    ::InvalidateRect(GetSafeHwnd(), nullptr, TRUE);
    return 0;
}

LRESULT CBSClientDlg::OnPatchProgress(WPARAM, LPARAM lParam) {
    const auto* progress = reinterpret_cast<const ClientNetPatchProgress*>(lParam);
    if (progress == nullptr || progress->currentFile == nullptr || m_downloadWindow == nullptr) {
        return 0;
    }
    // sub_441060 captions the lower gauge with sprintf("%s\\%s", dirPath,
    // fileName); the bare file name hid the patch directory for nested files.
    const std::string caption = std::string(progress->currentFile->dirPath) + "\\" +
                                progress->currentFile->fileName;
    m_downloadWindow->SetProgress(progress->totalFiles, progress->overallPercent, caption,
                                  progress->currentFilePercent);
    return 0;
}

LRESULT CBSClientDlg::OnPatchFile(WPARAM, LPARAM lParam) {
    // sub_440380 files the completed entry into the download window's list.
    // This build builds Replace.pk from the announced patch list instead, so
    // the 0x13F6 caption is the only UI consumer of the current file.
    // The entry is also the resume record's payload: AddReceivedFile
    // (DownloadMgr.cpp:182-194) stores the finished file with the write time it
    // landed with, so a restarted launcher can skip it.
    const auto* file = reinterpret_cast<const DownloadPatchFile*>(lParam);
    if (file != nullptr) {
        launcher::SPatchResumeEntry entry;
        entry.fileId     = file->fileIndex;
        entry.sizeBytes  = file->sizeBytes;
        entry.packedFlag = file->packedFlag;
        entry.dirPath    = file->dirPath;
        entry.fileName   = file->fileName;
        if (launcher::ReceivedFileTime(m_clientRoot, m_files, entry, entry.receivedTime)) {
            m_receivedFiles.remove_if(
                [&file](const launcher::SPatchResumeEntry& known) {
                    return known.fileId == file->fileIndex;
                });
            m_receivedFiles.push_back(std::move(entry));
        }
    }
    return 0;
}

LRESULT CBSClientDlg::OnPatchComplete(WPARAM, LPARAM lParam) {
    // sub_4388A0 calls sub_43F9A0 before it marks the patch pending. The helper
    // needs this manifest to move the loose root-level files out of TempPath;
    // without it every such file is left behind and never reaches the client.
    const std::list<DownloadPatchFile*>* files = m_clientNet.GetPatchFileList();
    if (files != nullptr) {
        // sub_4388A0 discards sub_43F9A0's result; if the write fails the
        // helper finds no manifest and reports the missing TempPath files.
        static_cast<void>(launcher::WriteReplacePackage(m_clientRoot, *files));
    }
    if (m_downloadWindow != nullptr) {
        m_downloadWindow->Complete();
    }
    // sub_4388A0 stores 1 in +0x54c and lParam in +0x550 before the teardown.
    // sub_4375F0 launches Replacer.exe with that version once the launcher
    // exits and its mutex is gone.
    m_restartOnExit  = true;
    m_restartVersion = static_cast<uint32_t>(lParam);
    // sub_437C00: an active session keeps running, otherwise the launcher
    // tears down and exits so the helper can take over.
    if (m_clientNet.GetConnectingFlag() && m_clientNet.RequestCharacterList()) {
        return 0;
    }
    CloseLauncher();
    return 0;
}

LRESULT CBSClientDlg::OnPatchFailed(WPARAM wParam, LPARAM) {
    // sub_437B30 formats UILM_MSG_FAILED_PATCH with the handler's first
    // argument (the 0x13F9 code); lParam is always 0.
    ShowLauncherText("UILM_MSG_FAILED_PATCH", "Silkroad Online", MB_ICONHAND,
                     static_cast<int>(wParam));
    CloseLauncher();
    return 0;
}

LRESULT CBSClientDlg::OnClientShutdown(WPARAM, LPARAM) {
    // 0x13FA: the abort acknowledgement of sub_43E7B0. When the exit button
    // queued a cancel, this is the point the launcher ends — the reference's
    // OnDownloadCanceled runs ReleaseAll + Shutdown and the app quits there.
    // Without a pending exit only the client state is released.
    if (m_exitPending) {
        m_exitPending = false;
        EndDialog(IDCANCEL);
        return 0;
    }
    CloseClient();
    return 0;
}

LRESULT CBSClientDlg::OnGatewaySelect(WPARAM wParam, LPARAM) {
    ShowLauncherText("UILM_MSG_SERVICE_GATEWAY_CONNECT", "Silkroad Online", MB_ICONHAND,
                     static_cast<int>(wParam));
    // sub_437AB0: the retry text carries no placeholder, and a "yes" answer
    // records the client version (field +1388, read back from SV.T) so shutdown
    // can restart the launcher through Replacer.exe instead of retrying here.
    // The helper rewrites SV.T from that argument, so a gate port in this slot
    // would corrupt the version the next launcher start reports.
    const std::string text = LauncherTextStrings().Resolve("UILM_MSG_SERVICE_GATEWAY_SELECT");
    const int answer = ::MessageBoxA(nullptr, text.c_str(), "Silkroad Online", MB_YESNO);
    if (answer == IDYES) {
        m_restartOnExit  = true;
        m_restartVersion = m_clientVersion;
    }
    CloseClient();
    CloseLauncher();
    return 0;
}

bool CBSClientDlg::ReadAssetBytes(const char* name, std::vector<std::byte>& out) const {
    return launcher::ReadAssetBytes(m_clientRoot, m_files, name, out);
}

std::string CBSClientDlg::LinkUrl(uint16_t index) const {
    const auto it = m_linkUrls.find(index);
    return it == m_linkUrls.end() ? std::string() : it->second;
}

bool CBSClientDlg::ReadMediaFile(const std::string& path, std::vector<std::byte>& out) const {
    out.clear();
    if (path.empty()) {
        return false;
    }
    try {
        if (std::filesystem::path(path).is_absolute()) {
            std::ifstream file(path, std::ios::binary | std::ios::ate);
            if (!file) {
                return false;
            }
            const std::streamoff length = file.tellg();
            if (length <= 0) {
                return false;
            }
            out.resize(static_cast<size_t>(length));
            file.seekg(0, std::ios::beg);
            return static_cast<bool>(
                file.read(reinterpret_cast<char*>(out.data()), length));
        }
    } catch (const std::filesystem::filesystem_error&) {
        return false;
    }
    if (!m_files) {
        return false;
    }
    const int32_t handle = m_files->Open(path.c_str(), 0x80000000, 0);
    if (handle < 0) {
        return false;
    }
    const uint32_t size = m_files->GetFileSize(handle, nullptr);
    out.resize(size);
    uint32_t read = 0;
    m_files->Read(handle, out.data(), size, &read);
    m_files->Close(handle);
    out.resize(read);
    return read != 0;
}

launcher::SLaunchFrameConfig CBSClientDlg::LoadLaunchFrameConfig() const {
    std::vector<std::byte> bytes;
    if (ReadMediaFile("resinfo\\iflaunchframe.txt", bytes) && !bytes.empty()) {
        return launcher::ParseLaunchFrameConfig(
            std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    }
    // Servers that do not repack Media.pk2 can drop the file beside the
    // executable instead. The archive entry still wins when both are present.
    std::string loosePath;
    try {
        loosePath = (std::filesystem::path(m_clientRoot) / "Media" / "resinfo" /
                     "iflaunchframe.txt").make_preferred().string();
    } catch (const std::filesystem::filesystem_error&) {
        return {};
    }
    std::vector<std::byte> loose;
    if (!ReadMediaFile(loosePath, loose) || loose.empty()) {
        return {};
    }
    return launcher::ParseLaunchFrameConfig(
        std::string(reinterpret_cast<const char*>(loose.data()), loose.size()));
}

void CBSClientDlg::LoadLauncherAssets() {
    m_assetBytes.clear();
    for (const auto* asset : kLauncherAssets) {
        const std::string path = std::string("Launcher\\") + asset;
        std::vector<std::byte> data;
        if (ReadAssetBytes(asset, data)) {
            m_assetBytes[path] = std::move(data);
        }
    }
    m_randomBackground = launcher::BackgroundVariant();
}

const std::vector<std::byte>* CBSClientDlg::CachedAsset(const char* name) const {
    const std::string path = std::string("Launcher\\") + name;
    const auto it = m_assetBytes.find(path);
    return it == m_assetBytes.end() ? nullptr : &it->second;
}

bool CBSClientDlg::LoadDib(CDIB& target, const char* name) const {
    if (const auto* bytes = CachedAsset(name); bytes != nullptr && !bytes->empty()) {
        return target.LoadFromMemory(bytes->data(), bytes->size());
    }
    std::vector<std::byte> bytes;
    return ReadAssetBytes(name, bytes) && target.LoadFromMemory(bytes.data(), bytes.size());
}

bool CBSClientDlg::LoadBackground(CDIB& target) const {
    const char* name = m_randomBackground == 0 ? "bg_1.dat"
                     : (m_randomBackground == 1 ? "bg_2.dat" : "bg_3.dat");
    return LoadDib(target, name);
}

CRect CBSClientDlg::ButtonRect(int32_t id) const {
    switch (id) {
        case ID_LAUNCHER_START:  return CRect(526, 345, 694, 375);
        case ID_LAUNCHER_HOME:   return CRect(540, 13, 688, 46);
        case ID_LAUNCHER_EXIT:   return CRect(425, 348, 516, 371);
        case ID_LAUNCHER_MOVIE:  return CRect(284, 348, 399, 371);
        case ID_LAUNCHER_OPTION: return CRect(35, 348, 138, 371);
        case ID_LAUNCHER_GUIDE:  return CRect(155, 348, 270, 371);
        default:                 return CRect();
    }
}

bool CBSClientDlg::LoadServerConfig() {
    if (!m_files) {
        return false;
    }
    // BSClientDlg.cpp:409-423 in the reference: LoadDivisionInfo reads the
    // content byte first and loads that client's text table, because the
    // division captions are looked up in it (DIV01, DIV02, ...). The table has
    // to be in place before the entries are named, so the content byte is
    // peeked here and the real parse follows. A missing file leaves the table
    // the app loaded at startup in place.
    uint8_t contentType = 0;
    if (launcher::PeekDivisionContentType(m_files, contentType)) {
        const std::string textPath =
            std::string("server_dep\\") + launcher::ClientContentName(contentType) +
            "\\TextData\\textuisystem.txt";
        LoadLauncherTextStrings(m_files, textPath);
    }
    if (!CDivisionManager::Instance().Load(m_files, "divisioninfo.txt")) {
        // sub_439170 fails first in sub_439AD0 and the launcher reports the
        // connect-IP check, not the client-information text.
        ShowLauncherError("UILM_MSG_FAILED_LOAD_CONNECT_IP");
        return false;
    }
    m_divisionType = CDivisionManager::Instance().Type();
    const size_t divisions = CDivisionManager::Instance().Entries().size();
    m_divisionIndex = divisions == 1 ? 0 : launcher::ReadSavedDivision(
        launcher::DivisionApplicationName(m_divisionType));

    launcher::SClientVersionInfo version;
    launcher::EClientVersionError versionError = launcher::EClientVersionError::None;
    if (!launcher::LoadClientVersionInfo(m_files, version, versionError)) {
        switch (versionError) {
            case launcher::EClientVersionError::VersionFile:
                ShowLauncherError("UILM_MSG_FAILED_LOAD_VERSION");
                break;
            case launcher::EClientVersionError::PortFile:
                ShowLauncherError("UILM_MSG_FAILED_LOAD_CONNECT_PORT");
                break;
            case launcher::EClientVersionError::PortInvalid:
                ShowLauncherError("UILM_MSG_INVALID_CONNECT_PORT");
                break;
            case launcher::EClientVersionError::None:
                break;
        }
        return false;
    }
    m_gatePort = version.gatePort;
    m_clientVersion = version.version;
    m_serviceType = CDivisionManager::Instance().Type();

    // launcher\reflinkurl.txt: { <index>, "<url>" } entries (sub_439170).
    const int32_t handle = m_files->Open("launcher\\reflinkurl.txt", 0x80000000, 0);
    if (handle < 0) {
        return true;
    }
    const uint32_t size = m_files->GetFileSize(handle, nullptr);
    std::string text(size, '\0');
    uint32_t read = 0;
    m_files->Read(handle, text.data(), size, &read);
    m_files->Close(handle);
    text.resize(read);

    size_t pos = 0;
    while ((pos = text.find('{', pos)) != std::string::npos) {
        const size_t comma = text.find(',', pos);
        const size_t quote = text.find('"', pos);
        if (comma == std::string::npos || quote == std::string::npos || quote < comma) {
            ++pos;
            continue;
        }
        const std::string number = text.substr(pos + 1, comma - pos - 1);
        const size_t end = text.find('"', quote + 1);
        if (end == std::string::npos) {
            break;
        }
        const unsigned long index = std::strtoul(number.c_str(), nullptr, 10);
        if (index > 0 && index <= 0xFFFF) {
            m_linkUrls[static_cast<uint16_t>(index)] = text.substr(quote + 1, end - quote - 1);
        }
        pos = end + 1;
    }
    return true;
}

void CBSClientDlg::ShowLauncherError(const char* key) {
    ShowLauncherText(key, "Silkroad Online", MB_ICONHAND);
}

// sub_438CA0 / sub_439000: opens the gateway session for the selected division.
bool CBSClientDlg::ConnectGateway() {
    if (m_divisionIndex == launcher::kNoDivision) {
        return false;
    }
    const auto& entries = CDivisionManager::Instance().Entries();
    if (static_cast<size_t>(m_divisionIndex) >= entries.size()) {
        return false;
    }
    const SDivisionEntry& entry = entries[m_divisionIndex];

    // sub_438330 flattens the division channels into one list node per
    // address; CClientNet walks the list until a session connects.
    std::list<DivisionEntry> divisions = launcher::BuildGatewayCandidates(entry);
    if (divisions.empty()) {
        return false;
    }

    ::SetCurrentDirectoryA(m_clientRoot.c_str());
    m_clientNet.BindWindowHandle(GetSafeHwnd());
    // BSClientDlg.cpp:681-688: the gateway ID starts at 0xFF for every attempt
    // and is only replaced when the network layer reports the gateway that
    // accepted. Leaving a stale value from an earlier attempt would send
    // sro_client a gateway it never connected to.
    m_connectedChannel = launcher::kNoDivision;
    // A patch can write straight into a pk2 archive, so the Media container the
    // launcher keeps open has to be released for the duration of the transfer.
    m_clientNet.SetPatchContainerHook([this](bool release) {
        if (!m_files) {
            return;
        }
        if (release) {
            if (!m_mediaReleased) {
                m_files->CloseContainer();
                m_mediaReleased = true;
            }
        } else if (m_mediaReleased) {
            const std::string media =
                (std::filesystem::path(m_clientRoot) / "Media.pk2").string();
            m_files->OpenContainer(media.c_str(), "169841", 0);
            m_mediaReleased = false;
        }
    });
    // The resume record has to be applied on the network thread: the download
    // session identifies and builds its request list there, which happens before
    // the dialog's `Begin` can run (that waits for 0x13F1 on the UI queue). Doing
    // it in `Begin` left a race in which every recorded file was requested again.
    m_clientNet.SetPatchFileListHook(
        [this](uint32_t version) { ApplyPatchResume(version); });
    const uint32_t clientTag = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(GetSafeHwnd()));
    const uint8_t result = m_clientNet.StartupAndConnect(
        1, clientTag, m_serviceType, "SR_Client", m_clientVersion, divisions,
        &m_connectedChannel, m_gatePort, m_clientRoot.c_str(), 0, false);
    if (result == 0) {
        return true;
    }
    if (result == 9) {
        ShowLauncherText("UILM_MSG_GATEWAY_NOT_IN_SERVICE", "Silkroad Online",
                         MB_ICONWARNING, "http://");
    } else {
        ShowLauncherText("UILM_MSG_FAILED_INIT_NETENGINE", "Silkroad Online", MB_ICONWARNING,
                         static_cast<int>(result), static_cast<int>(::GetLastError()));
    }
    return false;
}

void CBSClientDlg::ApplyPatchResume(uint32_t version) {
    // The reference drops a resumed file from the patch list inside LoadInfo
    // (DownloadMgr.cpp:358-379). Replace.pk is built from this list here, so the
    // entry is flagged instead and the request loop skips it.
    const std::list<DownloadPatchFile*>* files = m_clientNet.GetPatchFileList();
    if (files == nullptr || files->empty() || version == 0) {
        return;
    }
    const std::list<launcher::SPatchResumeEntry> record =
        launcher::LoadResumeRecord(m_clientRoot, version);
    if (record.empty()) {
        return;
    }
    std::list<launcher::SPatchResumePlanInput> announced;
    for (const DownloadPatchFile* file : *files) {
        if (file != nullptr) {
            announced.push_back({file->fileIndex, file->sizeBytes});
        }
    }
    // The file manager belongs to the UI thread, and an unpacked entry never
    // reaches it, so the predicate is given no handle rather than one it must
    // not touch from here.
    const launcher::SPatchResumePlan plan = launcher::PlanPatchResume(
        announced, record,
        [this](const launcher::SPatchResumeEntry& entry) {
            return launcher::ResumeEntryStillValid(m_clientRoot, nullptr, entry);
        });
    for (DownloadPatchFile* file : *files) {
        if (file == nullptr) {
            continue;
        }
        const auto known = std::find_if(
            plan.received.begin(), plan.received.end(),
            [file](const launcher::SPatchResumeEntry& entry) {
                return entry.fileId == file->fileIndex;
            });
        if (known != plan.received.end()) {
            file->alreadyReceived = 1;
        }
    }
}

void CBSClientDlg::WritePatchResumeRecord() {
    // SaveInfo (DownloadMgr.cpp:275-279) runs at teardown and deletes the record
    // once every announced file arrived; SaveResumeRecord deletes it for an
    // empty list. A run that never saw a patch notification must leave an
    // existing record alone — the reference's m_strInfoFile is still empty
    // then, so DeleteInfoFile returns before touching the disk
    // (DownloadMgr.cpp:241-246).
    if (m_patchVersion == 0) {
        return;
    }
    if (m_restartOnExit) {
        static_cast<void>(launcher::SaveResumeRecord(m_clientRoot, m_patchVersion, {}));
    } else {
        static_cast<void>(launcher::SaveResumeRecord(m_clientRoot, m_patchVersion,
                                                     m_receivedFiles));
    }
}

// sub_4375F0: releases the launcher timers, child windows and engine.
void CBSClientDlg::CloseClient() {
    KillTimer(kLauncherTimer);
    m_pages[1] = nullptr;
    m_pages[2] = nullptr;
    m_pages[3] = nullptr;
    if (m_downloadWindow != nullptr) {
        m_downloadWindow->DestroyWindow();
        delete m_downloadWindow;
        m_downloadWindow = nullptr;
    }
    if (m_configWindow != nullptr) {
        m_configWindow->DestroyWindow();
        delete m_configWindow;
        m_configWindow = nullptr;
    }
    if (m_articleWindow != nullptr) {
        m_articleWindow->DestroyWindow();
        delete m_articleWindow;
        m_articleWindow = nullptr;
    }
    if (m_divisionWindow != nullptr) {
        m_divisionWindow->DestroyWindow();
        delete m_divisionWindow;
        m_divisionWindow = nullptr;
    }
    m_clientNet.Shutdown();
}

// sub_437C40: teardown followed by the launcher exit.
void CBSClientDlg::CloseLauncher() {
    CloseClient();
    EndDialog(IDABORT);
}

bool CBSClientDlg::DetectOtherClient() {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return false;
    }
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    const DWORD self = GetCurrentProcessId();
    bool ok = true;
    BOOL more = Process32FirstW(snapshot, &entry);
    while (more) {
        if (entry.th32ProcessID != self && entry.th32ProcessID != 0 &&
            _wcsicmp(entry.szExeFile, L"Silkroad.exe") == 0) {
            HANDLE process = OpenProcess(PROCESS_ALL_ACCESS, FALSE, entry.th32ProcessID);
            if (process) {
                DWORD exitCode = 0;
                GetExitCodeProcess(process, &exitCode);
                ok = TerminateProcess(process, exitCode) != FALSE;
                CloseHandle(process);
            }
        }
        more = Process32NextW(snapshot, &entry);
    }
    CloseHandle(snapshot);
    return ok;
}

bool CBSClientDlg::LaunchClient(uint32_t& lastError) {
    lastError = 0;
    char modulePath[MAX_PATH]{};
    GetModuleFileNameA(nullptr, modulePath, MAX_PATH);
    std::filesystem::path exe = std::filesystem::path(modulePath).parent_path() / "sro_client.exe";
    char hwndBuffer[32]{};
    std::snprintf(hwndBuffer, sizeof(hwndBuffer), "%llu",
                  static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(GetSafeHwnd())));
    // sub_4351D0: "<dir>\sro_client.exe <hwnd> /<divisiontype> <division> <gateway>".
    // BSClientDlg.cpp:920-921 in the reference passes the gateway ID the network
    // layer reported for the session that accepted; 0xFF means none was picked,
    // which is exactly what the reference starts the value at (line 681).
    const std::string args = exe.string() + " " + hwndBuffer + " /" +
                             std::to_string(m_divisionType) + " " +
                             std::to_string(m_divisionIndex) + " " +
                             std::to_string(m_connectedChannel);
    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    std::vector<char> mutableArgs(args.begin(), args.end());
    mutableArgs.push_back('\0');
    const BOOL created = CreateProcessA(exe.string().c_str(), mutableArgs.data(), nullptr, nullptr,
                                        FALSE, 0, nullptr, nullptr, &startup, &process);
    if (!created) {
        lastError = ::GetLastError();
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

void CBSClientDlg::RefreshAssets() {
    Invalidate();
    for (CWnd* child : {static_cast<CWnd*>(&m_startButton), static_cast<CWnd*>(&m_toolbarButtons[0]),
                        static_cast<CWnd*>(&m_toolbarButtons[1]), static_cast<CWnd*>(&m_toolbarButtons[2]),
                        static_cast<CWnd*>(&m_toolbarButtons[3]), static_cast<CWnd*>(&m_toolbarButtons[4])}) {
        child->Invalidate();
    }
}


void CBSClientDlg::ConfigureButtons() {
    struct ButtonSpec {
        int32_t id;
        const char* asset;
        int32_t slot;
    };
    // sub_4346C0 picks the HOME strip from byte_4BAF66, the same rand()%3 the
    // constructor stores for the scene background.
    const char* homepage = m_randomBackground == 0 ? "homepage_1.dat"
                         : (m_randomBackground == 1 ? "homepage_2.dat" : "homepage_3.dat");
    const std::array<ButtonSpec, 6> specs = {{
        {ID_LAUNCHER_OPTION, "option.dat", 0},
        {ID_LAUNCHER_GUIDE,  "guide.dat",  1},
        {ID_LAUNCHER_MOVIE,  "movie.dat",  2},
        {ID_LAUNCHER_EXIT,   "exit.dat",   3},
        {ID_LAUNCHER_HOME,   homepage,     4},
        {ID_LAUNCHER_START,  "start.dat",  5},
    }};
    for (const auto& spec : specs) {
        const auto* bytes = CachedAsset(spec.asset);
        CDlgHoverButton& button = spec.slot == 5 ? m_startButton : m_toolbarButtons[spec.slot];
        if (bytes != nullptr) {
            CDIB normal, focus, pressed;
            normal.LoadFrameFromMemory(bytes->data(), bytes->size(), 0, 3);
            focus.LoadFrameFromMemory(bytes->data(), bytes->size(), 1, 3);
            pressed.LoadFrameFromMemory(bytes->data(), bytes->size(), 2, 3);
            button.SetImages(std::move(normal), std::move(focus), std::move(pressed));
        }
        CRect rect = ButtonRect(spec.id);
        if (!rect.IsRectEmpty()) {
            button.MoveWindow(rect);
        }
        // sub_4346C0 hides only the START button; HOME stays visible.
        button.ShowWindow(SW_SHOW);
    }
}

BEGIN_MESSAGE_MAP(CBSClientDlg, CDialog)
    ON_WM_CREATE()
    ON_WM_DESTROY()
    ON_WM_ERASEBKGND()
    ON_WM_QUERYDRAGICON()
    ON_WM_TIMER()
    ON_WM_CLOSE()
    ON_WM_NCHITTEST()
    ON_WM_MOUSEWHEEL()
    ON_BN_CLICKED(ID_LAUNCHER_START, &CBSClientDlg::OnStart)
    ON_BN_CLICKED(ID_LAUNCHER_OPTION, &CBSClientDlg::OnOption)
    ON_BN_CLICKED(ID_LAUNCHER_HOME, &CBSClientDlg::OnHomePage)
    ON_BN_CLICKED(ID_LAUNCHER_GUIDE, &CBSClientDlg::OnGuide)
    ON_BN_CLICKED(ID_LAUNCHER_MOVIE, &CBSClientDlg::OnMovie)
    ON_BN_CLICKED(ID_LAUNCHER_EXIT, &CBSClientDlg::OnExit)
    // ToolBarManager.cpp:53 creates the bar button with control id 0.
    ON_BN_CLICKED(launcher::kToolBarButtonCommand, &CBSClientDlg::OnToolBarButton)
    ON_MESSAGE(0x13F0, &CBSClientDlg::OnGameMessage)
    ON_MESSAGE(0x13F1, &CBSClientDlg::OnClientNotify)
    ON_MESSAGE(0x13F4, &CBSClientDlg::OnArticleList)
    ON_MESSAGE(0x13F5, &CBSClientDlg::OnPatchReset)
    ON_MESSAGE(0x13F6, &CBSClientDlg::OnPatchProgress)
    ON_MESSAGE(0x13F7, &CBSClientDlg::OnPatchFile)
    ON_MESSAGE(0x13F8, &CBSClientDlg::OnPatchComplete)
    ON_MESSAGE(0x13F9, &CBSClientDlg::OnPatchFailed)
    ON_MESSAGE(0x13FA, &CBSClientDlg::OnClientShutdown)
    ON_MESSAGE(0x13FB, &CBSClientDlg::OnGatewaySelect)
    ON_MESSAGE(0x470, &CBSClientDlg::OnConfigCommitted)
    ON_MESSAGE(0x46F, &CBSClientDlg::OnPageShow)
    ON_MESSAGE(0x471, &CBSClientDlg::OnArticleOpen)
    ON_MESSAGE(0x7E8, &CBSClientDlg::OnDivisionClosed)
END_MESSAGE_MAP()
