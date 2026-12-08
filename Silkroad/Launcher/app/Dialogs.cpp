// Native File: Silkroad/Launcher/app/Dialogs.cpp
// Message-map handlers recovered from AFX_MSGMAP tables:
//   CAgreement:          0x00432040 (1028), 0x00432080 (1027)
//   CConfigWindow:       0x0043A2D0, 0x0043A320, 0x0043D2E0 (1009), 0x0043A480
//   CDivisionWindow:     0x00452860, 0x004528B0, 0x00452820, 0x004542A0, 0x00453CF0, 0x00453DA0
//   CDownloadWindow:     0x00440E10, 0x00440DC0
//   CArticleWindow:      0x0044CE70, 0x0044D2A0, 0x0044CE20, 0x0044D040, 0x0044D180, 0x004338E0
//   CDlgSelectHomePage:  0x0043E640 (1024), 0x0043E660 (1025), 0x0043E400 (init)

#include "Dialogs.h"

#include "BSClientDlg.h"
#include "WebView2Host.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace {

constexpr UINT kConfigCommitMessage = 0x470;

// Native control IDs taken from the CreateWindow calls in sub_43BFA0 and the
// DDX_Control binding for the OK button (0x3F1). The 11xx numbers are layout
// spec ids only and are never used as control ids.
constexpr int kIdSoundOn = 1;
constexpr int kIdSoundOff = 2;
constexpr int kIdResolution = 3;
constexpr int kIdGraphic2 = 5;
constexpr int kIdLanguage = 6;
constexpr int kIdGraphic1Check = 7;
constexpr int kIdGraphic2Check = 8;
constexpr int kIdBrightness = 9;
constexpr int kIdGraphic1 = 10;
constexpr int kIdOk = 1009;

// Spec IDs from launcher\refresources.txt, resolved through the native
// position table (sub_448A00). Native code subtracts 100 from every spec Y.
constexpr int kSpecOffsetY = 100;

struct SSpecRect {
    int left;
    int top;
    int width;
    int height;
};

// Combo spec heights are the dropped-list extents from refresources.txt; the
// closed height is derived by the combo from the control font.
constexpr SSpecRect kSpecResolutionCombo{32, 150, 112, 220};
constexpr SSpecRect kSpecBrightnessCombo{182, 150, 112, 120};
constexpr SSpecRect kSpecGraphic1Check{32, 182, 20, 20};
constexpr SSpecRect kSpecGraphic2Check{182, 182, 20, 20};
constexpr SSpecRect kSpecGraphic1Combo{32, 204, 112, 120};
constexpr SSpecRect kSpecGraphic2Combo{182, 204, 112, 120};
constexpr SSpecRect kSpecLanguageCombo{32, 254, 112, 20};
constexpr SSpecRect kSpecSoundOn{182, 257, 20, 20};
constexpr SSpecRect kSpecSoundOff{242, 257, 20, 20};
constexpr SSpecRect kSpecOkButton{146, 291, 56, 29};

// Download progress strip: spec 2 window rect plus the two gauge rects
// (spec 7 percentage, spec 8 current file) created by sub_440B80.
constexpr SSpecRect kSpecDownloadWindow{0, 376, 700, 43};
// Article viewer geometry: spec 3 (page), spec 4 (scroll column), spec 3004
// (caption bar) from launcher\refresources.txt. The text box keeps the native
// 10 px left inset, starts below the caption, and stops at the scroll column.
constexpr SSpecRect kSpecArticlePage{15, 99, 332, 231};
constexpr SSpecRect kSpecArticleScroll{313, 23, 18, 194};
constexpr UINT kIdArticleScroll = 1005;
constexpr SSpecRect kSpecArticleCaption{0, 0, 332, 23};
constexpr int32_t kArticleTextLeft = 10;
constexpr int32_t kArticleTextTop = 30;
constexpr int32_t kArticleTextRight = 313;
constexpr int32_t kArticleTextBottom = 231;

constexpr SSpecRect kSpecGaugePercent{6, 6, 688, 13};
constexpr SSpecRect kSpecGaugeFile{6, 24, 688, 13};
constexpr UINT kIdProgressPercent = 145;
constexpr UINT kIdProgressFile = 146;

// CDivisionWindow geometry from spec 9/10/11 in launcher\refresources.txt and
// the row metrics used by sub_4543A0 / sub_442330.
constexpr int kDivisionWindowWidth = 274;
constexpr int kDivisionWindowHeight = 121;
constexpr int kDivisionListLeft = 3;
constexpr int kDivisionListTop = 50;
constexpr int kDivisionListWidth = 252;
constexpr int kDivisionRowHeight = 24;
constexpr int kDivisionRowSourceStep = 21;
constexpr UINT_PTR kDivisionTimer = 1;
constexpr UINT kDivisionTimerPeriodMs = 0x2710;
constexpr UINT kDivisionCloseMessage = 0x7E8;
constexpr int kDivisionRowIdBase = 2000;

constexpr SSpecRect kSpecLabelResolution{33, 136, 129, 14};constexpr SSpecRect kSpecLabelBrightness{183, 136, 129, 14};
constexpr SSpecRect kSpecLabelGraphic1{55, 187, 129, 14};
constexpr SSpecRect kSpecLabelGraphic2{205, 187, 129, 14};
constexpr SSpecRect kSpecLabelLanguage{33, 239, 129, 14};
constexpr SSpecRect kSpecLabelSound{184, 240, 129, 14};
constexpr SSpecRect kSpecLabelTurnOn{207, 262, 32, 14};
constexpr SSpecRect kSpecLabelTurnOff{267, 262, 32, 14};

CRect ToClientRect(const SSpecRect& spec) {
    return CRect(spec.left, spec.top - kSpecOffsetY,
                 spec.left + spec.width, spec.top - kSpecOffsetY + spec.height);
}

const std::vector<std::string>& Resolutions() {
    static const std::vector<std::string> values = {
        "800  * 600", "1024 * 768", "1152 * 864", "1280 * 1024", "1600 * 1200",
        "1280 * 768", "1440 * 900", "1600 * 900", "1680 * 1050", "1920 * 1080", "1920 * 1200",
    };
    return values;
}

// Native builds are MBCS: every caption reaches GDI and the combo boxes as
// CP_ACP bytes. The text table is decoded to UTF-8 here, so fold it back.
std::string ToAnsi(const std::string& utf8) {
    if (utf8.empty()) {
        return utf8;
    }
    const int wideLength = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(),
                                               static_cast<int>(utf8.size()), nullptr, 0);
    if (wideLength <= 0) {
        return utf8;
    }
    std::wstring wide(static_cast<size_t>(wideLength), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()),
                        wide.data(), wideLength);
    const int ansiLength = WideCharToMultiByte(CP_ACP, 0, wide.c_str(), wideLength,
                                               nullptr, 0, nullptr, nullptr);
    if (ansiLength <= 0) {
        return utf8;
    }
    std::string ansi(static_cast<size_t>(ansiLength), '\0');
    WideCharToMultiByte(CP_ACP, 0, wide.c_str(), wideLength, ansi.data(), ansiLength,
                        nullptr, nullptr);
    return ansi;
}

std::string Text(const char* key) {
    return ToAnsi(LauncherTextStrings().Resolve(key));
}

std::vector<std::string> GraphicQualities() {
    return {Text("UIIT_STT_LOW"), Text("UIIT_STT_MIDDLE"), Text("UIIT_STT_HIGH"),
            Text("UIIT_STT_GRAPHIC_QUALITY_CONTROL_WAR"),
            Text("UILM_TEXT_CONFIG_GRAPHIC_USER_DEF")};
}

std::vector<std::string> BrightnessLevels() {
    return {Text("UILM_TEXT_BRIGHT_FIRST"), Text("UILM_TEXT_BRIGHT_SECOND"),
            Text("UILM_TEXT_BRIGHT_THIRD"), Text("UILM_TEXT_BRIGHT_FORTH"),
            Text("UILM_TEXT_BRIGHT_FIFTH")};
}

