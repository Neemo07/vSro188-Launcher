#pragma once

// Native File: Silkroad/Launcher/app/Dialogs.cpp (header companion)
// Dialog resources and message-map handler addresses recovered from the binary.

#include "StdAfx.h"
#include "Resource.h"

#include "ConfigModel.h"
#include "GFXFileManager/IFileManager.hpp"

#include "DIB.h"
#include "HTMLDrawer.h"
#include "LaunchFrame.h"
#include "LauncherControls.h"
#include "Managers.h"
#include "PatchResume.h"

namespace launcher {
class CWebView2Host;
}

class CAgreement : public CDialog {
public:
    explicit CAgreement(CWnd* parent = nullptr, IFileManager* files = nullptr)
        : CDialog(IDD_AGREEMENT, parent), m_files(files) {}
    ~CAgreement() override = default;

    [[nodiscard]] const std::string& AgreementText() const noexcept { return m_agreementText; }
    // Agreement.cpp:82-105 in the reference: the text lives in config\agreement.txt
    // of Media.pk2, stored as UTF-16 with a byte order mark.
    static bool LoadAgreementText(IFileManager* files, std::string& out);

    enum { IDD = IDD_AGREEMENT };

protected:
    void DoDataExchange(CDataExchange* dx) override;
    BOOL OnInitDialog() override;
    BOOL OnCmdMsg(UINT code, int id, void* extra, AFX_CMDHANDLERINFO* handler) override;
    // Agreement.cpp:51 in the reference: Escape cannot dismiss the gate.
    BOOL PreTranslateMessage(MSG* msg) override;

    DECLARE_MESSAGE_MAP()
    afx_msg void OnAgreed();
    afx_msg void OnDeclined();
    afx_msg int  OnCreate(LPCREATESTRUCT create);
    afx_msg void OnPaint();
    // Agreement.cpp:61: OK only closes the gate when the agree box is checked.
    virtual void OnOK();

private:
    // Agreement.cpp:33-49 in the reference: the two check boxes exclude each
    // other, so checking one clears the other.
    void SyncCheckBoxes(bool agreed);

    IFileManager* m_files{nullptr};
    bool        m_agreed{false};
    std::string m_agreementText;
    CHTMLDrawer m_drawer;
};

class CConfigWindow : public CDialog {
public:
    enum { IDD = IDD_CONFIG };

    explicit CConfigWindow(CWnd* parent, IFileManager* files) : CDialog(IDD, parent), m_files(files) {}
    ~CConfigWindow() override;

    [[nodiscard]] const SLauncherConfig& Config() const noexcept { return m_config; }
    void SetBackground(const CDIB* background, CPoint origin) noexcept {
        m_background = background;
        m_backgroundOrigin = origin;
    }
    // sub_43D540: option page re-read of silkcfg.dat before it is shown.
    void Reload();

protected:
    void DoDataExchange(CDataExchange* dx) override;
    BOOL OnInitDialog() override;
    BOOL PreTranslateMessage(MSG* msg) override;
    afx_msg BOOL OnEraseBkgnd(CDC* dc);
    afx_msg void OnDestroy();
    afx_msg void OnOk();
    afx_msg void OnPaint();

    DECLARE_MESSAGE_MAP()

private:
    void CreateControls();
    void DrawCachedBackground();
    void SyncControls();
    void Commit();
    // ConfigWindow.cpp:263-329 / 390-405: reads manylanguage.txt and, when it
    // yields ids, creates the language combo and its label. Absent or empty
    // leaves the page as it was.
    void LoadLanguages();
    void SetFiles(IFileManager* files) noexcept { m_files = files; }

