// Native File: JMX_Library/NetEngine/ClientProcess.cpp
// RTTI Class: CClientProcess (0x00E1B454)
// VAs: 0x004CE3F0..0x004D0830

#include "ClientProcess.h"
#include "NetEngine.h"

#include <algorithm>
#include <cstring>
#include <vector>

#pragma comment(lib, "winmm.lib")

namespace {

std::string FormatNoticeTimestamp(const SYSTEMTIME& st) {
    char buf[64]{};
    std::snprintf(
        buf,
        sizeof(buf),
        "%04u-%02u-%02u %02u:%02u:%02u",
        st.wYear,
        st.wMonth,
        st.wDay,
        st.wHour,
        st.wMinute,
        st.wSecond);
    return buf;
}

} // namespace

// VA: 0x004CE3F0
CClientProcess::CClientProcess() {
    m_handlers.assign(65536, &CClientProcess::OnMsgNoOp);
}

// VA: 0x004CE450
CClientProcess::~CClientProcess() {
    Stop();
    if (m_activeMassive) {
        delete m_activeMassive;
        m_activeMassive = nullptr;
    }
}

void CALLBACK CClientProcess::KeepAliveTimerProc(
    UINT /*timerId*/, UINT /*msg*/, DWORD_PTR dwUser, DWORD_PTR /*dw1*/, DWORD_PTR /*dw2*/) {
    auto* engine = reinterpret_cast<CNetEngine*>(dwUser);
    if (!engine) {
        engine = CNetEngine::Global();
    }
    if (engine) {
        if (IQue<CMsg*>* q = engine->GetRecvQue(0)) {
            if (CMsg* msg = engine->AllocMsg(0)) {
                msg->SetMsgID(0x1005u);
                q->Post(msg);
            }
        }
    }
}

// VA: 0x004CE560
int32_t CClientProcess::Start(int32_t /*param1*/, int32_t param2) {
    if (!m_pNetEngine) {
        m_pNetEngine = CNetEngine::Global();
    }
    m_serviceId = param2;

    std::fill(m_handlers.begin(), m_handlers.end(), &CClientProcess::OnForwardToGame);
    m_handlers[0x1001u] = &CClientProcess::OnSessionConnected;
    m_handlers[0x1002u] = &CClientProcess::OnSessionDisconnected;
    m_handlers[0x1003u] = &CClientProcess::OnSessionAuthenticated;
    m_handlers[0x1005u] = &CClientProcess::OnKeepAliveTimer;
    m_handlers[0x2001u] = &CClientProcess::OnMsgServerIdentify;
    m_handlers[0x200Eu] = &CClientProcess::OnMsgPeerUnlink;
    m_handlers[0x200Fu] = &CClientProcess::OnMsgPeerMatrix;
    m_handlers[0x2013u] = &CClientProcess::OnMsgPeerPing;
    m_handlers[0x2322u] = &CClientProcess::OnMsgNotice;
    m_handlers[0x2F01u] = &CClientProcess::OnMsgCertStepA;
    m_handlers[0x2F02u] = &CClientProcess::OnMsgCertStepB;
    m_handlers[0x600Du] = &CClientProcess::OnMsgMassiveChunk;
    m_handlers[0x6902u] = &CClientProcess::OnMsgDownloadProgress;
    m_handlers[0xA004u] = &CClientProcess::OnMsgDownloadComplete;
    m_handlers[0xA100u] = &CClientProcess::OnMsgPatchInfo;
    m_handlers[0xA102u] = &CClientProcess::OnMsgLoginResult;
    m_handlers[0xA103u] = &CClientProcess::OnMsgAgentAuthAck;
    m_handlers[0xA104u] = &CClientProcess::OnMsgArticleList;
    m_handlers[0xA323u] = &CClientProcess::OnMsgCaptchaAck;

    m_identified = 0;
    if (CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global()) {
        engine->SetFileProgressObserver(&CClientProcess::FileProgressThunk, this);
    }
    m_timerId = timeSetEvent(
        1666u,
        1000u,
        &CClientProcess::KeepAliveTimerProc,
        reinterpret_cast<DWORD_PTR>(m_pNetEngine ? m_pNetEngine : CNetEngine::Global()),
        TIME_PERIODIC);
    return 1;
}

// VA: 0x004CE710
int32_t CClientProcess::Stop() {
    if (CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global()) {
        engine->SetFileProgressObserver(nullptr, nullptr);
    }
    if (m_timerId != 0) {
        timeKillEvent(m_timerId);
        m_timerId = 0;
    }
    if (CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global()) {
        if (IQue<CMsg*>* recvQue = engine->GetRecvQue(engine->GetDefaultRecvQueID())) {
            recvQue->Post(nullptr);
        }
    }
    return 1;
}

// VA: 0x004CE6B0
uint32_t CClientProcess::RunWorker(const volatile int32_t* stopFlag, int32_t /*param*/) {
    CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
    if (!engine) {
        return 0;
    }
    IQue<CMsg*>* recvQue = engine->GetRecvQue(engine->GetDefaultRecvQueID());
    if (!recvQue) {
        return 0;
    }
    while (!stopFlag || !*stopFlag) {
        CMsg* msg = nullptr;
        if (recvQue->Pop(&msg, INFINITE, 0) == 0) {
            break;
        }
        if (msg) {
            DispatchMessage(msg, nullptr);
        }
    }
    return 0;
}

