#pragma once

// Native File: JMX_Library/NetEngine/ClientProcess.cpp (header companion)
// RTTI Classes:
//   CClientProcess                   (VTable VA: 0x00E1B454, 32 methods)
//   CQue<struct PeerSessionContext *>(VTable VA: 0x00E1B4D8, 1 method)

#include "FileTransMgr.h"
#include "Msg.h"
#include "Que.h"
#include "ServiceObject.h"
#include "massivemsg.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <mmsystem.h>
#include <windows.h>

#include <array>
#include <cstdint>
#include <functional>
#include <list>
#include <string>
#include <vector>

struct DownloadPatchFile {
    uint32_t fileIndex{0};
    char     fileName[260]{};
    char     dirPath[260]{};
    uint32_t sizeBytes{0};
    uint8_t  packedFlag{0};
    FILETIME lastWriteTime{};
    uint32_t receivedSize{0};
    char     fullDestPath[260]{};
    // Set by the launcher when a resume record shows the file already arrived
    // with the recorded write time, so 0x6004 is not sent for it again. The
    // entry stays in the list because Replace.pk is built from it.
    uint8_t  alreadyReceived{0};
};

// 0xA104 launcher article list. Each record carries a title, a body, the
// server timestamp and a trailing 32-bit value (native record +56..+72).
struct ArticleEntry {
    std::string title;
    std::string body;
    uint16_t    year{0};
    uint16_t    month{0};
    uint16_t    day{0};
    uint16_t    hour{0};
    uint16_t    minute{0};
    uint16_t    second{0};
    uint32_t    checksum{0};
};

// Wire format: u8 count, then per entry [u16 len + title][u16 len + body]
// [6 x u16 timestamp][u32]. Returns false when the buffer is truncated.
bool ParseArticleList(const uint8_t* data, size_t bytes, std::vector<ArticleEntry>& out);

struct DivisionEntry {
    std::string name;
    uint8_t     locale{0};
    std::vector<std::string> gatewayIps;
};

struct PeerSessionContext {
    uint32_t    addrBe{0};
    uint16_t    port{0};
    uint16_t    reserved{0};
    uint32_t    rttMs{0};
    std::string host;
    void*       userData{nullptr};
};

struct ClientNetPatchProgress {
    uint32_t             active{0};
    std::string          clientRoot;
    uint32_t             totalFiles{0};
    uint8_t              overallPercent{0};
    uint32_t             completedFiles{0};
    DownloadPatchFile*   currentFile{nullptr};
    uint8_t              currentFilePercent{0};
};

struct ClientNetSharedState {
    uint8_t                                          serviceType{0};        // +0 (content/service id)
    std::string                                      serviceName;           // +4
    uint32_t                                         version{0};            // +32
    uint32_t                                         clientTag{0};          // +36
    uint32_t                                         locale{0};             // +40
    uint32_t                                         serverMode{0};         // +44 (1=Gateway, 2=Agent, 3=Download)
    uint32_t                                         activeSessionId{0};    // +48
    bool                                             isConnected{false};    // +52
    uint32_t                                         loginToken{0};         // +56
    std::string                                      agentIp;               // +60
    uint16_t                                         agentPort{0};          // +88
    uint16_t                                         gatewayPort{0};        // +152
    uint32_t                                         lastActivityTick{0};   // +256
    uint32_t                                         patchStartTick{0};     // +212
    uint32_t                                         patchTargetVersion{0}; // +216
    std::list<DownloadPatchFile*>                    patchFiles;            // +220
    std::string                                      gatewayIp;             // +124
    std::string                                      username;              // +156
    std::string                                      password;              // +184
    std::string                                      clientRootDir;         // +316
    CFileTransMgr<CUncompZlib, CPackerFM>            fileTransMgr;          // +260
    bool                                             shuttingDown{false};   // +344
    bool                                             fileMgrReady{false};   // +345
    IQue<CMsg*>*                                     gameRecvQueue{nullptr}; // +348
    std::vector<ArticleEntry>                        articles;              // +444
    std::string                                      noticeTitle;           // +464
    std::string                                      noticeText;            // +492
    std::string                                      peerHostFqdn;          // +544
    uint32_t                                         peerHostAddrBe{0};     // +540
    bool                                             useQueueDispatch{false}; // +460
    uint8_t                                          peerMatrixIndex{0};    // +574
    uint32_t                                         peerPingToken{0};      // +576
    uint16_t                                         peerRelayPort{0};      // +572
    std::vector<uint16_t>                            peerMatrix;            // +580
    uint8_t                                          peerMatrixSize{0};
    CQue<PeerSessionContext*>                        peerPingQueue;
    uint32_t                                         captchaResult[2]{};
    uint8_t                                          captchaFlags{0};
    uint16_t                                         captchaSize{0};
    std::vector<uint8_t>                             captchaImage;
};

// VA: 0x004CE3F0..0x004D0830
class CClientProcess : public CServiceObject {
public:
    static constexpr const char* kClassName = "CClientProcess";

    // VA: 0x004CE3F0
    CClientProcess();

    // VA: 0x004CE450
    ~CClientProcess() override;

    // VA: 0x004CE520
    const char* GetClassNameStr() const noexcept { return kClassName; }