    IFileManager* m_files{nullptr};
    SLauncherConfig m_config;
    const CDIB* m_background{nullptr};
    CPoint m_backgroundOrigin{15, 99};
    HDC m_cacheDc{nullptr};
    HBITMAP m_cacheBitmap{nullptr};
    HGDIOBJ m_cacheOldBitmap{nullptr};
    CFont m_font;
    CDlgHoverButton m_ok;
    CBitmapCheckButton m_soundOn;
    CBitmapCheckButton m_soundOff;
    CBitmapCheckButton m_graphic1Check;
    CBitmapCheckButton m_graphic2Check;
    CImgComboBox m_resolution;
    CImgComboBox m_graphic1;
    CImgComboBox m_graphic2;
    CImgComboBox m_brightness;
    // ConfigWindow.cpp:395: the Global service's language selector, created only
    // when manylanguage.txt yielded ids. The shipped client has no such file, so
    // this stays an uncreated control and the page looks exactly as it did.
    CImgComboBox m_language;
    std::vector<int32_t> m_languages;
};

class CDivisionWindow : public CDialog {
public:
    enum { IDD = IDD_DIVISION };

    explicit CDivisionWindow(CWnd* parent = nullptr) : CDialog(IDD, parent) {}
    ~CDivisionWindow() override = default;

    [[nodiscard]] const SDivisionEntry* Selected() const noexcept {
        return m_selectedIndex >= 0 && static_cast<size_t>(m_selectedIndex) < m_entries.size()
                   ? &m_entries[static_cast<size_t>(m_selectedIndex)] : nullptr;
    }

protected:
    BOOL OnInitDialog() override;
    // Escape is swallowed, as in the native division window: the list closes
    // through its close button or a row click.
    BOOL PreTranslateMessage(MSG* msg) override;
    afx_msg BOOL OnEraseBkgnd(CDC* dc);
    afx_msg void OnTimer(UINT_PTR eventId);
    afx_msg void OnClose();
    afx_msg void OnDestroy();
    afx_msg void OnOk();
    afx_msg LRESULT OnListClick(WPARAM, LPARAM);
    afx_msg LRESULT OnPingUpdate(WPARAM, LPARAM);

    DECLARE_MESSAGE_MAP()

private:
    void BuildRows();
    void CommitSelection();
    void PaintBackground(CDC& dc);

    std::vector<SDivisionEntry> m_entries;
    std::vector<std::unique_ptr<CDivisionInfoButton>> m_rows;
    CDIB m_background;
    int32_t m_selectedIndex{-1};
};

class CDownloadWindow : public CDialog {
public:
    enum { IDD = IDD_DOWNLOAD };

    explicit CDownloadWindow(CWnd* parent = nullptr) : CDialog(IDD, parent) {}
    ~CDownloadWindow() override = default;

    // sub_440870: starts the transfer and shows the spec-2 progress strip.
    // Returns 0 on success, otherwise the CDownloadMgr::Start error code the
    // caller prints in "Download Manager Init Failed". `resumed` receives the
    // record entries this run skipped, so the caller can write them back with
    // the files it receives — LoadInfo seeds m_mapFiles the same way before
    // SaveInfo rewrites the whole record (DownloadMgr.cpp:250-306).
    int Begin(const std::string& gatewayIp, const std::string& clientRoot, uint32_t patchVersion,
              IFileManager* files, const std::list<DownloadPatchFile*>& pendingFiles,
              std::list<launcher::SPatchResumeEntry>& resumed);
    // sub_43E740 / 0x13F5: reveal both gauges and clear them.
    void Reset();
    // sub_43E750 / 0x13F6: overall gauge plus the file gauge and its caption.
    // sub_441060 drives the upper gauge from the current file when the patch
    // holds exactly one entry, and captions the lower one "dirPath\fileName".
    void SetProgress(uint32_t totalFiles, uint8_t overallPercent, const std::string& caption,
                     uint8_t currentPercent);
    // sub_43F9A0 / 0x13F8: all patch files received.
    void Complete();

protected:
    BOOL OnInitDialog() override;
    afx_msg BOOL OnEraseBkgnd(CDC* dc);
    afx_msg void OnClose();

