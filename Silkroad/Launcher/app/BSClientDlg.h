#pragma once

// Native File: Silkroad/Launcher/app/BSClientDlg.cpp (header companion)
// RTTI class: CBSClientDlg (vtable 0x004957BC, 88 slots).
// Message map: 0x00495918, 28 own handlers + 29-button base map.
// Anchors: 0x00439E50 (OnInitDialog), 0x00439AA0 (dtor),
//          0x004342A0 (DoDataExchange), 0x00439E40 (GetMessageMap).

#include "StdAfx.h"
#include "Resource.h"

#include "ClientNet.h"
#include "Dialogs.h"
#include "LauncherControls.h"
#include "Managers.h"
#include "PatchResume.h"
#include "Replacer.h"

class CBSClientDlg : public CDialog {
public:
    enum { IDD = IDD_BSCLIENTDLG };

    CBSClientDlg(CWnd* parent = nullptr) : CDialog(IDD, parent) {}
    ~CBSClientDlg() override;

    static CBSClientDlg* Instance() noexcept { return s_instance; }

    [[nodiscard]] IFileManager* Files() const noexcept { return m_files; }
    void SetFiles(IFileManager* files) noexcept { m_files = files; }

    // Native sub_438DB0 preloads the launcher bitmaps and sub_437030 serves
    // them from that cache. Dialogs created during a patch must use this.
    [[nodiscard]] const std::vector<std::byte>* CachedAsset(const char* name) const;

    // Resolves Launcher\<stem>.png from the client folder, then Launcher\<stem>.png
    // inside Media.pk2, then the native Launcher\<name> entry. PNG bytes decode
    // with alpha; BMP bytes keep the old opaque path.
    [[nodiscard]] bool ReadAssetBytes(const char* name, std::vector<std::byte>& out) const;
    [[nodiscard]] bool ReadMediaFile(const std::string& path, std::vector<std::byte>& out) const;

    // launcher\reflinkurl.txt entry, empty when the index is absent. The tool
    // bar reads link 1 to write the start page (ToolBarManager.cpp:83).
    [[nodiscard]] std::string LinkUrl(uint16_t index) const;

    void RefreshAssets();

protected:
    void DoDataExchange(CDataExchange* dx) override;
    BOOL OnInitDialog() override;
    BOOL OnCmdMsg(UINT code, int id, void* extra, AFX_CMDHANDLERINFO* handler) override;
    // 0x4317E0: Escape is swallowed so the launcher only closes through the exit
    // button (DialogUtil.cpp:5 in the reference).
    BOOL PreTranslateMessage(MSG* msg) override;
    afx_msg int  OnCreate(LPCREATESTRUCT create);
    afx_msg void OnDestroy();
    afx_msg BOOL OnEraseBkgnd(CDC* dc);
    afx_msg HCURSOR OnQueryDragIcon();
    afx_msg void OnTimer(UINT_PTR eventId);
    afx_msg void OnClose();
    afx_msg void OnStart();
    afx_msg void OnOption();
    afx_msg void OnHomePage();
    afx_msg void OnGuide();
    afx_msg void OnMovie();
    afx_msg void OnDivision();
    // ToolBarButton.cpp:130-133 -> ToolBarManager.cpp:79-96: the tool bar's only
    // button writes the Internet Explorer start page.
    afx_msg void OnToolBarButton();
    // The button reflects its click to this message (see LauncherControls.h);
    // index 0 is the start-page button, the only one the bar creates.
    afx_msg LRESULT OnToolBarClicked(WPARAM index, LPARAM);
    afx_msg void OnUpdate();
    afx_msg void OnExit();
    afx_msg LRESULT OnGameMessage(WPARAM, LPARAM);
    afx_msg LRESULT OnClientNotify(WPARAM, LPARAM);
    afx_msg LRESULT OnPatchReset(WPARAM, LPARAM);
    afx_msg LRESULT OnPatchProgress(WPARAM, LPARAM);
    afx_msg LRESULT OnPatchFile(WPARAM, LPARAM);
    afx_msg LRESULT OnPatchComplete(WPARAM, LPARAM);
    afx_msg LRESULT OnPatchFailed(WPARAM, LPARAM);
    afx_msg LRESULT OnClientShutdown(WPARAM, LPARAM);
    afx_msg LRESULT OnGatewaySelect(WPARAM, LPARAM);
    afx_msg LRESULT OnPageShow(WPARAM, LPARAM);
    afx_msg LRESULT OnPageHide(WPARAM, LPARAM);
    afx_msg LRESULT OnArticleOpen(WPARAM, LPARAM);
    afx_msg LRESULT OnArticleList(WPARAM, LPARAM);
    afx_msg BOOL OnMouseWheel(UINT flags, short delta, CPoint point);
    afx_msg LRESULT OnNcHitTest(CPoint point);
    afx_msg LRESULT OnConfigCommitted(WPARAM, LPARAM);
    afx_msg LRESULT OnDivisionClosed(WPARAM, LPARAM);