bool ReadAsset(IFileManager* files, const char* name, std::vector<std::byte>& out) {
    if (CBSClientDlg* launcher = CBSClientDlg::Instance()) {
        if (launcher->ReadAssetBytes(name, out)) {
            return true;
        }
    }
    if (!files) {
        return false;
    }
    const std::string path = std::string("Launcher\\") + name;
    const int32_t handle = files->Open(path.c_str(), 0x80000000, 0);
    if (handle < 0) {
        return false;
    }
    const uint32_t size = files->GetFileSize(handle, nullptr);
    out.resize(size);
    uint32_t read = 0;
    files->Read(handle, out.data(), size, &read);
    files->Close(handle);
    out.resize(read);
    return read != 0;
}

bool LoadAsset(IFileManager* files, const char* name, CDIB& target) {
    std::vector<std::byte> bytes;
    return ReadAsset(files, name, bytes) && target.LoadFromMemory(bytes.data(), bytes.size());
}

bool LoadFrameAsset(IFileManager* files, const char* name, CDIB& target, uint32_t frame, uint32_t frames) {
    std::vector<std::byte> bytes;
    return ReadAsset(files, name, bytes) &&
           target.LoadFrameFromMemory(bytes.data(), bytes.size(), frame, frames);
}

// Native sub_438DB0 preloads bitmap_g.dat and gauge.dat and sub_437030 serves
// them from that path-keyed cache. CDownloadWindow appears while the patch
// rewrites the pack, so it must not read them through IFileManager again.
bool LoadCachedAsset(IFileManager* files, const char* name, CDIB& target) {
    if (CBSClientDlg* launcher = CBSClientDlg::Instance()) {
        const auto* bytes = launcher->CachedAsset(name);
        if (bytes != nullptr && !bytes->empty() &&
            target.LoadFromMemory(bytes->data(), bytes->size())) {
            return true;
        }
    }
    return LoadAsset(files, name, target);
}

void AddStrings(CImgComboBox& combo, const std::vector<std::string>& values) {
    for (const auto& value : values) {
        ::SendMessageA(combo.GetSafeHwnd(), CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(value.c_str()));
    }
}

} // namespace

void CAgreement::DoDataExchange(CDataExchange* dx) {
    CDialog::DoDataExchange(dx);
}

bool CAgreement::LoadAgreementText(IFileManager* files, std::string& out) {
    out.clear();
    if (!files) {
        return false;
    }
    // Agreement.cpp:86: the reference opens "config\\agreement.txt" inside the
    // archive it was handed. The path is a plain ANSI name, not a Launcher\
    // asset, so it is opened exactly as written.
    const int32_t handle = files->Open("config\\agreement.txt", 0x80000000, 0);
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
    // ConvertUnicodeText (Agreement.cpp:69-78) treats the file as UTF-16LE and
    // skips the two BOM bytes by starting one character in. It converts to the
    // ANSI code page; this build draws through CHTMLDrawer, which parses UTF-8,
    // so the conversion targets UTF-8 and the BOM is skipped the same way.
    if (bytes[0] == static_cast<char>(0xFF) && bytes[1] == static_cast<char>(0xFE)) {
        std::wstring text((bytes.size() - 2) / sizeof(wchar_t), L'\0');
        std::memcpy(text.data(), bytes.data() + 2, text.size() * sizeof(wchar_t));
        const int length = ::WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                                 static_cast<int>(text.size()),
                                                 nullptr, 0, nullptr, nullptr);
        if (length <= 0) {
            return false;
        }
        out.resize(static_cast<size_t>(length));
        ::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                              out.data(), length, nullptr, nullptr);
        return true;
    }
    out.assign(bytes.begin(), bytes.end());
    return true;
}

BOOL CAgreement::OnInitDialog() {
    CDialog::OnInitDialog();
    static_cast<void>(LoadAgreementText(m_files, m_agreementText));
    m_drawer.Parse(m_agreementText);
    m_drawer.Layout(260);
    // Agreement.cpp:56-65: both check boxes start clear and the OK button starts
    // disabled until one of them is pressed.
    m_agreed = false;
    SyncCheckBoxes(false);
    if (CWnd* ok = GetDlgItem(IDC_AGREE_OK)) {
        ok->EnableWindow(FALSE);
    }
    return TRUE;
}

BOOL CAgreement::OnCmdMsg(UINT code, int id, void* extra, AFX_CMDHANDLERINFO* handler) {
    return CDialog::OnCmdMsg(code, id, extra, handler);
}

BOOL CAgreement::PreTranslateMessage(MSG* msg) {
    // Agreement.cpp:51 uses the same Escape swallow as the main dialog; the
    // disagree button is the only way out.
    if (msg->message == WM_KEYDOWN && msg->wParam == VK_ESCAPE) {
        return TRUE;
    }
    return CDialog::PreTranslateMessage(msg);
}

void CAgreement::OnAgreed() {
    // IDC_AGREE (1027). Agreement.cpp:42-49.
    m_agreed = true;
    SyncCheckBoxes(true);
    if (CWnd* ok = GetDlgItem(IDC_AGREE_OK)) {
        ok->EnableWindow(TRUE);
    }
}

void CAgreement::OnDeclined() {
    // IDC_DISAGREE (1028) clears the agree box, as the reference's
    // OnBnClickedDisagree does; the run only continues on an accepted gate.
    m_agreed = false;
    SyncCheckBoxes(false);
    if (CWnd* ok = GetDlgItem(IDC_AGREE_OK)) {
        ok->EnableWindow(TRUE);
    }
}