// VA: 0x004CE720
void CClientProcess::DispatchMessage(CMsg* msg, CMassiveMsg* massive) {
    uint16_t opcode = 0;
    if (msg) {
        opcode = msg->GetMsgID();
    } else if (massive) {
        opcode = massive->GetMsgID();
    }
    HandlerFn fn = m_handlers[opcode];
    if ((opcode & 0x3000u) == 0 && m_shared && m_shared->peerMatrixSize > 0) {
        uint8_t  senderIdx = 0;
        uint16_t peerToken = 0;
        DispatchReadBytes(msg, massive, &senderIdx, sizeof(senderIdx));
        DispatchReadBytes(msg, massive, &peerToken, sizeof(peerToken));
        const size_t stride   = static_cast<size_t>(m_shared->peerMatrixSize) + 1u;
        const size_t idx      = static_cast<size_t>(senderIdx) + static_cast<size_t>(m_shared->peerMatrixIndex) * stride;
        const uint16_t expect = (idx < m_shared->peerMatrix.size()) ? m_shared->peerMatrix[idx] : 0xFFFFu;
        if (expect != peerToken) {
            return;
        }
    }
    (this->*fn)(msg, massive);
    if (fn != &CClientProcess::OnForwardToGame && fn != &CClientProcess::OnMsgNoOp) {
        if (msg) {
            msg->FlushReadToWrite();
            if (CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global()) {
                engine->FreeMsg(msg);
            }
        } else if (massive) {
            massive->ReleaseChunks();
        }
    } else if (fn == &CClientProcess::OnForwardToGame && (!m_shared || !m_shared->useQueueDispatch || !m_shared->gameRecvQueue)) {
        // When not using queue dispatch, PostClientNotify sent WM 0x13F0 synchronously/async to HWND.
    } else if (fn == &CClientProcess::OnForwardToGame && massive) {
        massive->ReleaseChunks();
    }
}

void CClientProcess::DispatchReadBytes(CMsg* msg, CMassiveMsg* massive, void* dst, size_t len) {
    if (msg) {
        msg->ReadBytes(dst, len);
    } else if (massive) {
        massive->ReadBytes(dst, len);
    }
}

void CClientProcess::DispatchReadAnsi(CMsg* msg, CMassiveMsg* massive, std::string& out) {
    if (msg) {
        msg->ReadAnsiString(out);
    } else if (massive) {
        massive->ReadAnsiString(out);
    }
}

// VA: 0x004D0290
void CClientProcess::PostClientNotify(UINT wmMsg, WPARAM wParam, LPARAM lParam) {
    if (m_shared && m_shared->useQueueDispatch && m_shared->gameRecvQueue) {
        if (CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global()) {
            if (CMsg* m = engine->AllocMsg(0)) {
                m->SetMsgID(static_cast<uint16_t>(wmMsg - WM_USER));
                m->WriteUInt32(static_cast<uint32_t>(wParam));
                m->WriteUInt32(static_cast<uint32_t>(lParam));
                m_shared->gameRecvQueue->Post(m);
            }
        }
        return;
    }
    if (m_notifyHwnd) {
        PostMessageA(m_notifyHwnd, wmMsg, wParam, lParam);
    }
}

// VA: 0x004CE840
// VA: 0x004CE8A0 (0x1001 raw transport connect notify)
void CClientProcess::OnSessionConnected(CMsg* msg, CMassiveMsg* /*massive*/) {
    if (msg) {
        uint32_t sid  = 0;
        uint32_t code = 0;
        msg->ReadUInt32(sid);
        msg->ReadUInt32(code);
    }
}

// VA: 0x004CE8C0 (0x1003 handshake authenticated -> send 0x2001 client module identify)
void CClientProcess::OnSessionAuthenticated(CMsg* msg, CMassiveMsg* /*massive*/) {
    uint32_t sid  = 0;
    uint32_t code = 0;
    if (msg) {
        msg->ReadUInt32(sid);
        msg->ReadUInt32(code);
    }
    CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
    if (!engine || !m_shared || sid == 0) {
        return;
    }
    CMsg* identify = engine->AllocMsg(1);
    if (!identify) {
        return;
    }
    identify->SetMsgID(0x2001u);
    identify->WriteAnsiString(m_shared->serviceName);
    identify->WriteUInt8(0u);
    engine->SendMsg(sid, identify);
    engine->FreeMsg(identify);
}

// VA: 0x004CE840 (default game-packet forwarder to gameRecvQueue / WM 0x13F0)
void CClientProcess::OnForwardToGame(CMsg* msg, CMassiveMsg* massive) {
    if (m_shared && m_shared->useQueueDispatch && m_shared->gameRecvQueue) {
        if (msg) {
            m_shared->gameRecvQueue->Post(msg);
        } else if (massive) {
            if (CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global()) {
                if (CMsg* packed = engine->AllocMsg(0)) {
                    packed->SetMsgID(massive->GetMsgID());
                    const size_t total = massive->TotalDataBytes();
                    if (total == 0 || packed->EnsureCapacity(total + CMsg::kHeaderSize)) {
                        if (total > 0) {
                            std::vector<uint8_t> tmp(total);
                            massive->ReadBytes(tmp.data(), total);
                            packed->WriteBytes(tmp.data(), total);
                        }
                        m_shared->gameRecvQueue->Post(packed);
                    } else {
                        engine->FreeMsg(packed);
                    }
                }
            }
        }
        return;
    }
    if (msg) {
        PostClientNotify(0x13F0u, 0, reinterpret_cast<LPARAM>(msg));
    } else if (massive) {
        PostClientNotify(0x13F0u, 1, reinterpret_cast<LPARAM>(massive));
    }
}