    DECLARE_MESSAGE_MAP()

private:
    void CreateGauges();

    CDownloadMgr m_download;
    CProgress    m_overall;
    CProgress    m_file;
    CDIB         m_background;
    std::string  m_gatewayIp;
    std::string  m_currentFile;
    uint32_t     m_fileCount{0};
    uint8_t      m_overallPercent{0};
    uint8_t      m_currentPercent{0};
    bool         m_complete{false};
};

class CArticleWindow : public CDialog {
public:
    enum { IDD = IDD_ARTICLE };

    explicit CArticleWindow(CWnd* parent = nullptr);
    ~CArticleWindow() override;

    // sub_44DA10: renders the selected article body through the CHTMLDrawer.
    void SetArticle(const std::string& body);
    // Replaces the article body with the configured YouTube or picture frame.
    bool SetLaunchFrame(const launcher::SLaunchFrameConfig& config);
    [[nodiscard]] bool IsArticleMode() const noexcept {
        return m_frame.mode == launcher::ELaunchFrameMode::Article;
    }
    // sub_44D6A0: the page blits its own slice of the launcher background.
    void SetBackground(const CDIB* background, CPoint origin) noexcept {
        m_background = background;
        m_backgroundOrigin = origin;
    }
    // sub_44D6A0: window_update.dat paints the 332x23 caption bar.
    void SetCaption(CDIB caption) { m_caption = std::move(caption); }

protected:
    BOOL OnInitDialog() override;
    // Escape is swallowed; the page closes with its own controls.
    BOOL PreTranslateMessage(MSG* msg) override;
    afx_msg BOOL OnEraseBkgnd(CDC* dc);
    afx_msg BOOL OnSetCursor(CWnd* window, UINT hitTest, UINT message);
    afx_msg BOOL OnMouseWheel(UINT flags, short delta, CPoint point);
    afx_msg void OnLButtonDown(UINT flags, CPoint point);
    afx_msg void OnDestroy();
    afx_msg void OnTimer(UINT_PTR eventId);
    afx_msg void OnVScroll(UINT code, UINT position, CScrollBar* bar);
    afx_msg LRESULT OnScrollMessage(WPARAM, LPARAM);

    DECLARE_MESSAGE_MAP()

private:
    void PaintPage(CDC& dc);
    void SyncScrollBar();
    void ScrollTo(int32_t offset);
    bool LoadLaunchFramePicture(const std::string& path);

    CArticleManager m_articles;
    CHTMLDrawer     m_drawer;
    const CDIB*     m_background{nullptr};
    CPoint          m_backgroundOrigin{15, 99};
    CDIB            m_caption;
    CImgScrollBar   m_scroll;
    launcher::SLaunchFrameConfig m_frame;
    CDIB            m_picture;
    CRect           m_pictureRect;
    std::unique_ptr<launcher::CWebView2Host> m_webView;
    int32_t         m_offset{0};
    int32_t         m_contentHeight{0};
};

class CDlgSelectHomePage : public CDialog {
public:
    enum { IDD = IDD_SELECT_HOME_PAGE };

    explicit CDlgSelectHomePage(CWnd* parent = nullptr) : CDialog(IDD, parent) {}
    ~CDlgSelectHomePage() override = default;

    // The link the dialog opened: 1 for the first channel, 7 for the second.
    // DlgSelectHomePage.cpp:61-71 in the reference ends with 0 and opens the
    // link itself; this port reports the choice so the launcher owns the shell
    // call, matching the rest of the build.
    [[nodiscard]] uint16_t SelectedLink() const noexcept { return m_selectedLink; }

protected:
    BOOL OnInitDialog() override;
    afx_msg void OnFirstHomePage();
    afx_msg void OnSecondHomePage();

    DECLARE_MESSAGE_MAP()

private:
    uint16_t m_selectedLink{0};
};