void CAgreement::SyncCheckBoxes(bool agreed) {
    // Agreement.cpp:33-49: pressing one box *clears* the other; it never sets it.
    // Starting from clear therefore leaves both clear until the user acts.
    if (CWnd* agree = GetDlgItem(IDC_AGREE_CHECK)) {
        agree->SendMessage(BM_SETCHECK, agreed ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    if (CWnd* disagree = GetDlgItem(IDC_AGREE_DECLINE)) {
        disagree->SendMessage(BM_SETCHECK, BST_UNCHECKED, 0);
    }
}

void CAgreement::OnOK() {
    // Agreement.cpp:61: the launcher only continues when the dialog returns IDOK
    // *and* the agree box is checked. Without this the OK button would accept a
    // gate the user never agreed to.
    if (!m_agreed) {
        return;
    }
    CDialog::OnOK();
}

int CAgreement::OnCreate(LPCREATESTRUCT create) {
    return CDialog::OnCreate(create);
}

void CAgreement::OnPaint() {
    CPaintDC dc(this);
    CRect rect;
    GetClientRect(&rect);
    m_drawer.Draw(dc, rect);
}

BEGIN_MESSAGE_MAP(CAgreement, CDialog)
    ON_BN_CLICKED(IDC_AGREE_CHECK, &CAgreement::OnAgreed)
    ON_BN_CLICKED(IDC_AGREE_DECLINE, &CAgreement::OnDeclined)
    ON_WM_CREATE()
    ON_WM_PAINT()
END_MESSAGE_MAP()

CConfigWindow::~CConfigWindow() = default;

void CConfigWindow::DoDataExchange(CDataExchange* dx) {
    CDialog::DoDataExchange(dx);
}

BOOL CConfigWindow::OnInitDialog() {
    CDialog::OnInitDialog();
    MoveWindow(15, 99, 332, 231, FALSE);

    const std::string fontName = Text("UIC_STT_FONTNAME");
    m_font.CreateFontA(12, 6, 0, 0, 400, 0, 0, 0, 1, 0, 0, 0, 2, fontName.c_str());

    if (!LoadLauncherConfig(m_config)) {
        // ConfigWindow.cpp:227-236 (Init): a failed read sets the dirty flag and
        // writes the defaults, so the client finds a usable silkcfg.dat on a
        // first run instead of whatever it had before.
        m_config.changed = 1;
        SaveLauncherConfig(m_config);
    }
    CreateControls();
    // ConfigWindow.cpp:390-405: the language combo is built after the other four
    // and only for the Global service with a readable manylanguage.txt.
    LoadLanguages();
    DrawCachedBackground();
    SyncControls();
    return TRUE;
}

BOOL CConfigWindow::OnEraseBkgnd(CDC*) {
    return TRUE;
}

BOOL CConfigWindow::PreTranslateMessage(MSG* msg) {
    // Escape is swallowed here too; the page closes through its OK button.
    if (msg->message == WM_KEYDOWN && msg->wParam == VK_ESCAPE) {
        return TRUE;
    }
    return CDialog::PreTranslateMessage(msg);
}

void CConfigWindow::CreateControls() {
    // sub_43BFA0 creates every control at runtime; native IDD 156 has no template controls.
    // Control IDs come from the CreateWindow calls themselves (1,2,3,5,6,7,8,9,10);
    // the spec ids 1100-1109 only select the layout rect. The OK button is the
    // dialog member bound by DDX_Control to 0x3F1 = 1009.
    CDIB okNormal, okFocus, okPressed;
    LoadFrameAsset(m_files, "ok.dat", okNormal, 0, 3);
    LoadFrameAsset(m_files, "ok.dat", okFocus, 1, 3);
    LoadFrameAsset(m_files, "ok.dat", okPressed, 2, 3);
    // sub_442B40: the template's id-1009 button is subclassed in place and moved
    // onto the native spec rect, not recreated. The template item is the dialog's
    // only control.
    if (!m_ok.SubclassDlgItem(kIdOk, this)) {
        m_ok.Create(_T(""), WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                    ToClientRect(kSpecOkButton), this, kIdOk);
    }
    if (m_ok.GetSafeHwnd() != nullptr) {
        m_ok.MoveWindow(ToClientRect(kSpecOkButton), FALSE);
    }
    m_ok.SetImages(std::move(okNormal), std::move(okFocus), std::move(okPressed));

    // soundbox.dat is 40x20 = two 20x20 frames: frame 0 unchecked, frame 1 checked.
    CDIB boxOff, boxOn;
    LoadFrameAsset(m_files, "soundbox.dat", boxOff, 0, 2);
    LoadFrameAsset(m_files, "soundbox.dat", boxOn, 1, 2);
    m_soundOn.Create(_T(""), WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, ToClientRect(kSpecSoundOn), this, kIdSoundOn);
    m_soundOff.Create(_T(""), WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, ToClientRect(kSpecSoundOff), this, kIdSoundOff);
    m_graphic1Check.Create(_T(""), WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, ToClientRect(kSpecGraphic1Check), this, kIdGraphic1Check);
    m_graphic2Check.Create(_T(""), WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, ToClientRect(kSpecGraphic2Check), this, kIdGraphic2Check);
    CDIB boxOff2, boxOn2, boxOff3, boxOn3, boxOff4, boxOn4;
    LoadFrameAsset(m_files, "soundbox.dat", boxOff2, 0, 2);
    LoadFrameAsset(m_files, "soundbox.dat", boxOn2, 1, 2);
    LoadFrameAsset(m_files, "soundbox.dat", boxOff3, 0, 2);
    LoadFrameAsset(m_files, "soundbox.dat", boxOn3, 1, 2);
    LoadFrameAsset(m_files, "soundbox.dat", boxOff4, 0, 2);
    LoadFrameAsset(m_files, "soundbox.dat", boxOn4, 1, 2);
    m_soundOn.SetImages(std::move(boxOff), std::move(boxOn));
    m_soundOff.SetImages(std::move(boxOff2), std::move(boxOn2));
    m_graphic1Check.SetImages(std::move(boxOff3), std::move(boxOn3));
    m_graphic2Check.SetImages(std::move(boxOff4), std::move(boxOn4));

    // sub_442170: sound 1/2 and graphic 7/8 are exclusive pairs.
    m_soundOn.SetPartner(&m_soundOff);
    m_soundOff.SetPartner(&m_soundOn);
    m_graphic1Check.SetPartner(&m_graphic2Check);
    m_graphic2Check.SetPartner(&m_graphic1Check);

    CDIB comboResolution, comboBrightness, comboGraphic1, comboGraphic2;
    LoadAsset(m_files, "config_box.dat", comboResolution);
    LoadAsset(m_files, "config_box.dat", comboBrightness);
    LoadAsset(m_files, "config_box.dat", comboGraphic1);
    LoadAsset(m_files, "config_box.dat", comboGraphic2);

    // Native style constant in sub_43BFA0 is 0x50200003: WS_CHILD | WS_VISIBLE |
    // WS_VSCROLL | CBS_DROPDOWNLIST. Adding CBS_OWNERDRAWFIXED would drop
    // CBS_HASSTRINGS and make CB_ADDSTRING store the LPARAM as item data.
    const DWORD comboStyle = WS_CHILD | WS_VISIBLE | WS_VSCROLL | CBS_DROPDOWNLIST;

    m_resolution.Create(comboStyle, ToClientRect(kSpecResolutionCombo), this, kIdResolution);
    m_resolution.SetImages(std::move(comboResolution));
    m_resolution.SetFontObject(&m_font);
    AddStrings(m_resolution, Resolutions());

    m_brightness.Create(comboStyle, ToClientRect(kSpecBrightnessCombo), this, kIdBrightness);
    m_brightness.SetImages(std::move(comboBrightness));
    m_brightness.SetFontObject(&m_font);
    AddStrings(m_brightness, BrightnessLevels());

    m_graphic1.Create(comboStyle, ToClientRect(kSpecGraphic1Combo), this, kIdGraphic1);
    m_graphic1.SetImages(std::move(comboGraphic1));
    m_graphic1.SetFontObject(&m_font);
    AddStrings(m_graphic1, GraphicQualities());

    m_graphic2.Create(comboStyle, ToClientRect(kSpecGraphic2Combo), this, kIdGraphic2);
    m_graphic2.SetImages(std::move(comboGraphic2));
    m_graphic2.SetFontObject(&m_font);
    AddStrings(m_graphic2, GraphicQualities());

    // sub_4436E0: every combo loads config_box.dat plus the same
    // new_scroll_down.dat arrow strip and slices it into three state frames.
    std::vector<std::byte> arrowBytes;
    if (ReadAsset(m_files, "new_scroll_down.dat", arrowBytes)) {
        for (CImgComboBox* combo : {&m_resolution, &m_brightness, &m_graphic1, &m_graphic2}) {
            CDIB normal, pressed, focus;
            if (normal.LoadVerticalFrameFromMemory(arrowBytes.data(), arrowBytes.size(), 0, 3) &&
                pressed.LoadVerticalFrameFromMemory(arrowBytes.data(), arrowBytes.size(), 1, 3) &&
                focus.LoadVerticalFrameFromMemory(arrowBytes.data(), arrowBytes.size(), 2, 3)) {
                combo->SetArrow(std::move(normal), std::move(pressed), std::move(focus));
            }
        }
    }

    // The page reuses the launcher bitmap; give each alpha-capable control the
    // same slice so it can repaint a clean backdrop before blending.
    if (m_background != nullptr && m_background->Bitmap()) {
        const auto attachBackdrop = [this](auto& control) {
            CRect rect;
            control.GetWindowRect(&rect);
            ScreenToClient(&rect);
            control.SetBackdrop(m_background,
                                CPoint(m_backgroundOrigin.x + rect.left,
                                       m_backgroundOrigin.y + rect.top));
        };
        attachBackdrop(m_ok);
        attachBackdrop(m_soundOn);
        attachBackdrop(m_soundOff);
        attachBackdrop(m_graphic1Check);
        attachBackdrop(m_graphic2Check);
        attachBackdrop(m_resolution);
        attachBackdrop(m_brightness);
        attachBackdrop(m_graphic1);
        attachBackdrop(m_graphic2);
    }
}

void CConfigWindow::DrawCachedBackground() {
    CRect client;
    GetClientRect(&client);
    if (client.IsRectEmpty()) {
        return;
    }

    HDC screen = ::GetDC(m_hWnd);
    if (!screen) {
        return;
    }
    m_cacheDc = ::CreateCompatibleDC(screen);
    m_cacheBitmap = ::CreateCompatibleBitmap(screen, client.Width(), client.Height());
    ::ReleaseDC(m_hWnd, screen);
    if (!m_cacheDc || !m_cacheBitmap) {
        if (m_cacheDc) {
            ::DeleteDC(m_cacheDc);
            m_cacheDc = nullptr;
        }
        if (m_cacheBitmap) {
            ::DeleteObject(m_cacheBitmap);
            m_cacheBitmap = nullptr;
        }
        return;
    }
    m_cacheOldBitmap = ::SelectObject(m_cacheDc, m_cacheBitmap);

    // sub_43A780: the config page reuses the launcher background at the
    // window's own position inside the 700x419 main window. PatBlt first so a
    // transparent PNG still composites over a defined colour.
    ::PatBlt(m_cacheDc, 0, 0, client.Width(), client.Height(), BLACKNESS);
    if (m_background != nullptr && m_background->Bitmap()) {
        m_background->DrawPart(m_cacheDc, 0, 0, client.Width(), client.Height(),
                               m_backgroundOrigin.x, m_backgroundOrigin.y,
                               client.Width(), client.Height());
    }

    // sub_43A780 also blits window_option.dat at spec 3004 within spec 6.
    CDIB caption;
    if (LoadAsset(m_files, "window_option.dat", caption) && caption.Bitmap()) {
        caption.Draw(m_cacheDc, 0, 0, caption.Width(), caption.Height());
    }

    ::SetBkMode(m_cacheDc, TRANSPARENT);
    ::SetTextColor(m_cacheDc, RGB(255, 255, 255));
    HGDIOBJ oldFont = m_font.GetSafeHandle()
                          ? ::SelectObject(m_cacheDc, m_font.GetSafeHandle()) : nullptr;
    const auto label = [this](const char* key, const SSpecRect& spec) {
        const std::string value = Text(key);
        CRect line = ToClientRect(spec);
        // sub_43AB30 draws with flags 0 (DT_LEFT | DT_TOP); DT_VCENTER would
        // push the glyphs one pixel down inside the 14 px spec rect.
        ::DrawTextA(m_cacheDc, value.c_str(), static_cast<int>(value.size()), &line, DT_LEFT);
    };
    label("UILM_TEXT_RESOLUTION", kSpecLabelResolution);
    label("UILM_TEXT_BRIGHT", kSpecLabelBrightness);
    label("UIIT_STT_GRAPHIC_QUALITY_CONTROL1", kSpecLabelGraphic1);
    label("UIIT_STT_GRAPHIC_QUALITY_CONTROL2", kSpecLabelGraphic2);
    label("UILM_TEXT_SOUND", kSpecLabelSound);
    label("UILM_TEXT_TURN_ON", kSpecLabelTurnOn);
    label("UILM_TEXT_TURN_OFF", kSpecLabelTurnOff);
    if (oldFont != nullptr) {
        ::SelectObject(m_cacheDc, oldFont);
    }
    Invalidate(FALSE);
}

// ConfigWindow.cpp:263-329: the Global service's language list. The reference
// reads server_dep\<client>\TextData\manylanguage.txt as UTF-16 and takes one
// atol per line into m_vecLanguages; :390-405 then creates the combo with one
// "UILM_TEXT_MANY_LANGUAGES_SUPPORT_<id>" entry per language. The shipped client
// carries no such file, so this reads it when present and otherwise leaves the
// page exactly as it was - no combo, no label, no behaviour change.
void CConfigWindow::LoadLanguages() {
    if (!launcher::UsesLanguageCombo(launcher::ServiceType())) {
        return;
    }
    if (m_files == nullptr) {
        return;
    }
    // ConfigWindow.cpp:267-272: the client folder under server_dep comes from the
    // division-info content byte, not from type.txt.
    uint8_t contentType = 0;
    launcher::PeekDivisionContentType(m_files, contentType);
    const std::string path = launcher::ManyLanguagePath(contentType);
    const int32_t handle = m_files->Open(path.c_str(), 0x80000000, 0);
    if (handle < 0) {
        return;
    }
    const uint32_t size = m_files->GetFileSize(handle, nullptr);
    std::vector<std::byte> bytes(size);
    uint32_t read = 0;
    m_files->Read(handle, bytes.data(), size, &read);
    m_files->Close(handle);
    bytes.resize(read);

    m_languages = launcher::ParseManyLanguageIds(bytes);
    if (m_languages.empty()) {
        return;
    }

    // ConfigWindow.cpp:340-350: the combo shares config_box.dat and the same
    // new_scroll_down.dat arrow strip as the four above it.
    CDIB box;
    LoadAsset(m_files, "config_box.dat", box);
    m_language.Create(WS_CHILD | WS_VISIBLE | WS_VSCROLL | CBS_DROPDOWNLIST,
                      ToClientRect(kSpecLanguageCombo), this, kIdLanguage);
    m_language.SetImages(std::move(box));
    m_language.SetFontObject(&m_font);
    std::vector<std::string> labels;
    labels.reserve(m_languages.size());
    for (const int32_t id : m_languages) {
        labels.push_back(Text(("UILM_TEXT_MANY_LANGUAGES_SUPPORT_" + std::to_string(id)).c_str()));
    }
    AddStrings(m_language, labels);

    std::vector<std::byte> arrowBytes;
    if (ReadAsset(m_files, "new_scroll_down.dat", arrowBytes)) {
        CDIB normal, pressed, focus;
        if (normal.LoadVerticalFrameFromMemory(arrowBytes.data(), arrowBytes.size(), 0, 3) &&
            pressed.LoadVerticalFrameFromMemory(arrowBytes.data(), arrowBytes.size(), 1, 3) &&
            focus.LoadVerticalFrameFromMemory(arrowBytes.data(), arrowBytes.size(), 2, 3)) {
            m_language.SetArrow(std::move(normal), std::move(pressed), std::move(focus));
        }
    }
    if (m_background != nullptr && m_background->Bitmap()) {
        CRect rect;
        m_language.GetWindowRect(&rect);
        ScreenToClient(&rect);
        m_language.SetBackdrop(m_background,
                               CPoint(m_backgroundOrigin.x + rect.left,
                                      m_backgroundOrigin.y + rect.top));
    }
}

void CConfigWindow::SyncControls() {
    const auto resolutionIndex = [](uint32_t width, uint32_t height) {
        const auto& values = Resolutions();
        for (size_t i = 0; i < values.size(); ++i) {
            if (values[i].find(std::to_string(width)) != std::string::npos &&
                values[i].find(std::to_string(height)) != std::string::npos) {
                return static_cast<int>(i);
            }
        }
        return 1;
    };
    m_resolution.SetCurSel(resolutionIndex(m_config.width, m_config.height));
    m_brightness.SetCurSel(m_config.brightness <= 4 ? static_cast<int>(m_config.brightness) : 0);
    m_graphic1.SetCurSel(m_config.graphic <= 4 ? static_cast<int>(m_config.graphic) : 0);
    m_graphic2.SetCurSel(m_config.graphic2 <= 4 ? static_cast<int>(m_config.graphic2) : 0);
    // sub_43D170: the stored graphic selector is 1 (button 7) or 2 (button 8);
    // the sound selector checks the On box (id 1) for any non-zero value.
    const bool graphicSecond = m_config.graphic1Check != 1;
    m_graphic1Check.SetChecked(!graphicSecond);
    m_graphic2Check.SetChecked(graphicSecond);
    const bool soundEnabled = m_config.sound != 0;
    m_soundOn.SetChecked(soundEnabled);
    m_soundOff.SetChecked(!soundEnabled);
    // ConfigWindow.cpp:484-494: select the last entry whose id matches the saved
    // language, which leaves index 0 selected when nothing matches.
    if (m_language.GetSafeHwnd() != nullptr) {
        size_t selected = 0;
        for (size_t i = 0; i < m_languages.size(); ++i) {
            if (m_languages[i] == static_cast<int32_t>(m_config.language)) {
                selected = i;
            }
        }
        m_language.SetCurSel(static_cast<int>(selected));
    }
}

void CConfigWindow::Commit() {
    // sub_43D2E0: resolution comes from the table, not the combo text.
    const int resolution = m_resolution.GetCurSel();
    if (resolution >= 0 && static_cast<size_t>(resolution) < Resolutions().size()) {
        const std::string& value = Resolutions()[static_cast<size_t>(resolution)];
        const size_t star = value.find('*');
        m_config.width = static_cast<uint32_t>(std::stoul(value.substr(0, star)));
        m_config.height = static_cast<uint32_t>(std::stoul(value.substr(star + 1)));
    }
    // +404 graphic 1, +405 brightness, +409 graphic 2, +410 graphic-1 checkbox
    // (1 checked / 2 unchecked), +407 sound from the On checkbox.
    const int graphic = m_graphic1.GetCurSel();
    const int brightness = m_brightness.GetCurSel();
    const int graphic2 = m_graphic2.GetCurSel();
    m_config.graphic = graphic >= 0 ? static_cast<uint8_t>(graphic) : m_config.graphic;
    m_config.brightness = brightness >= 0 ? static_cast<uint8_t>(brightness) : m_config.brightness;
    m_config.graphic2 = graphic2 >= 0 ? static_cast<uint8_t>(graphic2) : m_config.graphic2;
    m_config.graphic1Check = m_graphic1Check.Checked() ? 1 : 2;
    m_config.sound = m_soundOn.Checked() ? 1 : 0;
    // ConfigWindow.cpp:629-633: only the Global service rewrites the language,
    // and it takes the id behind the selected combo row. GetCurSel defaults to
    // row 0 when nothing is selected, matching the reference's helper.
    if (m_language.GetSafeHwnd() != nullptr && !m_languages.empty()) {
        const int selection = m_language.GetCurSel();
        const size_t index = selection >= 0 ? static_cast<size_t>(selection) : 0;
        if (index < m_languages.size()) {
            m_config.language = static_cast<uint8_t>(m_languages[index]);
        }
    }
    m_config.changed = 1;
    SaveLauncherConfig(m_config);
    CWnd* parent = GetParent();
    if (parent != nullptr) {
        parent->PostMessage(kConfigCommitMessage, 2, 0);
    }
}

void CConfigWindow::OnDestroy() {
    if (m_cacheOldBitmap != nullptr && m_cacheDc != nullptr) {
        ::SelectObject(m_cacheDc, m_cacheOldBitmap);
        m_cacheOldBitmap = nullptr;
    }
    if (m_cacheDc != nullptr) {
        ::DeleteDC(m_cacheDc);
        m_cacheDc = nullptr;
    }
    if (m_cacheBitmap != nullptr) {
        ::DeleteObject(m_cacheBitmap);
        m_cacheBitmap = nullptr;
    }
    CDialog::OnDestroy();
}

void CConfigWindow::Reload() {
    // ConfigWindow.cpp:241-256 (Refresh): the working values are re-seeded from
    // the constructor defaults before the read, and a failed read writes those
    // defaults out instead of leaving whatever was there. Without the re-seed a
    // corrupt silkcfg.dat would keep the previous values alive.
    m_config = SLauncherConfig{};
    if (!LoadLauncherConfig(m_config)) {
        m_config.changed = 1;
        SaveLauncherConfig(m_config);
    }
    SyncControls();
    DrawCachedBackground();
    Invalidate(FALSE);
}

void CConfigWindow::OnOk() {
    Commit();
    // The option page lives as a persistent child window (sub_434590), so the
    // committed dialog hides instead of ending a modal loop.
    ShowWindow(SW_HIDE);
    CWnd* parent = GetParent();
    if (parent != nullptr) {
        parent->SetFocus();
    }
}

void CConfigWindow::OnPaint() {
    CPaintDC dc(this);
    CRect client;
    GetClientRect(&client);
    if (m_cacheDc != nullptr) {
        ::BitBlt(dc.m_hDC, 0, 0, client.Width(), client.Height(), m_cacheDc, 0, 0, SRCCOPY);
    }
}

BEGIN_MESSAGE_MAP(CConfigWindow, CDialog)
    ON_WM_ERASEBKGND()
    ON_WM_DESTROY()
    ON_BN_CLICKED(kIdOk, &CConfigWindow::OnOk)
    ON_WM_PAINT()
END_MESSAGE_MAP()
BOOL CDivisionWindow::OnInitDialog() {
    CDialog::OnInitDialog();
    // sub_452490 places the window at the spec-9 rect (384, 99, 274, 121).
    MoveWindow(384, 99, kDivisionWindowWidth, kDivisionWindowHeight, TRUE);

    IFileManager* files = CBSClientDlg::Instance() != nullptr ? CBSClientDlg::Instance()->Files() : nullptr;
    std::vector<std::byte> bytes;
    const uint8_t variant = launcher::BackgroundVariant();
    const char* background = variant == 0 ? "bg_division_1.dat"
                           : (variant == 1 ? "bg_division_2.dat" : "bg_division_3.dat");
    if (ReadAsset(files, background, bytes)) {
        m_background.LoadFromMemory(bytes.data(), bytes.size());
    }

    m_entries = CDivisionManager::Instance().Entries();
    const uint8_t saved = launcher::ReadSavedDivision(
        launcher::DivisionApplicationName(CDivisionManager::Instance().Type()));
    m_selectedIndex = m_entries.empty() ? -1 : 0;
    if (saved != launcher::kNoDivision && saved < m_entries.size()) {
        m_selectedIndex = saved;
    }
    BuildRows();
    SetTimer(kDivisionTimer, kDivisionTimerPeriodMs, nullptr);
    return TRUE;
}

void CDivisionWindow::BuildRows() {
    IFileManager* files = CBSClientDlg::Instance() != nullptr ? CBSClientDlg::Instance()->Files() : nullptr;
    std::vector<std::byte> bytes;
    const uint8_t variant = launcher::BackgroundVariant();
    const char* background = variant == 0 ? "bg_division_1.dat"
                           : (variant == 1 ? "bg_division_2.dat" : "bg_division_3.dat");
    const std::string recommend = Text("UILM_STT_DIVISION_RECOMMENDATION");
    const std::string notRecommend = Text("UILM_STT_DIVISION_NOT_RECOMMENDATION");

    for (size_t i = 0; i < m_entries.size(); ++i) {
        const SDivisionEntry& entry = m_entries[i];
        auto row = std::make_unique<CDivisionInfoButton>();
        CDIB normal;
        CDIB selection;
        if (ReadAsset(files, background, bytes) && normal.LoadFromMemory(bytes.data(), bytes.size())) {
            normal.Crop(kDivisionListLeft,
                        kDivisionListTop + static_cast<int32_t>(i) * kDivisionRowSourceStep,
                        kDivisionListWidth, kDivisionRowHeight);
        }
        if (ReadAsset(files, "division_select.dat", bytes)) {
            selection.LoadFromMemory(bytes.data(), bytes.size());
        }
        const int32_t ping = entry.ping >= 100000.0f ? -1 : static_cast<int32_t>(entry.ping);
        const bool good = entry.ping >= 1.0f && entry.ping < 500.0f;
        row->SetRow(static_cast<uint8_t>(i), entry.name, ping, good ? recommend : notRecommend);
        row->SetSelected(static_cast<int32_t>(i) == m_selectedIndex);
        row->SetImages(std::move(normal), std::move(selection));
        const CRect rect(kDivisionListLeft,
                         kDivisionListTop + static_cast<int32_t>(i) * kDivisionRowHeight,
                         kDivisionListLeft + kDivisionListWidth,
                         kDivisionListTop + static_cast<int32_t>(i + 1) * kDivisionRowHeight);
        row->Create(_T(""), WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, rect, this,
                    kDivisionRowIdBase + static_cast<int>(i));
        if (m_background.Bitmap()) {
            row->SetBackdrop(&m_background, CPoint(rect.left, rect.top));
        }
        m_rows.push_back(std::move(row));
    }
}

BOOL CDivisionWindow::OnEraseBkgnd(CDC* dc) {
    PaintBackground(*dc);
    return TRUE;
}

void CDivisionWindow::PaintBackground(CDC& dc) {
    CRect client;
    GetClientRect(&client);
    dc.FillSolidRect(&client, RGB(0, 0, 0));
    if (m_background.Bitmap()) {
        m_background.Draw(dc.m_hDC, 0, 0, client.Width(), client.Height());
    }

    CFont headerFont;
    headerFont.CreateFontA(12, 6, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                           DEFAULT_PITCH, "Arial");
    CFont* previous = dc.SelectObject(&headerFont);
    dc.SetBkMode(TRANSPARENT);

    // Caption and the three column headers are drawn twice: a dark offset pass
    // and the white pass, matching sub_452C50.
    const std::string caption = Text("UILM_STT_DIVISION_LIST");
    CRect captionShadow(13, 7, 121, 21);
    CRect captionRect(12, 6, 120, 20);
    dc.SetTextColor(RGB(0, 0, 0));
    dc.DrawTextA(caption.c_str(), -1, &captionShadow, DT_SINGLELINE | DT_VCENTER);
    dc.SetTextColor(RGB(255, 255, 255));
    dc.DrawTextA(caption.c_str(), -1, &captionRect, DT_SINGLELINE | DT_VCENTER);

    struct SHeader {
        const char* key;
        CRect rect;
    };
    SHeader headers[] = {
        {"UILM_STT_DIVISION_NAME", CRect(36, 29, 36 + 114, 29 + 25)},
        {"UILM_STT_DIVISION_PING", CRect(157, 29, 157 + 29, 29 + 25)},
        {"UILM_STT_DIVISION_CONDITION", CRect(211, 29, 211 + 34, 29 + 25)},
    };
    for (auto& header : headers) {
        const std::string text = Text(header.key);
        CRect shadow = header.rect;
        shadow.OffsetRect(1, 1);
        dc.SetTextColor(RGB(0, 0, 0));
        dc.DrawTextA(text.c_str(), -1, &shadow, DT_SINGLELINE | DT_VCENTER);
        dc.SetTextColor(RGB(255, 255, 255));
        dc.DrawTextA(text.c_str(), -1, &header.rect, DT_SINGLELINE | DT_VCENTER);
    }
    dc.SelectObject(previous);
}

void CDivisionWindow::OnTimer(UINT_PTR eventId) {
    if (eventId != kDivisionTimer) {
        CDialog::OnTimer(eventId);
        return;
    }
    // sub_452820 asks the gateway for fresh division pings; the rows keep the
    // last reported values until the 3024 reply arrives.
    for (auto& row : m_rows) {
        row->Invalidate();
    }
}

void CDivisionWindow::OnClose() {
    CommitSelection();
}

BOOL CDivisionWindow::PreTranslateMessage(MSG* msg) {
    // The native division dialog shares the launcher's Escape swallow; the row
    // click and the close button are the only ways out.
    if (msg->message == WM_KEYDOWN && msg->wParam == VK_ESCAPE) {
        return TRUE;
    }
    return CDialog::PreTranslateMessage(msg);
}

void CDivisionWindow::OnDestroy() {
    KillTimer(kDivisionTimer);
    m_rows.clear();
    CDialog::OnDestroy();
}

void CDivisionWindow::OnOk() {
    CommitSelection();
}

void CDivisionWindow::CommitSelection() {
    KillTimer(kDivisionTimer);
    if (m_selectedIndex < 0) {
        return;
    }
    launcher::WriteSavedDivision(
        launcher::DivisionApplicationName(CDivisionManager::Instance().Type()),
        static_cast<uint8_t>(m_selectedIndex));
    CWnd* parent = GetParent();
    if (parent != nullptr) {
        parent->PostMessage(kDivisionCloseMessage, 0, 0);
    }
}

LRESULT CDivisionWindow::OnListClick(WPARAM wParam, LPARAM) {
    const int index = static_cast<int>(wParam);
    if (index < 0 || static_cast<size_t>(index) >= m_entries.size()) {
        return 0;
    }
    m_selectedIndex = index;
    for (auto& row : m_rows) {
        row->SetSelected(false);
    }
    if (static_cast<size_t>(index) < m_rows.size()) {
        m_rows[static_cast<size_t>(index)]->SetSelected(true);
    }
    return 0;
}

LRESULT CDivisionWindow::OnPingUpdate(WPARAM wParam, LPARAM lParam) {
    const size_t index = static_cast<size_t>(wParam);
    if (index >= m_entries.size()) {
        return 0;
    }
    const int32_t ping = static_cast<int32_t>(lParam);
    m_entries[index].ping = ping < 0 ? 100000.0f : static_cast<float>(ping);
    if (index < m_rows.size()) {
        const bool good = ping >= 1 && ping < 500;
        m_rows[index]->SetRow(static_cast<uint8_t>(index), m_entries[index].name,
                              ping < 0 ? -1 : ping,
                              good ? Text("UILM_STT_DIVISION_RECOMMENDATION")
                                   : Text("UILM_STT_DIVISION_NOT_RECOMMENDATION"));
    }
    return 0;
}

BEGIN_MESSAGE_MAP(CDivisionWindow, CDialog)
    ON_WM_ERASEBKGND()
    ON_WM_CLOSE()
    ON_WM_TIMER()
    ON_WM_DESTROY()
    ON_BN_CLICKED(IDOK, &CDivisionWindow::OnOk)
    ON_MESSAGE(0x464, &CDivisionWindow::OnListClick)
    ON_MESSAGE(0xBD0, &CDivisionWindow::OnPingUpdate)
END_MESSAGE_MAP()

BOOL CDownloadWindow::OnInitDialog() {
    CDialog::OnInitDialog();
    // sub_43E8D0 places the panel at the spec-2 strip (0, 376, 700, 43).
    MoveWindow(kSpecDownloadWindow.left, kSpecDownloadWindow.top,
               kSpecDownloadWindow.width, kSpecDownloadWindow.height, FALSE);
    IFileManager* files = CBSClientDlg::Instance() != nullptr
                              ? CBSClientDlg::Instance()->Files()
                              : nullptr;
    LoadCachedAsset(files, "bitmap_g.dat", m_background);
    CreateGauges();
    m_overall.ShowWindow(SW_HIDE);
    m_file.ShowWindow(SW_HIDE);
    return TRUE;
}

// sub_440B80: two gauge controls on specs 7 and 8, both fed by gauge.dat.
void CDownloadWindow::CreateGauges() {
    IFileManager* files = CBSClientDlg::Instance() != nullptr
                              ? CBSClientDlg::Instance()->Files()
                              : nullptr;
    CDIB percentGauge;
    LoadCachedAsset(files, "gauge.dat", percentGauge);
    CDIB fileGauge;
    LoadCachedAsset(files, "gauge.dat", fileGauge);

    m_overall.Create(nullptr, nullptr, WS_CHILD, CRect(kSpecGaugePercent.left, kSpecGaugePercent.top, 0, 0),
                     this, kIdProgressPercent);
    m_overall.SetWindowPos(nullptr, kSpecGaugePercent.left, kSpecGaugePercent.top,
                           kSpecGaugePercent.width, kSpecGaugePercent.height, SWP_NOZORDER);
    m_overall.SetRange(0, 100);
    m_overall.SetGauge(std::move(percentGauge));

    m_file.Create(nullptr, nullptr, WS_CHILD, CRect(kSpecGaugeFile.left, kSpecGaugeFile.top, 0, 0),
                  this, kIdProgressFile);
    m_file.SetWindowPos(nullptr, kSpecGaugeFile.left, kSpecGaugeFile.top,
                        kSpecGaugeFile.width, kSpecGaugeFile.height, SWP_NOZORDER);
    m_file.SetRange(0, 100);
    m_file.SetGauge(std::move(fileGauge));
}

// sub_440870: returns 0 when the download gauntlet started, otherwise the init
// error code the launcher prints in "Download Manager Init Failed".
int CDownloadWindow::Begin(const std::string& gatewayIp, const std::string& clientRoot,
                           uint32_t patchVersion, IFileManager* files,
                           const std::list<DownloadPatchFile*>& pendingFiles,
                           std::list<launcher::SPatchResumeEntry>& resumed) {
    m_download.Reset();
    m_gatewayIp = gatewayIp;
    m_fileCount = static_cast<uint32_t>(pendingFiles.size());
    m_currentFile.clear();
    m_overallPercent = 0;
    m_currentPercent = 0;
    m_complete = false;
    resumed.clear();
    // The same decision was already applied on the network thread
    // (CBSClientDlg::ApplyPatchResume) before the download session built its
    // requests. Recomputing it here is what yields the entries to write back, and
    // both calls read the same record and the same on-disk write times, so they
    // agree; only ever setting `alreadyReceived` keeps this harmless either way.
    // DownloadMgr.cpp:138-147: only a record of the version about to be
    // installed may be resumed, and the record is consumed once it is read.
    const std::list<launcher::SPatchResumeEntry> record =
        launcher::LoadResumeRecord(clientRoot, patchVersion);
    std::list<launcher::SPatchResumePlanInput> announced;
    for (const DownloadPatchFile* file : pendingFiles) {
        if (file != nullptr) {
            announced.push_back({file->fileIndex, file->sizeBytes});
        }
    }
    const launcher::SPatchResumePlan plan = launcher::PlanPatchResume(
        announced, record,
        [&clientRoot, files](const launcher::SPatchResumeEntry& entry) {
            return launcher::ResumeEntryStillValid(clientRoot, files, entry);
        });
    for (DownloadPatchFile* file : pendingFiles) {
        if (file == nullptr) {
            continue;
        }
        const auto known = std::find_if(
            plan.received.begin(), plan.received.end(),
            [file](const launcher::SPatchResumeEntry& entry) {
                return entry.fileId == file->fileIndex;
            });
        if (known == plan.received.end()) {
            continue;
        }
        // RemoveReceived (DownloadMgr.cpp:358-379) drops the entry from the
        // patch list; the list has to stay whole here because Replace.pk is
        // built from it at 0x13F8, so the entry is flagged instead.
        file->alreadyReceived = 1;
        // Kept so the record written at teardown still lists it: the reference's
        // LoadInfo puts every resumed file back into m_mapFiles before SaveInfo
        // rewrites the record.
        resumed.push_back(*known);
    }
    // DownloadMgr.cpp:148-149: Start refuses to begin when the client volume
    // cannot hold the pending files, and OnPatchResult (BSClientDlg.cpp:1034-1038)
    // turns that code into the init-failed box without contacting the server.
    uint64_t freeBytes = 0;
    const bool queried = launcher::QueryFreeBytes(clientRoot, freeBytes);
    if (!queried || freeBytes < plan.pendingBytes) {
        return launcher::kDownloadStartNoDisk;
    }
    if (!m_download.Start(nullptr, gatewayIp, std::string())) {
        return 1;
    }
    ShowWindow(SW_SHOW);
    Invalidate(FALSE);
    return 0;
}

void CDownloadWindow::Reset() {
    m_download.Reset();
    m_currentFile.clear();
    m_overallPercent = 0;
    m_currentPercent = 0;
    m_complete = false;
    m_overall.SetPos(0);
    m_overall.SetText(std::string());
    m_file.SetPos(0);
    m_file.SetText(std::string());
    // sub_43E740: the progress strip itself is shown as well as both gauges.
    ShowWindow(SW_SHOW);
    m_overall.ShowWindow(SW_SHOW);
    m_file.ShowWindow(SW_SHOW);
    ::InvalidateRect(GetSafeHwnd(), nullptr, TRUE);
}

void CDownloadWindow::SetProgress(uint32_t totalFiles, uint8_t overallPercent,
                                  const std::string& caption, uint8_t currentPercent) {
    m_overallPercent = overallPercent;
    m_currentPercent = currentPercent;
    if (caption != m_currentFile) {
        m_currentFile = caption;
        m_file.SetText(caption);
    }
    // sub_441060: a lone patch entry feeds the upper gauge with its own
    // progress; a multi-file patch shows the completed-file percentage.
    m_overall.SetPos(totalFiles == 1 ? currentPercent : overallPercent);
    m_file.SetPos(currentPercent);
    ::InvalidateRect(GetSafeHwnd(), nullptr, TRUE);
}

void CDownloadWindow::Complete() {
    m_complete = true;
    // The last 0x13F6 is not sent before 0x13F8, so the strip is completed
    // here: both native gauges read 100 when the manifest is written.
    m_overall.SetPos(100);
    m_file.SetPos(100);
    ::InvalidateRect(GetSafeHwnd(), nullptr, TRUE);
}

BOOL CDownloadWindow::OnEraseBkgnd(CDC* dc) {
    CRect rect;
    GetClientRect(&rect);
    if (m_background.Bitmap()) {
        m_background.Draw(dc->m_hDC, 0, 0, rect.Width(), rect.Height());
    } else {
        dc->FillSolidRect(&rect, RGB(0, 0, 0));
    }
    return TRUE;
}

void CDownloadWindow::OnClose() {
    m_download.Cancel();
    ShowWindow(SW_HIDE);
}

BEGIN_MESSAGE_MAP(CDownloadWindow, CDialog)
    ON_WM_CLOSE()
    ON_WM_ERASEBKGND()
END_MESSAGE_MAP()

CArticleWindow::CArticleWindow(CWnd* parent) : CDialog(IDD, parent) {}

CArticleWindow::~CArticleWindow() = default;

bool CArticleWindow::SetLaunchFrame(const launcher::SLaunchFrameConfig& config) {
    m_frame = config;
    m_picture = CDIB();
    m_pictureRect.SetRectEmpty();
    if (m_frame.mode == launcher::ELaunchFrameMode::YouTube) {
        return !m_frame.youtubeEmbedUrl.empty();
    }
    if (m_frame.mode == launcher::ELaunchFrameMode::Picture) {
        return LoadLaunchFramePicture(m_frame.pictureFile);
    }
    return true;
}

bool CArticleWindow::LoadLaunchFramePicture(const std::string& path) {
    CBSClientDlg* launcher = CBSClientDlg::Instance();
    std::vector<std::byte> bytes;
    return launcher != nullptr && launcher->ReadMediaFile(path, bytes) && !bytes.empty() &&
           m_picture.LoadFromMemory(bytes.data(), bytes.size());
}

BOOL CArticleWindow::PreTranslateMessage(MSG* msg) {
    if (msg->message == WM_KEYDOWN && msg->wParam == VK_ESCAPE) {
        return TRUE;
    }
    return CDialog::PreTranslateMessage(msg);
}

BOOL CArticleWindow::OnInitDialog() {
    CDialog::OnInitDialog();
    MoveWindow(kSpecArticlePage.left, kSpecArticlePage.top, kSpecArticlePage.width,
               kSpecArticlePage.height, FALSE);
    if (m_frame.mode != launcher::ELaunchFrameMode::Article) {
        if (m_frame.mode == launcher::ELaunchFrameMode::YouTube) {
            const CRect bounds(0, kSpecArticleCaption.height, kSpecArticlePage.width,
                               kSpecArticlePage.height);
            m_webView = launcher::CWebView2Host::Create(
                this, bounds, m_frame.youtubeEmbedUrl, m_frame.youtubeUrl);
            if (!m_webView) {
                const std::string& url = m_frame.youtubeUrl.empty() ? m_frame.youtubeEmbedUrl
                                                                    : m_frame.youtubeUrl;
                ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
        }
        return TRUE;
    }
    // sub_44CD00 creates id 1005 at the spec-4 origin and hides it. The column
    // size is scroll_back.dat's own 18x194; the two arrows are 48x16 strips of
    // three 16 px frames and the thumb is a single 16x16 image.
    IFileManager* files = CBSClientDlg::Instance() != nullptr
                              ? CBSClientDlg::Instance()->Files()
                              : nullptr;
    CDIB up, move, down, back;
    LoadAsset(files, "scroll_up.dat", up);
    LoadAsset(files, "scroll_move.dat", move);
    LoadAsset(files, "scroll_down.dat", down);
    LoadAsset(files, "scroll_back.dat", back);
    const CRect scrollRect(kSpecArticleScroll.left, kSpecArticleScroll.top,
                           kSpecArticleScroll.left + kSpecArticleScroll.width,
                           kSpecArticleScroll.top + kSpecArticleScroll.height);
    if (m_scroll.Create(nullptr, nullptr, WS_CHILD, scrollRect, this, kIdArticleScroll)) {
        m_scroll.SetFrames(std::move(up), std::move(move), std::move(down), std::move(back));
        if (m_background != nullptr && m_background->Bitmap()) {
            CRect rect;
            m_scroll.GetWindowRect(&rect);
            ScreenToClient(&rect);
            m_scroll.SetBackdrop(m_background,
                                 CPoint(m_backgroundOrigin.x + rect.left,
                                        m_backgroundOrigin.y + rect.top));
        }
        m_scroll.ShowWindow(SW_HIDE);
    }
    return TRUE;
}

// The gateway body uses CRLF line endings; the drawer breaks lines on <br>.
void CArticleWindow::SetArticle(const std::string& body) {
    if (!IsArticleMode()) {
        return;
    }
    std::string html;
    html.reserve(body.size());
    for (size_t i = 0; i < body.size(); ++i) {
        if (body[i] == '\r' && i + 1 < body.size() && body[i + 1] == '\n') {
            html += "<br>";
            ++i;
        } else if (body[i] == '\n') {
            html += "<br>";
        } else {
            html += body[i];
        }
    }
    if (!m_drawer.Parse(html)) {
        return;
    }
    m_offset = 0;
    m_drawer.Layout(kArticleTextRight - kArticleTextLeft);
    SyncScrollBar();
    // Painting lives in WM_ERASEBKGND, so the invalidation must ask for an erase.
    Invalidate(TRUE);
}

// The scroll bar tracks the body height against the visible text box.
void CArticleWindow::SyncScrollBar() {
    if (!IsArticleMode()) {
        m_scroll.ShowWindow(SW_HIDE);
        return;
    }
    m_contentHeight = m_drawer.ContentHeight();
    const int32_t viewHeight = kArticleTextBottom - kArticleTextTop;
    const int32_t maximum = std::max(0, m_contentHeight - viewHeight);
    m_scroll.SetLineStep(std::max(1, m_drawer.LineHeight()));
    m_scroll.SetPageStep(viewHeight);
    m_scroll.SetRange(0, maximum);
    m_scroll.SetPos(m_offset);
    if (maximum > 0) {
        m_scroll.ShowWindow(SW_SHOW);
    } else {
        m_scroll.ShowWindow(SW_HIDE);
    }
}

void CArticleWindow::ScrollTo(int32_t offset) {
    if (!IsArticleMode()) {
        return;
    }
    const int32_t viewHeight = kArticleTextBottom - kArticleTextTop;
    const int32_t maximum = std::max(0, m_contentHeight - viewHeight);
    m_offset = std::clamp(offset, 0, maximum);
    Invalidate(TRUE);
}

void CArticleWindow::OnVScroll(UINT, UINT, CScrollBar*) {
    ScrollTo(m_scroll.Position());
}

BOOL CArticleWindow::OnSetCursor(CWnd*, UINT, UINT) {
    if (m_frame.mode == launcher::ELaunchFrameMode::Picture && !m_pictureRect.IsRectEmpty()) {
        CPoint point;
        ::GetCursorPos(&point);
        ScreenToClient(&point);
        if (m_pictureRect.PtInRect(point) && !m_frame.pictureUrl.empty()) {
            ::SetCursor(::LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_HAND)));
            return TRUE;
        }
    }
    return FALSE;
}

BOOL CArticleWindow::OnMouseWheel(UINT, short delta, CPoint) {
    if (!IsArticleMode()) {
        return FALSE;
    }
    ScrollTo(m_offset - (delta / WHEEL_DELTA) * m_drawer.LineHeight() * 3);
    return TRUE;
}

void CArticleWindow::OnLButtonDown(UINT flags, CPoint point) {
    CDialog::OnLButtonDown(flags, point);
    if (m_frame.mode == launcher::ELaunchFrameMode::Picture) {
        if (m_pictureRect.PtInRect(point) && !m_frame.pictureUrl.empty()) {
            ShellExecuteA(nullptr, "open", m_frame.pictureUrl.c_str(), nullptr, nullptr,
                          SW_SHOWNORMAL);
        }
        return;
    }
    if (!IsArticleMode()) {
        return;
    }
    std::string link;
    CPoint content(point.x, point.y + m_offset);
    if (m_drawer.HitTest(content, link)) {
        ShellExecuteA(nullptr, "open", link.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

void CArticleWindow::OnDestroy() {
    m_webView.reset();
    CDialog::OnDestroy();
}
void CArticleWindow::OnTimer(UINT_PTR) {}

LRESULT CArticleWindow::OnScrollMessage(WPARAM, LPARAM) {
    Invalidate(TRUE);
    return 0;
}

// sub_44D6A0 / sub_44CD70: the page is its own slice of the launcher
// background, then the window_update.dat caption bar, then the white body text.
void CArticleWindow::PaintPage(CDC& dc) {
    CRect client;
    GetClientRect(&client);
    if (client.IsRectEmpty()) {
        return;
    }
    if (m_background != nullptr && m_background->Bitmap()) {
        dc.FillSolidRect(&client, RGB(0, 0, 0));
        m_background->DrawPart(dc.m_hDC, 0, 0, client.Width(), client.Height(),
                               m_backgroundOrigin.x, m_backgroundOrigin.y,
                               client.Width(), client.Height());
    } else {
        dc.FillSolidRect(&client, RGB(0, 0, 0));
    }
    if (m_caption.Bitmap()) {
        m_caption.Draw(dc.m_hDC, kSpecArticleCaption.left, kSpecArticleCaption.top,
                       kSpecArticleCaption.width, kSpecArticleCaption.height);
    }
    if (m_frame.mode == launcher::ELaunchFrameMode::Picture) {
        m_pictureRect.SetRectEmpty();
        if (m_picture.Bitmap() && m_picture.Width() > 0 && m_picture.Height() > 0) {
            const CRect area(0, kSpecArticleCaption.height, kSpecArticlePage.width,
                             kSpecArticlePage.height);
            const double scale = std::min(
                static_cast<double>(area.Width()) / static_cast<double>(m_picture.Width()),
                static_cast<double>(area.Height()) / static_cast<double>(m_picture.Height()));
            const int width = std::max(1, static_cast<int>(m_picture.Width() * scale));
            const int height = std::max(1, static_cast<int>(m_picture.Height() * scale));
            m_pictureRect = CRect(area.left + (area.Width() - width) / 2,
                                  area.top + (area.Height() - height) / 2,
                                  area.left + (area.Width() - width) / 2 + width,
                                  area.top + (area.Height() - height) / 2 + height);
            m_picture.Draw(dc.m_hDC, m_pictureRect.left, m_pictureRect.top,
                           m_pictureRect.Width(), m_pictureRect.Height());
        }
        return;
    }
    if (m_frame.mode == launcher::ELaunchFrameMode::YouTube) {
        return;
    }
    CRect textBox(kArticleTextLeft, kArticleTextTop, kArticleTextRight, kArticleTextBottom);
    dc.SetTextColor(RGB(255, 255, 255));
    m_drawer.Draw(dc, CRect(textBox.left, textBox.top, textBox.right, textBox.bottom), m_offset);
}

BOOL CArticleWindow::OnEraseBkgnd(CDC* dc) {
    PaintPage(*dc);
    return TRUE;
}

BEGIN_MESSAGE_MAP(CArticleWindow, CDialog)
    ON_WM_ERASEBKGND()
    ON_WM_SETCURSOR()
    ON_WM_MOUSEWHEEL()
    ON_WM_LBUTTONDOWN()
    ON_WM_DESTROY()
    ON_WM_TIMER()
    ON_WM_VSCROLL()
    ON_MESSAGE(0x20A, &CArticleWindow::OnScrollMessage)
END_MESSAGE_MAP()

BOOL CDlgSelectHomePage::OnInitDialog() {
    CDialog::OnInitDialog();
    // DlgSelectHomePage.cpp:39-45: the two channel buttons carry the
    // UILM_STT_CHANNEL_01 / _02 texts; the template ships them empty.
    if (CWnd* first = GetDlgItem(IDC_HOME_FIRST)) {
        first->SetWindowTextA(Text("UILM_STT_CHANNEL_01").c_str());
    }
    if (CWnd* second = GetDlgItem(IDC_HOME_SECOND)) {
        second->SetWindowTextA(Text("UILM_STT_CHANNEL_02").c_str());
    }
    return TRUE;
}

void CDlgSelectHomePage::OnFirstHomePage() {
    // DlgSelectHomePage.cpp:13 LINK_CHANNEL_1 = 1.
    m_selectedLink = 1;
    EndDialog(0);
}

void CDlgSelectHomePage::OnSecondHomePage() {
    // DlgSelectHomePage.cpp:16 LINK_CHANNEL_2 = 7.
    m_selectedLink = 7;
    EndDialog(0);
}

BEGIN_MESSAGE_MAP(CDlgSelectHomePage, CDialog)
    ON_BN_CLICKED(IDC_HOME_FIRST, &CDlgSelectHomePage::OnFirstHomePage)
    ON_BN_CLICKED(IDC_HOME_SECOND, &CDlgSelectHomePage::OnSecondHomePage)
END_MESSAGE_MAP()