// VA: 0x004CE950
void CClientProcess::OnSessionDisconnected(CMsg* msg, CMassiveMsg* /*massive*/) {
    uint32_t sid    = 0;
    uint32_t reason = 0;
    if (msg) {
        msg->ReadUInt32(sid);
        msg->ReadUInt32(reason);
    }
    const bool isActiveSession = !m_shared || sid == 0 || m_shared->activeSessionId == 0 || sid == m_shared->activeSessionId;
    CNetEngine::EmitDiagLog(
        "Net: SessionDisconnected sid=%u reason=%u activeSid=%u isActive=%d shuttingDown=%d mode=%u",
        sid,
        reason,
        m_shared ? m_shared->activeSessionId : 0u,
        isActiveSession ? 1 : 0,
        (m_shared && m_shared->shuttingDown) ? 1 : 0,
        m_shared ? m_shared->serverMode : 0u);
    if (isActiveSession) {
        if (m_shared) {
            m_shared->activeSessionId = 0;
            m_shared->isConnected     = false;
        }
        m_identified = 0;
    }
    if (m_patch && m_patch->active) {
        m_patch->active = 0;
        PostClientNotify(0x13F9u, 4, 0);
    } else if (isActiveSession && (!m_shared || !m_shared->shuttingDown)) {
        PostClientNotify(0x13FBu, 0, 0);
    }
    if (m_shared && isActiveSession) {
        m_shared->shuttingDown = false;
    }
    if (m_activeMassive) {
        m_activeMassive->ReleaseChunks();
    }
}

// VA: 0x004CF990
void CClientProcess::OnKeepAliveTimer(CMsg* /*msg*/, CMassiveMsg* /*massive*/) {
    if (!m_identified || !m_shared || !m_shared->activeSessionId) {
        return;
    }
    if (GetTickCount() - m_shared->lastActivityTick < 5000u) {
        return;
    }
    if (CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global()) {
        if (CMsg* ping = engine->AllocMsg(0)) {
            ping->SetMsgID(0x2002u);
            engine->SendMsg(m_shared->activeSessionId, ping);
            engine->FreeMsg(ping);
            m_shared->lastActivityTick = GetTickCount();
        }
    }
}

