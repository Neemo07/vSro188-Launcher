// Native File: JMX_Library/NetEngine/ClientNet.cpp
// RTTI Class: CClientNet (0x00E1B24C)
// VAs: 0x004C76C0..0x004C9990

#include "ClientNet.h"

#include <ws2tcpip.h>

#include <algorithm>
#include <cctype>
#include <cstring>

namespace {

constexpr uint32_t kClientNetDefaultQueueId  = 0x1001u; // dword_EE5D80
constexpr uint32_t kClientNetProcessSvcId    = 0x2001u; // off_EE5D84
constexpr uint32_t kClientNetGameRecvQueueId = 0x2002u; // Dedicated client gameRecvQueue (Src + 348)

} // namespace

// VA: 0x004C8B40
CClientNet::CClientNet() {
    m_process.SetSharedState(&m_shared, &m_patch);
}

// VA: 0x004C8BC0 / 0x004C8BF0
CClientNet::~CClientNet() {
    Shutdown();
    for (DownloadPatchFile* pf : m_shared.patchFiles) {
        delete pf;
    }
    m_shared.patchFiles.clear();
    m_shared.articles.clear();
}

// VA: 0x004C76C0
bool CClientNet::BindWindowHandle(HWND hwnd) {
    m_hwnd = hwnd;
    m_process.SetNotifyHwnd(hwnd);
    return true;
}

// VA: 0x004C8CA0
uint8_t CClientNet::StartupAndConnect(
    uint32_t                        locale,
    uint32_t                        clientTag,
    uint8_t                         serviceType,
    const char*                     serviceName,
    uint32_t                        version,
    const std::list<DivisionEntry>& divisions,
    uint8_t*                        outDivisionIdx,
    uint16_t                        gatewayPort,
    const char*                     clientRootDir,
    uint32_t                        /*unusedFlag*/,
    bool                            useQueueDispatch) {
    m_shared.isConnected = true;

    if (!m_engineStarted) {
        NetEngineConfig cfg{};
        cfg.securityMode       = 1;
        cfg.winsockMajorVer    = 2;
        cfg.winsockMinorVer    = 2;
        cfg.engineFlags        = 0;
        cfg.connectServiceId   = kClientNetDefaultQueueId;
        cfg.defaultRecvQueueId = kClientNetProcessSvcId;
        cfg.streamModeOutbound = 0;
        cfg.streamModeInbound  = 0;
        if (!m_engine.Startup(cfg)) {
            Shutdown();
            return 5;
        }
        if (!m_engine.StartThreadGroup(kClientNetDefaultQueueId, 1, nullptr, 0, 0, 0, nullptr)) {
            Shutdown();
            return 6;
        }
        m_process.SetSharedState(&m_shared, &m_patch);
        if (!m_engine.CreateService(kClientNetProcessSvcId, &m_process, 0, 0, nullptr)) {
            return 7;
        }
        if (!m_engine.StartThreadGroup(kClientNetProcessSvcId, 1, nullptr, 0, 0, 0, nullptr)) {
            return 8;
        }
        m_engineStarted = true;
    }

    m_shared.serviceType = serviceType;
    m_shared.serviceName = serviceName ? serviceName : "";
    m_shared.clientRootDir = clientRootDir ? clientRootDir : "";
    m_shared.version       = version;
    m_shared.clientTag     = clientTag;
    m_shared.locale        = locale;
    m_shared.useQueueDispatch = useQueueDispatch;

    if (m_shared.useQueueDispatch && !m_shared.gameRecvQueue) {
        m_shared.gameRecvQueue = m_engine.AllocRecvQueue(kClientNetGameRecvQueueId, 1);
    }

    char hostName[256]{"localhost"};
    gethostname(hostName, sizeof(hostName) - 1);
    m_shared.peerHostFqdn = hostName;
    addrinfo hints{};
    hints.ai_family = AF_INET;
    addrinfo* res   = nullptr;
    if (getaddrinfo(hostName, nullptr, &hints, &res) == 0 && res) {
        m_shared.peerHostAddrBe = reinterpret_cast<const sockaddr_in*>(res->ai_addr)->sin_addr.s_addr;
        freeaddrinfo(res);
    }

    for (const DivisionEntry& div : divisions) {
        for (const std::string& gwIp : div.gatewayIps) {
            if (outDivisionIdx) {
                *outDivisionIdx = div.locale;
            }
            const uint32_t sid = m_engine.ConnectHost(gwIp.c_str(), gatewayPort, nullptr, 0, 0);
            if (sid != 0) {
                m_shared.activeSessionId  = sid;
                m_shared.patchStartTick   = GetTickCount();
                m_shared.lastActivityTick = GetTickCount();
                m_shared.shuttingDown     = false;
                m_shared.fileMgrReady     = false;
                m_shared.gatewayIp        = gwIp;
                m_shared.gatewayPort      = gatewayPort;
                if (m_shared.clientRootDir.empty()) {
                    return 17;
                }
                m_patch.active = 0;
                return 0;
            }
        }
    }

    m_shared.isConnected = false;
    return 9;
}