    // VA: 0x004CE560
    int32_t Start(int32_t param1 = 0, int32_t param2 = 0) override;

    // VA: 0x004CE710
    int32_t Stop() override;

    // VA: 0x004CE6B0
    uint32_t RunWorker(const volatile int32_t* stopFlag, int32_t param) override;

    // VA: 0x004CE720
    virtual void DispatchMessage(CMsg* msg, CMassiveMsg* massive);

    void SetNotifyHwnd(HWND hwnd) noexcept { m_notifyHwnd = hwnd; }
    void SetSharedState(ClientNetSharedState* state, ClientNetPatchProgress* patch) noexcept {
        m_shared = state;
        m_patch  = patch;
    }
    // Called with true before a patch opens the client containers and with
    // false once the last file is in, so the launcher can let go of Media.pk2.
    void SetPatchContainerHook(std::function<void(bool)> hook) { m_patchContainerHook = std::move(hook); }
    // Called on the network thread as soon as the patch file list is parsed,
    // i.e. before the download session connects and builds its requests. The
    // resume record has to be applied here: the UI thread runs the dialog's
    // `Begin` only after 0x13F1 is posted, which is later than the identify of
    // the download server, so flags set from the dialog were always too late.
    // The argument is the patch version the record is keyed by.
    void SetPatchFileListHook(std::function<void(uint32_t)> hook) { m_patchFileListHook = std::move(hook); }

private:
    using HandlerFn = void (CClientProcess::*)(CMsg*, CMassiveMsg*);

    void DispatchReadBytes(CMsg* msg, CMassiveMsg* massive, void* dst, size_t len);
    void DispatchReadAnsi(CMsg* msg, CMassiveMsg* massive, std::string& out);
    void PostClientNotify(UINT wmMsg, WPARAM wParam, LPARAM lParam);

    // Handlers matching VAs 0x004CE840..0x004D0830
    void OnSessionConnected(CMsg* msg, CMassiveMsg* massive);     // 0x1001
    void OnSessionDisconnected(CMsg* msg, CMassiveMsg* massive);  // 0x1002
    void OnSessionAuthenticated(CMsg* msg, CMassiveMsg* massive); // 0x1003 (VA: 0x004CE8C0)
    void OnKeepAliveTimer(CMsg* msg, CMassiveMsg* massive);       // 0x1005
    void OnMsgServerIdentify(CMsg* msg, CMassiveMsg* massive);    // 0x2001
    void OnMsgPatchInfo(CMsg* msg, CMassiveMsg* massive);         // 0xA100
    void OnMsgArticleList(CMsg* msg, CMassiveMsg* massive);       // 0xA104
    void OnMsgLoginResult(CMsg* msg, CMassiveMsg* massive);       // 0xA102
    void OnMsgAgentAuthAck(CMsg* msg, CMassiveMsg* massive);      // 0xA103 (VA: 0x004CF7A0)
    void OnMsgNotice(CMsg* msg, CMassiveMsg* massive);            // captcha image (VA: 0x004D01E0)
    void OnMsgDownloadComplete(CMsg* msg, CMassiveMsg* massive);  // 0xA004
    void OnMsgMassiveChunk(CMsg* msg, CMassiveMsg* massive);      // 0x600D
    void OnMsgDownloadProgress(CMsg* msg, CMassiveMsg* massive);  // 0x6902
    void OnFileProgress(uint32_t sessionId, uint32_t receivedBytes);
    static void FileProgressThunk(void* context, uint32_t sessionId, uint32_t receivedBytes);
    void OnMsgCertStepA(CMsg* msg, CMassiveMsg* massive);         // 0x2F01
    void OnMsgCertStepB(CMsg* msg, CMassiveMsg* massive);         // 0x2F02
    void OnMsgCaptchaData(CMsg* msg, CMassiveMsg* massive);       // 0x2322
    void OnMsgCaptchaAck(CMsg* msg, CMassiveMsg* massive);        // 0xA323
    void OnMsgPeerMatrix(CMsg* msg, CMassiveMsg* massive);        // 0x200F
    void OnMsgPeerPing(CMsg* msg, CMassiveMsg* massive);          // 0x2013
    void OnMsgPeerUnlink(CMsg* msg, CMassiveMsg* massive);        // 0x200E
    void OnForwardToGame(CMsg* msg, CMassiveMsg* massive);        // default handler (VA: 0x004CE840)
    void OnMsgNoOp(CMsg* msg, CMassiveMsg* massive);

    static void CALLBACK KeepAliveTimerProc(UINT timerId, UINT msg, DWORD_PTR dwUser, DWORD_PTR dw1, DWORD_PTR dw2);

    HWND                    m_notifyHwnd{nullptr}; // +76
    MMRESULT                m_timerId{0};          // +80
    int32_t                 m_identified{0};       // +84
    CMassiveMsg*            m_activeMassive{nullptr}; // +88
    std::vector<HandlerFn>  m_handlers;
    ClientNetSharedState*   m_shared{nullptr};
    ClientNetPatchProgress* m_patch{nullptr};
    std::function<void(bool)> m_patchContainerHook;
    std::function<void(uint32_t)> m_patchFileListHook;
};