// VA: 0x004CE9D0
void CClientProcess::OnMsgServerIdentify(CMsg* msg, CMassiveMsg* massive) {
    if (!m_shared || !msg) {
        return;
    }
    std::string serverName;
    uint8_t     flag = 0;
    DispatchReadAnsi(msg, massive, serverName);
    DispatchReadBytes(msg, massive, &flag, sizeof(flag));
    m_shared->activeSessionId = msg->GetSessionID();
    m_identified              = 1;

    CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
    CNetEngine::EmitDiagLog(
        "Net: 0x2001 ServerIdentify name='%s' flag=%u sid=%u mode=%u",
        serverName.c_str(),
        static_cast<unsigned>(flag),
        msg->GetSessionID(),
        m_shared->serverMode);
    if (serverName == "GatewayServer") {
        m_shared->serverMode = 1;
        if (engine) {
            if (CMsg* out = engine->AllocMsg(1)) {
                out->SetMsgID(0x6100u);
                out->WriteUInt8(m_shared->serviceType);
                out->WriteAnsiString(m_shared->serviceName);
                out->WriteUInt32(m_shared->version);
                engine->SendMsg(msg->GetSessionID(), out);
                engine->FreeMsg(out);
                m_shared->lastActivityTick = GetTickCount();
            }
        }
    } else if (serverName == "AgentServer") {
        m_shared->serverMode = 2;
        uint8_t mac[6]{};
        if (engine) {
            const bool macOk = engine->GetPeerMacAddress(m_shared->activeSessionId, mac);
            if (CMsg* out = engine->AllocMsg(1)) {
                out->SetMsgID(0x6103u);
                out->WriteUInt32(m_shared->loginToken);
                out->WriteAnsiString(m_shared->username);
                out->WriteAnsiString(m_shared->password);
                out->WriteUInt8(m_shared->serviceType);
                out->WriteBytes(mac, sizeof(mac));
                const int32_t sendRc = engine->SendMsg(msg->GetSessionID(), out);
                engine->FreeMsg(out);
                m_shared->lastActivityTick = GetTickCount();
                CNetEngine::EmitDiagLog(
                    "Net: Sent 0x6103 AgentAuth sid=%u token=%u user='%s' svc=%u macOk=%d mac=%02X:%02X:%02X:%02X:%02X:%02X sendRc=0x%X",
                    msg->GetSessionID(),
                    m_shared->loginToken,
                    m_shared->username.c_str(),
                    static_cast<unsigned>(m_shared->serviceType),
                    macOk ? 1 : 0,
                    mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
                    static_cast<unsigned>(sendRc));
            }
        }
    } else if (serverName == "DownloadServer") {
        if (m_patch) {
            m_patch->active          = 1;
            m_patch->totalFiles      = 0;
            m_patch->overallPercent  = 0;
            m_patch->currentFile     = nullptr;
            m_patch->currentFilePercent = 0;
            m_patch->clientRoot      = m_shared->clientRootDir;
        }
        std::list<FileTransferRequest> reqs;
        for (DownloadPatchFile* pf : m_shared->patchFiles) {
            if (!pf) continue;
            std::memset(pf->fullDestPath, 0, sizeof(pf->fullDestPath));
            std::string root = m_patch ? m_patch->clientRoot : "";
            if (pf->packedFlag) {
                std::strncpy(pf->fullDestPath, pf->dirPath, sizeof(pf->fullDestPath) - 1);
                if (pf->fullDestPath[0] != '\0') {
                    std::strncat(pf->fullDestPath, "\\", sizeof(pf->fullDestPath) - std::strlen(pf->fullDestPath) - 1);
                }
            } else {
                // Every non-packed payload is staged under TempPath, root and
                // nested alike, and listed in Replace.pk. The helper imports
                // archive-backed paths into the matching pk2 and moves the rest.
                const bool helper = _stricmp(pf->fileName, "Replacer.exe") == 0 ||
                                    _stricmp(pf->fileName, "SMCReplacer.exe") == 0;
                if (!root.empty()) {
                    std::strncat(pf->fullDestPath, root.c_str(), sizeof(pf->fullDestPath) - std::strlen(pf->fullDestPath) - 1);
                }
                if (!helper) {
                    if (pf->fullDestPath[0] != '\0') {
                        std::strncat(pf->fullDestPath, "\\", sizeof(pf->fullDestPath) - std::strlen(pf->fullDestPath) - 1);
                    }
                    std::strncat(pf->fullDestPath, "TempPath", sizeof(pf->fullDestPath) - std::strlen(pf->fullDestPath) - 1);
                }
                if (pf->dirPath[0] != '\0' && std::strcmp(pf->dirPath, ".") != 0) {
                    if (pf->fullDestPath[0] != '\0') {
                        std::strncat(pf->fullDestPath, "\\", sizeof(pf->fullDestPath) - std::strlen(pf->fullDestPath) - 1);
                    }
                    std::strncat(pf->fullDestPath, pf->dirPath, sizeof(pf->fullDestPath) - std::strlen(pf->fullDestPath) - 1);
                }
                if (pf->fullDestPath[0] != '\0') {
                    std::strncat(pf->fullDestPath, "\\", sizeof(pf->fullDestPath) - std::strlen(pf->fullDestPath) - 1);
                }
            }
            std::strncat(pf->fullDestPath, pf->fileName, sizeof(pf->fullDestPath) - std::strlen(pf->fullDestPath) - 1);

            FileTransferRequest r{};
            r.fileIndex    = pf->fileIndex;
            r.destPath     = pf->fullDestPath;
            r.expectedSize = pf->sizeBytes;
            r.flags        = static_cast<uint8_t>((pf->packedFlag ? 2u : 0u) | 1u);
            r.userEntry    = pf;
            // A resumed file is already on disk with the recorded write time
            // (DownloadMgr.cpp:358-379 drops it from the reference's patch list).
            // It is skipped instead, because Replace.pk is built from this list.
            if (pf->alreadyReceived == 0) {
                reqs.push_back(r);
            }
        }
        if (reqs.empty()) {
            // Either the server announced no files or every one of them is
            // already on disk from an interrupted run of the same version. The
            // second case is a finished patch: report it as such so the launcher
            // writes Replace.pk and runs the helper, instead of showing the
            // "patch failed" box the empty list otherwise produces.
            if (!m_shared->patchFiles.empty() && m_patch) {
                m_patch->active             = 0;
                m_patch->totalFiles         = static_cast<uint32_t>(m_shared->patchFiles.size());
                m_patch->completedFiles     = m_patch->totalFiles;
                m_patch->overallPercent     = 100;
                m_patch->currentFilePercent = 100;
                if (engine) {
                    engine->DestroySession(m_shared->activeSessionId, 1);
                    engine->FlushOutbound();
                }
                m_shared->shuttingDown = true;
                PostClientNotify(0x13F8u, 0, m_shared->patchTargetVersion);
                return;
            }
            PostClientNotify(0x13F9u, 2, 0);
        } else {
            const int32_t rc = m_shared->fileTransMgr.StartTransfers(m_shared->activeSessionId, reqs);
            if (rc > 0 && m_patch) {
                const uint32_t total = static_cast<uint32_t>(m_shared->patchFiles.size());
                m_patch->totalFiles     = total;
                m_patch->overallPercent = 0;
                m_patch->completedFiles = 0;
                if (const auto* cur = m_shared->fileTransMgr.PeekCurrent()) {
                    m_patch->currentFile = static_cast<DownloadPatchFile*>(cur->userEntry);
                }
                m_patch->currentFilePercent = 0;
            }
            PostClientNotify(0x13F5u, 0, 0);
        }
    } else if (engine) {
        engine->DestroySession(msg->GetSessionID(), 1);
        m_shared->shuttingDown = true;
    }
}