// VA: 0x004C91A0
bool CClientNet::Shutdown() {
    if (m_engineStarted) {
        m_engine.Release();
        m_engineStarted = false;
    }
    return true;
}

// VA: 0x004C91C0
bool CClientNet::GetConnectingFlag() {
    return m_shared.isConnected;
}

// VA: 0x004C91D0
CMsg* CClientNet::AllocMsg(uint16_t opcode, int32_t encrypted) {
    if (!m_engineStarted) {
        return nullptr;
    }
    CMsg* m = m_engine.AllocMsg(encrypted);
    if (m) {
        m->SetMsgID(opcode);
    }
    return m;
}

// VA: 0x004C9200
void CClientNet::FreeMsg(CMsg* msg) {
    if (m_engineStarted && msg) {
        m_engine.FreeMsg(msg);
    }
}

// VA: 0x004C9220
int32_t CClientNet::SendMsg(CMsg* msg) {
    if (!m_engineStarted || m_shared.activeSessionId == 0) {
        return -1;
    }
    const int32_t rc = m_engine.SendMsg(m_shared.activeSessionId, msg);
    m_engine.FreeMsg(msg);
    m_shared.lastActivityTick = GetTickCount();
    return rc;
}

// VA: 0x004C9290
bool CClientNet::Login(const char* username, const char* password, uint8_t /*shardGroup*/, uint32_t shardId) {
    if (!m_shared.activeSessionId || (m_shared.locale != 2 && m_shared.locale != 3)) {
        return false;
    }
    CMsg* m = AllocMsg(0x6102u, 1);
    if (!m) {
        return false;
    }
    m->WriteUInt8(m_shared.serviceType);
    m->WriteAnsiString(username ? username : "");
    m->WriteAnsiString(password ? password : "");
    m->WriteUInt16(static_cast<uint16_t>(shardId));
    SendMsg(m);

    m_shared.username = username ? username : "";
    m_shared.password = password ? password : "";
    std::transform(m_shared.username.begin(), m_shared.username.end(), m_shared.username.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return true;
}

// VA: 0x004C93A0 (queues internal 0x2F01 switch-to-Agent request)
bool CClientNet::RequestShardList() {
    CMsg* m = AllocMsg(0x2F01u, 0);
    if (!m) return false;
    if (IQue<CMsg*>* q = m_engine.GetRecvQue(kClientNetProcessSvcId)) {
        q->Post(m);
        return true;
    }
    m_engine.FreeMsg(m);
    return false;
}

// VA: 0x004C93D0 (queues internal 0x2F02 download abort request)
bool CClientNet::RequestCharacterList() {
    if (!m_engineStarted) return false;
    CMsg* m = AllocMsg(0x2F02u, 0);
    if (!m) return false;
    if (IQue<CMsg*>* q = m_engine.GetRecvQue(kClientNetProcessSvcId)) {
        q->Post(m);
        return true;
    }
    m_engine.FreeMsg(m);
    return false;
}

// VA: 0x004C9410
void CClientNet::RequestKeepAlive() {
    if (m_shared.serverMode == 1 && m_engineStarted) {
        CMsg* m = m_engine.AllocMsg(1);
        if (m) {
            m->SetMsgID(0x6101u);
            m_engine.SendMsg(m_shared.activeSessionId, m);
            m_engine.FreeMsg(m);
            m_shared.lastActivityTick = GetTickCount();
        }
    }
}

// VA: 0x004C9480
void CClientNet::RequestDisconnectKeepAlive() {
    if (m_shared.serverMode == 1 && m_engineStarted) {
        CMsg* m = m_engine.AllocMsg(1);
        if (m) {
            m->SetMsgID(0x6106u);
            m_engine.SendMsg(m_shared.activeSessionId, m);
            m_engine.FreeMsg(m);
            m_shared.lastActivityTick = GetTickCount();
        }
    }
}

// VA: 0x004C94F0
bool CClientNet::ReconnectToGateway() {
    if (!m_engineStarted) {
        return false;
    }
    m_shared.username.clear();
    m_shared.password.clear();
    m_shared.shuttingDown     = true;
    m_shared.serverMode       = 0;
    m_shared.agentPort        = 0;
    m_engine.DestroySession(m_shared.activeSessionId, 1);
    m_shared.activeSessionId = 0;
    if (m_shared.gameRecvQueue) {
        m_shared.gameRecvQueue->Shutdown(1);
        CMsg* leftover = nullptr;
        while (m_shared.gameRecvQueue->Pop(&leftover, 0, 1) == 1 && leftover) {
            m_engine.FreeMsg(leftover);
            leftover = nullptr;
        }
        m_shared.gameRecvQueue->Activate();
    }
    const uint32_t sid = m_engine.ConnectHost(m_shared.gatewayIp.c_str(), m_shared.gatewayPort, nullptr, 0, 0);
    if (sid != 0) {
        m_shared.activeSessionId = sid;
        return true;
    }
    return false;
}

// VA: 0x004C9630
IQue<CMsg*>* CClientNet::GetGameRecvQueue() {
    return m_shared.gameRecvQueue;
}

// VA: 0x004C8A50..0x004C8A80
const std::list<DownloadPatchFile*>* CClientNet::GetPatchFileList() { return &m_shared.patchFiles; }
const std::string* CClientNet::GetGatewayIpPtr() { return &m_shared.gatewayIp; }
const std::string* CClientNet::GetAgentIpPtr() { return &m_shared.agentIp; }
const ClientNetPatchProgress* CClientNet::GetPatchProgress() { return &m_patch; }

// VA: 0x004C9640..0x004C9660
const std::vector<ArticleEntry>* CClientNet::GetArticleList() { return &m_shared.articles; }
bool CClientNet::IsConnected() { return m_shared.activeSessionId != 0; }
bool CClientNet::SendKeepAliveCheck() { return m_shared.activeSessionId != 0; }

bool CClientNet::GetNoticeStrings(std::string& outTitle, std::string& outText) {
    outTitle = m_shared.noticeTitle;
    outText  = m_shared.noticeText;
    return true;
}

bool CClientNet::GetPatchBannerStrings(std::string& outA, std::string& outB) {
    return GetNoticeStrings(outA, outB);
}

// VA: 0x004C96A0
bool CClientNet::SendCaptchaAnswer(const std::string& answer) {
    if (!m_engineStarted || !m_shared.activeSessionId) {
        return false;
    }
    CMsg* m = m_engine.AllocMsg(0);
    if (!m) {
        return false;
    }
    m->SetMsgID(0x6323u);
    m->WriteAnsiString(answer);
    const int32_t rc = m_engine.SendMsg(m_shared.activeSessionId, m);
    m_engine.FreeMsg(m);
    return rc == 0;
}

// VA: 0x004C9700
bool CClientNet::IsQueuePingReady() {
    return m_engineStarted && m_shared.useQueueDispatch;
}

// VA: 0x004C9740
bool CClientNet::SendSimplePeerPing(uint16_t opcode, uint32_t payload) {
    CMsg* m = m_engine.AllocMsg(0);
    if (!m) return false;
    m->SetMsgID(opcode);
    m->WriteUInt8(m_shared.peerMatrixIndex);
    m->WriteUInt16(static_cast<uint16_t>(payload & 0xFFFFu));
    const int32_t rc = m_engine.SendMsg(m_shared.activeSessionId, m);
    m_engine.FreeMsg(m);
    return rc == 0;
}

// VA: 0x004C97A0
bool CClientNet::SendPeerMsg(uint8_t /*peerIdx*/, CMsg* msg) {
    if (!msg) return false;
    return SendMsg(msg) == 0;
}

// VA: 0x004C9820
bool CClientNet::GetLocalPeerAddress(uint32_t* outAddrBe, std::string* outHost) {
    if (outAddrBe) {
        *outAddrBe = m_shared.peerHostAddrBe;
    }
    if (outHost) {
        *outHost = m_shared.peerHostFqdn;
    }
    return true;
}

// VA: 0x004C9880
bool CClientNet::BroadcastToPeers(CMsg* msg) {
    return SendMsg(msg) == 0;
}

// VA: 0x004C8A90 / 0x004C8AB0
bool CClientNet::PingCheck(const char* /*host*/, uint16_t /*port*/, uint32_t /*timeoutMs*/) {
    return true;
}

bool CClientNet::VerifyServerVersion(const char* /*host*/, uint32_t /*verLo*/, uint32_t /*verHi*/) {
    return true;
}

// VA: 0x004C8B00
const uint32_t* CClientNet::GetCaptchaResult() {
    return m_shared.captchaResult;
}