    DECLARE_MESSAGE_MAP()

private:
    void LoadLauncherAssets();
    void DrawPatchStatus(HDC dc) const;
    bool LoadServerConfig();
    bool ConnectGateway();
    void CreateClientWindows();
    // BSClientDlg.cpp:548-549 / ToolBarManager.cpp:42-58: the Korean service gets
    // the start-page tool bar above the home page button.
    void CreateToolBar();
    void CreateHeadlineRows();
    void FillHeadlineRows();
    void SelectHeadlineRow(uint8_t index);
    void ShowPage(uint8_t index);
    void HidePage();
    void CloseClient();
    void CloseLauncher();
    // SaveInfo at teardown (DownloadMgr.cpp:275-279): one write per process,
    // reached from OnDestroy so every graceful exit covers it.
    void WritePatchResumeRecord();
    // Applies TempPath\DNINF.dat to the announced patch list before the download
    // session builds its requests. Runs on the network thread for that reason.
    void ApplyPatchResume(uint32_t version);
    void ShowLauncherError(const char* key);
    void OpenLink(uint16_t index);
    bool LaunchClient(uint32_t& lastError);
    bool LoadDib(CDIB& target, const char* name) const;
    bool LoadBackground(CDIB& target) const;
    launcher::SLaunchFrameConfig LoadLaunchFrameConfig() const;
    CRect ButtonRect(int32_t id) const;
    void ConfigureButtons();
    // BSClientDlg.cpp:727 CheckDirectX in the reference: the DirectX gate, its
    // download link and the "Ready" mutex the client waits for.
    void CheckDirectX();
    // BSClientDlg.cpp:587-616: the Korean review picture over the launcher, and
    // BSClientDlg.cpp:1151-1176 for the timer that closes it and restores the
    // home page button.
    void ShowReviewWindow();
    void CloseReviewWindow();

    static CBSClientDlg* s_instance;

    static constexpr UINT_PTR kLauncherTimer = 0xBF;
    static constexpr UINT kLauncherTimerPeriodMs = 0x36EE80;

    IFileManager* m_files{nullptr};
    // BSClientDlg.cpp:197 in the reference: the client mutex is only probed for
    // ERROR_ALREADY_EXISTS and closed again; the launcher mutex is the one this
    // process keeps for its lifetime.
    HANDLE        m_clientMutex{nullptr};
    HANDLE        m_launcherMutex{nullptr};
    // BSClientDlg.cpp:759 in the reference: the "Ready" mutex tells the game
    // client the launcher finished its checks; the handle stays open.
    HANDLE        m_readyMutex{nullptr};
    CClientNet    m_clientNet;
    CProgress     m_progress;
    CDivisionInfoButton m_divisionButton;
    CDlgHoverButton     m_startButton;
    CDlgHoverButton     m_toolbarButtons[7];
    CDivisionWindow* m_divisionWindow{nullptr};
    CDownloadWindow* m_downloadWindow{nullptr};
    CConfigWindow*   m_configWindow{nullptr};
    CArticleWindow*  m_articleWindow{nullptr};
    CImgStaticWnd    m_headlineRows[4];
    // ToolBarManager.cpp:42-58: the Korean start-page button. The reference keeps
    // these in a heap vector; one button means a fixed slot is enough.
    CToolBarButton   m_toolBarButton;
    // BSClientDlg.cpp:592-616: the review picture is a heap child the close timer
    // deletes; null until a review has been shown.
    CImgStaticWnd*   m_reviewWindow{nullptr};
    CWnd*            m_pages[4]{nullptr, nullptr, nullptr, nullptr};
    uint8_t          m_pageIndex{launcher::kNoDivision};
    CString       m_agreementText;
    std::string   m_clientRoot;
    bool          m_initialized{false};
    bool          m_mediaReleased{false};
    bool          m_restartOnExit{false};
    uint8_t       m_randomBackground{0};
    uint8_t       m_divisionType{0};
    uint8_t       m_divisionIndex{launcher::kNoDivision};
    uint8_t       m_serviceType{0};
    uint8_t       m_connectedChannel{launcher::kNoDivision};
    uint16_t      m_gatePort{0};
    uint32_t      m_restartVersion{0};
    uint32_t      m_clientVersion{0};
    // Set when the patch start notification names the version to install; the
    // resume record is keyed by it.
    uint32_t      m_patchVersion{0};
    // The files this run finished, in the shape DNINF.dat stores them.
    std::list<launcher::SPatchResumeEntry> m_receivedFiles;
    std::map<uint16_t, std::string> m_linkUrls;
    CDIB          m_sceneBackground;
    CDIB          m_patchOverlay;
    launcher::SLaunchFrameConfig m_launchFrame;
    // sub_4359B0 reads +1392: 0 idle, 1 download init, 2 patching.
    uint8_t       m_patchState{0};
    // Set by OnExit while the cancel request is in flight: the 0x13FA acknowledgement
    // is what actually closes the dialog, as in the reference's OnDownloadCanceled.
    bool          m_exitPending{false};
    std::unordered_map<std::string, std::vector<std::byte>> m_assetBytes;
};