// VA: 0x004CF0C0
void CClientProcess::OnMsgPatchInfo(CMsg* msg, CMassiveMsg* massive) {
    if (!m_shared) {
        return;
    }
    uint8_t result = 0;
    DispatchReadBytes(msg, massive, &result, sizeof(result));
    CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
    if (result == 1) {
        // sub_40BB50 posts 0x13F1/1 after the article list when no patch was
        // announced; the shard request goes out here either way.
        if (engine) {
            if (CMsg* req = engine->AllocMsg(0)) {
                req->SetMsgID(0x6104u);
                req->WriteUInt8(m_shared->serviceType);
                engine->SendMsg(m_shared->activeSessionId, req);
                engine->FreeMsg(req);
            }
        }
        return;
    }

    uint8_t errCode = 0;
    DispatchReadBytes(msg, massive, &errCode, sizeof(errCode));
    if (errCode == 2) {
        // The patch context only carries a client root once a patch start
        // message arrived; the shared state holds the launcher directory from
        // StartupAndConnect, so fall back to it.
        const std::string& clientRoot =
            (m_patch && !m_patch->clientRoot.empty()) ? m_patch->clientRoot : m_shared->clientRootDir;
        // Packed records are written straight into the pk2 archives, so the
        // launcher releases its own Media container for the duration.
        if (m_patchContainerHook) {
            m_patchContainerHook(true);
        }
        if (!m_shared->fileTransMgr.Initialize(engine, clientRoot)) {
            if (m_patchContainerHook) {
                m_patchContainerHook(false);
            }
            PostClientNotify(WM_CLOSE, 0, 0);
            return;
        }
        // Parse patch server host/port + patch files
        DispatchReadAnsi(msg, massive, m_shared->gatewayIp);
        DispatchReadBytes(msg, massive, &m_shared->gatewayPort, sizeof(m_shared->gatewayPort));
        DispatchReadBytes(msg, massive, &m_shared->patchTargetVersion, sizeof(m_shared->patchTargetVersion));
        uint8_t hasFile = 0;
        DispatchReadBytes(msg, massive, &hasFile, sizeof(hasFile));
        while (hasFile == 1) {
            auto* pf = new DownloadPatchFile{};
            DispatchReadBytes(msg, massive, &pf->fileIndex, sizeof(pf->fileIndex));
            std::string fn;
            std::string dp;
            DispatchReadAnsi(msg, massive, fn);
            DispatchReadAnsi(msg, massive, dp);
            std::strncpy(pf->fileName, fn.c_str(), sizeof(pf->fileName) - 1);
            std::strncpy(pf->dirPath, dp.c_str(), sizeof(pf->dirPath) - 1);
            DispatchReadBytes(msg, massive, &pf->sizeBytes, sizeof(pf->sizeBytes));
            DispatchReadBytes(msg, massive, &pf->packedFlag, sizeof(pf->packedFlag));
            m_shared->patchFiles.push_back(pf);
            DispatchReadBytes(msg, massive, &hasFile, sizeof(hasFile));
        }
        m_shared->fileMgrReady = true;
        // The resume record has to be applied before the download session opens:
        // that session identifies itself and builds its request list on this
        // thread, while the dialog's `Begin` cannot run until the 0x13F1 below
        // has been processed by the UI thread.
        if (m_patchFileListHook) {
            m_patchFileListHook(m_shared->patchTargetVersion);
        }
        if (engine) {
            if (CMsg* req = engine->AllocMsg(0)) {
                req->SetMsgID(0x6104u);
                req->WriteUInt32(m_shared->serviceType);
                engine->SendMsg(m_shared->activeSessionId, req);
                engine->FreeMsg(req);
            }
        }
        // The patch list names the download server; the launcher opens that
        // session itself, and the transfer starts when the server identifies
        // itself as "DownloadServer" (OnMsgServerIdentify). The gateway ack
        // above must go out first, while activeSessionId still points at the
        // gateway.
        if (engine && !m_shared->gatewayIp.empty() && m_shared->gatewayPort != 0) {
            const uint32_t patchSession =
                engine->ConnectHost(m_shared->gatewayIp.c_str(), m_shared->gatewayPort, nullptr, 0, 0);
            if (patchSession != 0) {
                m_shared->activeSessionId = patchSession;
                m_shared->isConnected     = true;
                m_shared->shuttingDown    = false;
            }
        }
    } else {
        if (engine) {
            engine->DestroySession(massive ? massive->GetSessionID() : (msg ? msg->GetSessionID() : 0), 1);
        }
        m_shared->shuttingDown = true;
        WPARAM notifyCode = 4;
        if (errCode == 4) notifyCode = 3;
        else if (errCode == 5) notifyCode = 5;
        PostClientNotify(0x13F1u, notifyCode, 0);
    }
}

// VA: 0x004CF500
void CClientProcess::OnMsgLoginResult(CMsg* msg, CMassiveMsg* massive) {
    (void)massive;
    if (!m_shared || !msg) {
        return;
    }
    uint8_t result = 0;
    msg->ReadUInt8(result);
    CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
    if (result == 1) {
        msg->ReadUInt32(m_shared->loginToken);
        msg->ReadAnsiString(m_shared->agentIp);
        msg->ReadUInt16(m_shared->agentPort);
        if (engine) {
            engine->DestroySession(msg->GetSessionID(), 1);
        }
        m_shared->shuttingDown = true;
        const uint32_t agentSid =
            engine ? engine->ConnectHost(m_shared->agentIp.c_str(), m_shared->agentPort, nullptr, 0, 0) : 0u;
        m_shared->activeSessionId = agentSid;
        m_shared->isConnected     = (agentSid != 0);
        CNetEngine::EmitDiagLog(
            "Net: 0xA102 LoginResult OK token=%u agent=%s:%u agentSid=%u",
            m_shared->loginToken,
            m_shared->agentIp.c_str(),
            static_cast<unsigned>(m_shared->agentPort),
            agentSid);
        if (agentSid != 0) {
            m_shared->shuttingDown = false;
        } else {
            PostClientNotify(0x13F3u, 0, 9);
        }
        return;
    }

    uint8_t failType = 0;
    msg->ReadUInt8(failType);
    CNetEngine::EmitDiagLog("Net: 0xA102 LoginResult FAIL result=%u failType=%u", result, failType);
    switch (failType) {
        case 1: {
            uint32_t cur = 0, maxTry = 0;
            msg->ReadUInt32(cur);
            msg->ReadUInt32(maxTry);
            PostClientNotify(0x13F3u, (cur & 0xFFFFu) | ((maxTry & 0xFFFFu) << 16), 2);
            break;
        }
        case 2: {
            uint8_t banCode = 0;
            msg->ReadUInt8(banCode);
            if (banCode == 1) {
                msg->ReadAnsiString(m_shared->noticeTitle);
                SYSTEMTIME st{};
                msg->ReadUInt16(st.wYear);
                msg->ReadUInt16(st.wMonth);
                msg->ReadUInt16(st.wDay);
                msg->ReadUInt16(st.wHour);
                msg->ReadUInt16(st.wMinute);
                msg->ReadUInt16(st.wSecond);
                m_shared->noticeText = FormatNoticeTimestamp(st);
            }
            PostClientNotify(0x13F3u, banCode, 3);
            break;
        }
        case 3: PostClientNotify(0x13F3u, 0, 4); break;
        case 4: PostClientNotify(0x13F3u, 0, 5); break;
        case 5: PostClientNotify(0x13F3u, 0, 6); break;
        case 6: PostClientNotify(0x13F3u, 0, 7); break;
        case 7: PostClientNotify(0x13F3u, 0, 8); break;
        case 8: PostClientNotify(0x13F3u, 0, 11); break;
        case 9: PostClientNotify(0x13F3u, 0, 13); break;
        case 10: PostClientNotify(0x13F3u, 0, 14); break;
        case 11: PostClientNotify(0x13F3u, 0, 15); break;
        case 12: PostClientNotify(0x13F3u, 0, 16); break;
        default: PostClientNotify(0x13F3u, failType, 0); break;
    }
}

// VA: 0x004CFEC0
// 0xA104: the gateway sends the launcher article list after the client reports
// its patch state with 0x6104. Wire format: u8 count, then per entry
// [u16 len + title][u16 len + body][6 x u16 timestamp][u32 checksum].
bool ParseArticleList(const uint8_t* data, size_t bytes, std::vector<ArticleEntry>& out) {
    out.clear();
    if (!data || bytes < 1) {
        return false;
    }
    size_t pos = 0;
    const uint8_t count = data[pos++];
    for (uint8_t index = 0; index < count; ++index) {
        auto readString = [&](std::string& target) {
            if (pos + 2 > bytes) {
                return false;
            }
            uint16_t length = 0;
            std::memcpy(&length, data + pos, sizeof(length));
            pos += 2;
            if (pos + length > bytes) {
                return false;
            }
            target.assign(reinterpret_cast<const char*>(data + pos), length);
            pos += length;
            return true;
        };
        auto readValue = [&](void* target, size_t length) {
            if (pos + length > bytes) {
                return false;
            }
            std::memcpy(target, data + pos, length);
            pos += length;
            return true;
        };
        ArticleEntry entry;
        if (!readString(entry.title) || !readString(entry.body) ||
            !readValue(&entry.year, sizeof(entry.year)) ||
            !readValue(&entry.month, sizeof(entry.month)) ||
            !readValue(&entry.day, sizeof(entry.day)) ||
            !readValue(&entry.hour, sizeof(entry.hour)) ||
            !readValue(&entry.minute, sizeof(entry.minute)) ||
            !readValue(&entry.second, sizeof(entry.second)) ||
            !readValue(&entry.checksum, sizeof(entry.checksum))) {
            out.clear();
            return false;
        }
        out.push_back(std::move(entry));
    }
    return true;
}

void CClientProcess::OnMsgArticleList(CMsg* msg, CMassiveMsg* massive) {
    if (!m_shared) {
        return;
    }
    m_shared->articles.clear();
    std::vector<uint8_t> payload;
    if (msg) {
        const uint16_t readPos  = msg->ReadPos();
        const uint16_t writePos = msg->WritePos();
        if (writePos > readPos) {
            payload.assign(msg->Data() + readPos, msg->Data() + writePos);
        }
    } else if (massive) {
        const size_t total = massive->TotalDataBytes();
        payload.resize(total);
        if (total > 0) {
            massive->ReadBytes(payload.data(), total);
        }
    }
    if (!ParseArticleList(payload.data(), payload.size(), m_shared->articles)) {
        return;
    }
    PostClientNotify(0x13F4u, 0, 0);
    // sub_40BB50: the article reply decides which client notification follows.
    // A prepared patch session reports the download init with the target
    // version; otherwise the launcher runs the DirectX gate that shows START.
    if (m_shared->fileMgrReady) {
        PostClientNotify(0x13F1u, 2, m_shared->patchTargetVersion);
    } else {
        PostClientNotify(0x13F1u, 1, 0);
    }
}

// VA: 0x004CFA20
void CClientProcess::OnMsgDownloadProgress(CMsg* msg, CMassiveMsg* /*massive*/) {
    if (!msg || !m_patch || !m_patch->currentFile) {
        return;
    }
    uint32_t unused = 0;
    uint32_t bytes  = 0;
    msg->ReadUInt32(unused);
    msg->ReadUInt32(bytes);
    const uint32_t total       = m_patch->currentFile->sizeBytes;
    m_patch->currentFilePercent =
        total ? static_cast<uint8_t>((static_cast<uint64_t>(bytes) * 100u) / total) : 0;
    PostClientNotify(0x13F6u, 0, reinterpret_cast<LPARAM>(m_patch));
}

// The network thread calls this after each 0x1001 chunk. Only one 0x13F6 is
// posted per whole percent so a multi-megabyte file does not flood the UI queue.
void CClientProcess::FileProgressThunk(void* context, uint32_t sessionId, uint32_t receivedBytes) {
    static_cast<CClientProcess*>(context)->OnFileProgress(sessionId, receivedBytes);
}

void CClientProcess::OnFileProgress(uint32_t /*sessionId*/, uint32_t receivedBytes) {
    if (!m_patch || !m_patch->active || !m_patch->currentFile) {
        return;
    }
    const uint32_t total = m_patch->currentFile->sizeBytes;
    if (total == 0) {
        return;
    }
    uint64_t percent = (static_cast<uint64_t>(receivedBytes) * 100u) / total;
    if (percent > 100u) {
        percent = 100u;
    }
    if (static_cast<uint8_t>(percent) == m_patch->currentFilePercent) {
        return;
    }
    m_patch->currentFilePercent = static_cast<uint8_t>(percent);
    PostClientNotify(0x13F6u, 0, reinterpret_cast<LPARAM>(m_patch));
}

// VA: 0x004CFA70
void CClientProcess::OnMsgDownloadComplete(CMsg* msg, CMassiveMsg* /*massive*/) {
    if (!msg || !m_shared || !m_patch || !m_patch->active) {
        return;
    }
    // The download server answers each finished file with a single status byte
    // (1 = delivered), not with a session/file pair.
    uint8_t status = 0;
    msg->ReadUInt8(status);

    CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global();
    const uint32_t sessionId = m_shared->activeSessionId;
    uint32_t    unpackedSz = 0;
    IFile*      sink       = engine ? engine->GetOpenFile(sessionId) : nullptr;
    const int32_t rc = m_shared->fileTransMgr.OnFileTransferEvent(
        sink, sessionId, status ? 1 : -1, unpackedSz);
    ++m_patch->completedFiles;
    if (m_patch->currentFile) {
        m_patch->currentFile->receivedSize = unpackedSz;
    }
    PostClientNotify(0x13F7u, 0, reinterpret_cast<LPARAM>(m_patch->currentFile));
    if (m_patchContainerHook && (rc <= 0 || m_shared->fileTransMgr.PendingCount() == 0)) {
        m_patchContainerHook(false);
    }
    if (rc == 0) {
        m_patch->active             = 0;
        m_patch->overallPercent     = 100;
        m_patch->currentFilePercent = 100;
        if (engine) {
            engine->DestroySession(m_shared->activeSessionId, 1);
            engine->FlushOutbound();
        }
        m_shared->shuttingDown = true;
        PostClientNotify(0x13F8u, 0, m_shared->patchTargetVersion);
    } else if (rc < 0) {
        m_patch->active = 0;
        PostClientNotify(0x13F9u, 3, 0);
        if (engine) {
            engine->DestroySession(sessionId, 1);
        }
        m_shared->shuttingDown = true;
    } else {
        m_patch->overallPercent =
            m_patch->totalFiles ? static_cast<uint8_t>((100u * m_patch->completedFiles) / m_patch->totalFiles) : 0;
        if (const auto* next = m_shared->fileTransMgr.PeekCurrent()) {
            m_patch->currentFile = static_cast<DownloadPatchFile*>(next->userEntry);
        }
        m_patch->currentFilePercent = 0;
        PostClientNotify(0x13F6u, 0, reinterpret_cast<LPARAM>(m_patch));
        // The download server serves one file per 0x6004 request, so the next
        // request has to go out from here.
        if (m_shared->fileTransMgr.DispatchNextFile() < 0) {
            m_patch->active = 0;
            PostClientNotify(0x13F9u, 3, 0);
            if (engine) {
                engine->DestroySession(sessionId, 1);
            }
            m_shared->shuttingDown = true;
        }
    }
}

// VA: 0x004CFD70
// VA: 0x004CFE30
void CClientProcess::OnMsgMassiveChunk(CMsg* msg, CMassiveMsg* /*massive*/) {
    if (!msg) {
        return;
    }
    uint8_t headerFlag = 0;
    msg->ReadUInt8(headerFlag);
    if (headerFlag) {
        uint16_t chunkCount = 0;
        uint16_t innerId    = 0;
        msg->ReadUInt16(chunkCount);
        msg->ReadUInt16(innerId);
        if (!m_activeMassive) {
            m_activeMassive = new CMassiveMsg();
        }
        m_activeMassive->BeginReceive(innerId, chunkCount);
        return;
    }
    if (m_activeMassive && m_activeMassive->AppendChunk(msg)) {
        m_activeMassive->SetSessionID(msg->GetSessionID());
        DispatchMessage(nullptr, m_activeMassive);
        m_activeMassive->ReleaseChunks();
    }
}

// VA: 0x004CF890 / 0x004CF900
void CClientProcess::OnMsgCertStepA(CMsg* /*msg*/, CMassiveMsg* /*massive*/) {
    if (!m_shared) {
        return;
    }
    if (CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global()) {
        engine->DestroySession(m_shared->activeSessionId, 1);
        m_shared->shuttingDown = true;
        if (engine->ConnectHost(m_shared->agentIp.c_str(), m_shared->agentPort, nullptr, 0, 0) == 0) {
            PostClientNotify(0x13F9u, 5, 0);
        }
    }
}

void CClientProcess::OnMsgCertStepB(CMsg* /*msg*/, CMassiveMsg* /*massive*/) {
    if (m_patch && m_patch->active == 1 && m_shared) {
        if (CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global()) {
            engine->DestroySession(m_shared->activeSessionId, 1);
        }
        m_shared->shuttingDown = true;
        m_shared->fileTransMgr.ClearQueue();
        if (CNetEngine* engine = m_pNetEngine ? m_pNetEngine : CNetEngine::Global()) {
            engine->FlushOutbound();
        }
        m_patch->active = 0;
    }
    PostClientNotify(0x13FAu, 0, 0);
}

// VA: 0x004CF7A0 (0xA103 Agent auth ack)
void CClientProcess::OnMsgAgentAuthAck(CMsg* msg, CMassiveMsg* /*massive*/) {
    if (!m_shared || !msg) {
        return;
    }
    uint8_t result = 0;
    msg->ReadUInt8(result);
    if (result == 1) {
        CNetEngine::EmitDiagLog("Net: 0xA103 AgentAuthAck OK");
        PostClientNotify(0x13F3u, 0, 1);
        return;
    }
    uint8_t errCode = 0;
    msg->ReadUInt8(errCode);
    CNetEngine::EmitDiagLog("Net: 0xA103 AgentAuthAck FAIL result=%u errCode=%u", result, errCode);
    switch (errCode) {
        case 1: PostClientNotify(0x13F3u, 0, 9); break;
        case 2:
        case 3: PostClientNotify(0x13F3u, 0, 10); break;
        case 4: PostClientNotify(0x13F3u, 0, 6); break;
        case 5: PostClientNotify(0x13F3u, 0, 11); break;
        case 6: PostClientNotify(0x13F3u, 0, 12); break;
        default: PostClientNotify(0x13F3u, errCode, 0); break;
    }
}

// VA: 0x004D01E0
void CClientProcess::OnMsgNotice(CMsg* msg, CMassiveMsg* /*massive*/) {
    if (!m_shared || !msg) {
        return;
    }
    msg->ReadUInt8(m_shared->captchaFlags);
    msg->ReadUInt16(m_shared->captchaSize);
    m_shared->captchaImage.resize(m_shared->captchaSize);
    if (m_shared->captchaSize > 0) {
        msg->ReadBytes(m_shared->captchaImage.data(), m_shared->captchaSize);
    }
    PostClientNotify(0x1402u, 0, 0);
}

// VA: 0x004D0230
void CClientProcess::OnMsgCaptchaAck(CMsg* msg, CMassiveMsg* /*massive*/) {
    if (!msg) {
        return;
    }
    uint8_t status = 0;
    msg->ReadUInt8(status);
    WPARAM wParam = 0;
    if (status == 2) {
        uint32_t cur = 0, maxTry = 0;
        msg->ReadUInt32(cur);
        msg->ReadUInt32(maxTry);
        wParam = (cur & 0xFFFFu) | ((maxTry & 0xFFFFu) << 16);
    }
    PostClientNotify(0x1403u, wParam, status);
}

// VA: 0x004D01A0
void CClientProcess::OnMsgCaptchaData(CMsg* msg, CMassiveMsg* /*massive*/) {
    if (!m_shared || !msg) {
        return;
    }
    uint8_t  b0 = 0, b1 = 0;
    uint32_t d1 = 0;
    msg->ReadUInt8(b0);
    msg->ReadUInt8(b1);
    msg->ReadUInt32(d1);
    m_shared->captchaResult[0] = static_cast<uint32_t>(b0) | (static_cast<uint32_t>(b1) << 8);
    m_shared->captchaResult[1] = d1;
    PostClientNotify(0x13FCu, 0, 0);
}

// VA: 0x004D0310
void CClientProcess::OnMsgPeerMatrix(CMsg* msg, CMassiveMsg* /*massive*/) {
    if (!m_shared || !msg) {
        return;
    }
    uint32_t token = 0;
    uint16_t rawPort = 0;
    uint16_t relayPort = 0;
    uint8_t  matrixSize = 0;
    uint8_t  selfIdx = 0;
    uint32_t paramA = 0, paramB = 0;
    msg->ReadUInt32(token);
    msg->ReadUInt16(rawPort);
    msg->ReadUInt16(relayPort);
    msg->ReadUInt8(matrixSize);
    msg->ReadUInt8(selfIdx);
    msg->ReadUInt32(paramA);
    msg->ReadUInt32(paramB);

    m_shared->peerPingToken   = token;
    m_shared->peerRelayPort   = relayPort;
    m_shared->peerMatrixIndex = selfIdx;
    m_shared->peerMatrixSize  = matrixSize;
    const size_t stride       = static_cast<size_t>(matrixSize) + 1u;
    m_shared->peerMatrix.assign(stride * stride, 0xFFFFu);
    PostClientNotify(0x13FEu, 0, 0);
}

// VA: 0x004D0590
void CClientProcess::OnMsgPeerPing(CMsg* msg, CMassiveMsg* /*massive*/) {
    if (!msg) {
        return;
    }
    uint8_t     idx  = 0;
    uint32_t    val  = 0;
    uint16_t    w0   = 0;
    uint32_t    d0   = 0;
    std::string host;
    msg->ReadUInt8(idx);
    msg->ReadUInt32(val);
    msg->ReadUInt16(w0);
    msg->ReadUInt32(d0);
    msg->ReadAnsiString(host);
    PostClientNotify(0x13FFu, idx, static_cast<LPARAM>(val));
}

// VA: 0x004D0770
void CClientProcess::OnMsgPeerUnlink(CMsg* msg, CMassiveMsg* /*massive*/) {
    if (!msg || !m_shared) {
        return;
    }
    uint8_t idx = 0, reason = 0;
    msg->ReadUInt8(idx);
    msg->ReadUInt8(reason);
    PostClientNotify(0x13FFu, idx, reason);
}

// VA: 0x004D0830
void CClientProcess::OnMsgNoOp(CMsg* msg, CMassiveMsg* /*massive*/) {
    if (msg) {
        msg->FlushReadToWrite();
    }
}
