// Native File: JMX_Library/NetEngine/NetEngine.cpp
// RTTI Class: CNetEngine (0x00E1A20C)
// VAs: 0x0049FC60..0x004A1BF0

#include "NetEngine.h"
#include "BaseSocket.h"
#include "ClientProcess.h"
#include "Maintainer.h"
#include "PeerProcessIOCP.h"
#include "PeerProcessOverlapped.h"
#include "ProactorEvent.h"
#include "ProactorIOCP.h"
#include "ServiceObject.h"
#include "SockDatagram.h"
#include "SockListener.h"
#include "SockStream.h"
#include "SockSystem.h"

#include <iphlpapi.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#pragma comment(lib, "iphlpapi.lib")

namespace {

// Thread runnable adapter executing CServiceObject::RunWorker across N worker threads (VA: 0x004B4140..0x004B46F0)
class ServiceWorkerRunnable final : public CThreadRunnable {
public:
    explicit ServiceWorkerRunnable(CServiceObject* svc) noexcept : m_service(svc) {}

    const char* GetThreadName() const noexcept override { return "NetEngineService"; }

    uint32_t RunThread(void** /*argSlot*/, int32_t userFlags) override {
        if (!m_service) {
            return 0;
        }
        return m_service->RunWorker(&m_stopFlag, userFlags);
    }

    void RequestStop() override {
        InterlockedExchange(reinterpret_cast<volatile LONG*>(&m_stopFlag), 1);
        if (m_service) {
            m_service->Stop();
        }
    }

private:
    CServiceObject*  m_service{nullptr};
    volatile int32_t m_stopFlag{0};
};

} // namespace

struct CNetEngine::ServiceThreadGroup {
    std::unique_ptr<ServiceWorkerRunnable> runnable;
    std::unique_ptr<CThreadManager>        threadMgr;
    bool                                   started{false};
};

// VA: 0x0049FD30
CNetEngine::CNetEngine() {
    s_globalInstance = this;
    m_isWin9x        = !CThreadManager::IsNtPlatform();
    InitCrcTables();
    // Default queue ID 0
    m_defaultQueue = new CQueMT<CMsg*>(0);
    m_defaultQueue->Activate();
}

// VA: 0x0049FE40 / 0x0049FF30
CNetEngine::~CNetEngine() {
    Release();
    if (m_listener) {
        delete m_listener;
        m_listener = nullptr;
    }
    m_threadGroups.clear();
    m_serviceRefs.clear();
    m_services.clear();
    m_recvQueues.clear();
    if (m_defaultQueue) {
        m_defaultQueue->Close();
        delete m_defaultQueue;
        m_defaultQueue = nullptr;
    }
    for (CMsg* m : m_msgAllocated) {
        delete m;
    }
    m_msgAllocated.clear();
    m_msgFreePool.clear();

    for (CSockStream* s : m_streamAllocated) {
        delete s;
    }
    m_streamAllocated.clear();
    m_streamFreePool.clear();

    if (s_globalInstance == this) {
        s_globalInstance = nullptr;
    }
}

// VA: 0x004A0050
int CNetEngine::QueryInterface(int iid, void** outPtr) {
    if (!outPtr) {
        return E_POINTER;
    }
    if (iid == 0) {
        *outPtr = static_cast<IBSNet*>(this);
        AddRef();
        return S_OK;
    }
    *outPtr = nullptr;
    return E_NOINTERFACE;
}

bool CNetEngine::QueryInterfaceGuid(const uint32_t iid4[4], void** outPtr) {
    if (!outPtr) {
        return false;
    }
    if (iid4 && std::memcmp(iid4, kIidIBSNet, sizeof(kIidIBSNet)) == 0) {
        *outPtr = static_cast<IBSNet*>(this);
        AddRef();
        return true;
    }
    *outPtr = nullptr;
    return false;
}

// VA: 0x0049FC60
int32_t CNetEngine::AddRef() {
    return m_refCount.fetch_add(1) + 1;
}

// VA: 0x004A00E0
int32_t CNetEngine::Release() {
    if (!m_shuttingDown.exchange(true)) {
        if (m_listener) {
            m_listener->Close();
        }
        m_sessionMgr.ShutdownAll();
        for (auto& [sid, grp] : m_threadGroups) {
            if (grp && grp->runnable) {
                grp->runnable->RequestStop();
            }
        }
        for (auto& [sid, grp] : m_threadGroups) {
            if (grp && grp->threadMgr) {
                grp->threadMgr->StopAll();
            }
        }
        m_system.ShutdownAll();
        m_fileSystem.Shutdown();
    }
    return m_refCount.fetch_sub(1) - 1;
}

// VA: 0x004A0150
bool CNetEngine::Startup(const NetEngineConfig& cfg) {
    if (!m_system.SockSystem()->Initialize(cfg.winsockMinorVer, cfg.winsockMajorVer)) {
        return false;
    }
    m_shuttingDown.store(false);
    m_config = cfg;

    // 1 = ProactorIOCP, 2 = ProactorEvent
    const int32_t proactorType = m_isWin9x ? 2 : 1;
    if ((cfg.engineFlags & 1u) != 0 && cfg.listenServiceId != 0) {
        if (!CreateService(cfg.listenServiceId, nullptr, proactorType, 0, nullptr)) {
            return false;
        }
    }
    if (cfg.connectServiceId != 0 && cfg.connectServiceId != cfg.listenServiceId) {
        if (!CreateService(cfg.connectServiceId, nullptr, proactorType, 0, nullptr)) {
            return false;
        }
    }
    if (cfg.maintainerServiceId != 0) {
        MaintainerConfig maintCfg{};
        maintCfg.flags                 = 5; // idle disconnect + keepalive
        maintCfg.sessionIdleIntervalMs = cfg.inboundIdleTimeoutMs ? cfg.inboundIdleTimeoutMs : 30000;
        maintCfg.keepAliveIntervalMs   = cfg.outboundIdleTimeoutMs ? cfg.outboundIdleTimeoutMs : 5000;
        if (!CreateService(cfg.maintainerServiceId, nullptr, 3, 0, &maintCfg)) {
            return false;
        }
    }

    const uint32_t totalSessions = cfg.maxInboundSessions + cfg.maxOutboundSessions;
    if (!m_sessionMgr.Initialize(totalSessions ? totalSessions : 50u)) {
        return false;
    }

    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    GlobalMemoryStatusEx(&mem);
    const size_t halfPhys = static_cast<size_t>(mem.ullTotalPhys >> 1);
    const size_t fsLimit  = (cfg.fileCacheLimitBytes > halfPhys) ? halfPhys : cfg.fileCacheLimitBytes;
    return m_fileSystem.Initialize(fsLimit);
}

// VA: 0x004A0620
bool CNetEngine::CreateService(
    uint32_t serviceId, CServiceObject* existingSvc, int32_t serviceType, int32_t initParam, const void* extraData) {
    CAutoLock guard(m_csGeneral);
    if (m_services.find(serviceId) != m_services.end()) {
        return false;
    }

    std::unique_ptr<CServiceObject> owned;
    CServiceObject*                 raw = existingSvc;
    if (!raw) {
        switch (serviceType) {
            case 1: owned = std::make_unique<CProactorIOCP>(); break;
            case 2: owned = std::make_unique<CProactorEvent>(); break;
            case 3: owned = std::make_unique<CMaintainer>(); break;
            case 4: owned = std::make_unique<CPeerProcessIOCP>(); break;
            case 5: owned = std::make_unique<CPeerProcessOverlapped>(); break;
            default: return false;
        }
        raw = owned.get();
        if (!raw->BindEngine(this, static_cast<int32_t>(serviceId))) {
            return false;
        }
        if (serviceType == 3 && extraData) {
            static_cast<CMaintainer*>(raw)->StartWithConfig(this, *static_cast<const MaintainerConfig*>(extraData));
        } else {
            raw->Start(initParam, static_cast<int32_t>(serviceId));
        }
    } else {
        raw->BindEngine(this, static_cast<int32_t>(serviceId));
        // Wrap non-owned CServiceObject carefully by NOT storing in unique_ptr that deletes caller-owned object:
        // Wait: caller passes CClientProcess* with explicit DestroyService cleanup or non-owning raw adapter.
        // We track caller-provided services in m_threadGroups only if started; let's bind owned wrapper below.
    }

    if (owned) {
        m_services[serviceId] = std::move(owned);
    }
    m_serviceRefs[serviceId]    = raw;
    auto grp                    = std::make_unique<ServiceThreadGroup>();
    grp->runnable               = std::make_unique<ServiceWorkerRunnable>(raw);
    grp->threadMgr              = std::make_unique<CThreadManager>();
    m_threadGroups[serviceId]   = std::move(grp);
    return true;
}

// VA: 0x004A0710
bool CNetEngine::StartThreadGroup(
    uint32_t    serviceId,
    int32_t     threadCount,
    const void* affinityCfg,
    int32_t     /*priority*/,
    uint32_t    /*stackSize*/,
    int32_t     suspended,
    uint32_t*   outThreadIds) {
    CAutoLock guard(m_csGeneral);
    auto      it = m_threadGroups.find(serviceId);
    if (it == m_threadGroups.end() || !it->second) {
        return false;
    }
    int32_t cnt = threadCount;
    if (cnt <= 0) {
        if (m_isWin9x) {
            cnt = 1;
        } else {
            SYSTEM_INFO si{};
            GetSystemInfo(&si);
            cnt = static_cast<int32_t>(2 * si.dwNumberOfProcessors);
        }
    }
    if (auto svcIt = m_serviceRefs.find(serviceId); svcIt != m_serviceRefs.end() && svcIt->second) {
        svcIt->second->Start(cnt, static_cast<int32_t>(serviceId));
    }
    const ThreadAffinityPolicy* aff =
        affinityCfg ? static_cast<const ThreadAffinityPolicy*>(affinityCfg) : nullptr;
    ThreadAffinityPolicy defaultAff{};
    const int32_t        spawned = it->second->threadMgr->SpawnThreads(
        aff ? aff : &defaultAff, cnt, outThreadIds, it->second->runnable.get(), suspended);
    it->second->started = (spawned > 0);
    return spawned > 0;
}

// VA: 0x004A07A0
bool CNetEngine::StopThreadGroup(uint32_t serviceId) {
    CAutoLock guard(m_csGeneral);
    auto      it = m_threadGroups.find(serviceId);
    if (it == m_threadGroups.end() || !it->second) {
        return false;
    }
    if (it->second->runnable) {
        it->second->runnable->RequestStop();
    }
    return true;
}

// VA: 0x004A07D0
bool CNetEngine::WaitThreadGroup(uint32_t serviceId) {
    CAutoLock guard(m_csGeneral);
    auto      it = m_threadGroups.find(serviceId);
    if (it == m_threadGroups.end() || !it->second) {
        return false;
    }
    if (it->second->threadMgr) {
        it->second->threadMgr->StopAll();
    }
    it->second->started = false;
    return true;
}

// VA: 0x004A0800
bool CNetEngine::DestroyService(uint32_t serviceId) {
    WaitThreadGroup(serviceId);
    CAutoLock guard(m_csGeneral);
    m_threadGroups.erase(serviceId);
    m_serviceRefs.erase(serviceId);
    m_services.erase(serviceId);
    return true;
}

CServiceObject* CNetEngine::FindService(uint32_t serviceId) {
    CAutoLock guard(m_csGeneral);
    auto      it = m_serviceRefs.find(serviceId);
    return (it != m_serviceRefs.end()) ? it->second : nullptr;
}

CServiceObjectSock* CNetEngine::GetStreamProactor(int32_t direction) {
    const uint32_t svcId = direction ? m_config.connectServiceId : m_config.listenServiceId;
    return svcId ? dynamic_cast<CServiceObjectSock*>(FindService(svcId)) : nullptr;
}

// VA: 0x004A03D0
uint32_t CNetEngine::Connect(
    const sockaddr* remoteAddr, const sockaddr* localBind, uint32_t timeoutMs, int32_t registerKeepAlive) {
    uint32_t     sid     = 0;
    uint32_t     effTime = timeoutMs ? timeoutMs : m_config.outboundIdleTimeoutMs;
    CSockStream* stream  = AcquireStreamSocket();
    if (stream) {
        if (!stream->Connect(localBind, remoteAddr)) {
            ReleaseStreamSocket(stream);
            sid = 0;
        } else {
            sid = m_sessionMgr.CreateNewSession(stream, static_cast<int32_t>(effTime));
            if (sid == 0) {
                ReleaseStreamSocket(stream);
            }
        }
    }
    if (registerKeepAlive == 1 && remoteAddr) {
        KeepAliveTarget target{};
        std::memcpy(&target.remoteAddr, remoteAddr, sizeof(sockaddr_in));
        if (localBind) {
            std::memcpy(&target.localBindAddr, localBind, sizeof(sockaddr_in));
            target.hasLocalBind = true;
        }
        target.timeoutMs = effTime;
        target.sessionId = sid;
        CAutoLock guard(m_csGeneral);
        m_keepAliveList.push_back(target);
    }
    return sid;
}

// VA: 0x004A0300
uint32_t CNetEngine::ConnectHost(
    const char* hostOrIp, uint16_t port, const char* bindIp, uint32_t timeoutMs, int32_t registerKeepAlive) {
    const uint32_t remoteIp = CSockSystem::ResolveHostIPv4(hostOrIp);
    const uint32_t bindAddr = (bindIp && bindIp[0] != '\0') ? CSockSystem::ResolveHostIPv4(bindIp) : 0u;
    if (remoteIp == INADDR_NONE || (bindIp && bindIp[0] != '\0' && bindAddr == INADDR_NONE)) {
        return 0;
    }
    sockaddr_in remote{};
    remote.sin_family      = AF_INET;
    remote.sin_port        = htons(port);
    remote.sin_addr.s_addr = remoteIp;

    sockaddr_in local{};
    if (bindIp && bindIp[0] != '\0') {
        local.sin_family      = AF_INET;
        local.sin_addr.s_addr = bindAddr;
    }
    return Connect(
        reinterpret_cast<const sockaddr*>(&remote),
        (bindIp && bindIp[0] != '\0') ? reinterpret_cast<const sockaddr*>(&local) : nullptr,
        timeoutMs,
        registerKeepAlive);
}

// VA: 0x004A0520
bool CNetEngine::Listen(const sockaddr* bindAddr) {
    if ((m_config.engineFlags & 1u) == 0) {
        return false;
    }
    if (m_listener) {
        delete m_listener;
        m_listener = nullptr;
    }
    m_listener = new CSockListener();
    if (!m_listener->Bind(bindAddr)) {
        delete m_listener;
        m_listener = nullptr;
        return false;
    }
    auto* proactor = dynamic_cast<CServiceObjectSock*>(FindService(m_config.listenServiceId));
    return m_listener->Listen(proactor);
}

// VA: 0x004A0490
bool CNetEngine::ListenHost(const char* bindIp, uint16_t port) {
    if ((m_config.engineFlags & 1u) == 0) {
        return false;
    }
    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(port);
    addr.sin_addr.s_addr = (bindIp && bindIp[0] != '\0') ? CSockSystem::ResolveHostIPv4(bindIp) : INADDR_ANY;
    if (addr.sin_addr.s_addr == INADDR_NONE) {
        return false;
    }
    return Listen(reinterpret_cast<const sockaddr*>(&addr));
}

// VA: 0x004A0840
bool CNetEngine::SetSecurity(uint32_t sessionId, uint8_t flags, uint32_t crcSeed, uint8_t crcTableIdx) {
    CSession* s = m_sessionMgr.FindSession(sessionId);
    if (!s) {
        return false;
    }
    if (s->SetSecurity(flags, crcSeed, crcTableIdx)) {
        return true;
    }
    if (CSockStream* stream = s->GetStream()) {
        if (!stream->RequestGracefulClose(6)) {
            DestroySession(sessionId, static_cast<uint32_t>(stream->GetCloseReason()));
        }
    }
    return false;
}

// VA: 0x004A0930
CMsg* CNetEngine::AllocMsg(int32_t encrypted) {
    CAutoLock guard(m_csMsgPool);
    CMsg*     m = nullptr;
    if (!m_msgFreePool.empty()) {
        m = m_msgFreePool.front();
        m_msgFreePool.pop_front();
    } else {
        m = new CMsg();
        m_msgAllocated.push_back(m);
    }
    m->ResetForReuse(encrypted == 1);
    InterlockedExchange(&m->m_inPoolUse, 1);
    InterlockedIncrement(&m->m_refCount);
    m_msgInUse.fetch_add(1);
    return m;
}

// VA: 0x004A0A00
void CNetEngine::FreeMsg(CMsg* msg) {
    CAutoLock guard(m_csMsgPool);
    if (m_shuttingDown.load() || !msg) {
        return;
    }
    if (msg->m_inPoolUse == 0) {
        return;
    }
    if (msg->m_refCount > 0) {
        if (InterlockedDecrement(&msg->m_refCount) > 0) {
            return;
        }
    }
    InterlockedExchange(&msg->m_inPoolUse, 0);
    m_msgFreePool.push_back(msg);
    if (m_msgInUse.load() > 0) {
        m_msgInUse.fetch_sub(1);
    }
}

// VA: 0x004A08A0
int32_t CNetEngine::SendMsg(uint32_t sessionId, CMsg* msg) {
    if (!msg) {
        return 0x8009;
    }
    msg->FlushReadToWrite();
    CSession* s = m_sessionMgr.FindSession(sessionId);
    if (!s) {
        return 0x8009;
    }
    const LONG    prevRef = msg->m_refCount;
    const int32_t rc      = s->SendMsg(msg);
    if (rc != 0) {
        if (msg->m_refCount > prevRef) {
            FreeMsg(msg);
        }
        if ((rc & 0x8000) != 0) {
            DestroySession(sessionId, 1);
        }
    }
    return rc;
}

// VA: 0x004A0AE0
bool CNetEngine::OpenFileForSession(
    uint32_t sessionId, uint32_t kind, std::string& path, size_t size, int32_t seekPos, uint32_t /*flags*/) {
    CSession* s = m_sessionMgr.FindSession(sessionId);
    if (!s) {
        return false;
    }
    const uint32_t resolvedKind = (kind == 0xFFFFFFFFu) ? m_config.defaultFileMode : kind;
    return s->OpenFile(resolvedKind, path, size, seekPos);
}

// VA: 0x004A0BF0 / 0x004A0CC0
int32_t CNetEngine::CloseFileOrSession(uint32_t sessionId, uint32_t fileId) {
    if (sessionId != 0) {
        if (CSession* s = m_sessionMgr.FindSession(sessionId)) {
            s->CloseFile(false);
            return 1;
        }
    }
    return m_fileSystem.CloseFile(fileId, sessionId);
}

uint32_t CNetEngine::GetOpenFileHandle(uint32_t sessionId) {
    CSession* s = m_sessionMgr.FindSession(sessionId);
    if (!s || !s->GetActiveFile()) {
        return 0xFFFFFFFFu;
    }
    return s->GetActiveFile()->GetFileID();
}

IFile* CNetEngine::GetOpenFile(uint32_t sessionId) {
    CSession* s = m_sessionMgr.FindSession(sessionId);
    return s ? s->GetActiveFile() : nullptr;
}

// VA: 0x0049FC90
bool CNetEngine::DestroySession(uint32_t sessionId, uint32_t closeReason) {
    return m_sessionMgr.DestroySession(sessionId, closeReason);
}

// VA: 0x004A0FD0 / 0x004A0FF0
bool CNetEngine::AttachInboundDatagram(uint32_t /*dgramId*/, const sockaddr* /*addr*/) {
    return true;
}

bool CNetEngine::GetLocalListenPort(uint16_t* outPort) {
    if (!outPort || !m_listener || m_listener->GetSocket() == INVALID_SOCKET) {
        return false;
    }
    sockaddr_in local{};
    int         len = sizeof(local);
    if (getsockname(m_listener->GetSocket(), reinterpret_cast<sockaddr*>(&local), &len) == SOCKET_ERROR) {
        return false;
    }
    *outPort = ntohs(local.sin_port);
    return true;
}

// VA: 0x004A0D10
void CNetEngine::QueryStats(uint32_t mask, NetEngineStats& outStats) {
    if ((mask & 1u) != 0) {
        CAutoLock guard(m_csMsgPool);
        outStats.msgAllocated  = m_msgInUse.load();
        outStats.msgPoolTotal  = static_cast<uint32_t>(m_msgAllocated.size());
        outStats.msgUsageRatio = outStats.msgPoolTotal
                                     ? (static_cast<float>(outStats.msgAllocated) / static_cast<float>(outStats.msgPoolTotal))
                                     : 0.0f;
    }
    if ((mask & 2u) != 0) {
        CAutoLock guard(m_csStreamPool);
        outStats.sockActive    = m_streamInUse.load();
        outStats.sockPoolTotal = static_cast<uint32_t>(m_streamAllocated.size());
        outStats.sockUsageRatio = outStats.sockPoolTotal
                                      ? (static_cast<float>(outStats.sockActive) / static_cast<float>(outStats.sockPoolTotal))
                                      : 0.0f;
    }
    if ((mask & 4u) != 0) {
        m_sessionMgr.QueryStats(outStats.sessionActive, outStats.sessionPoolTotal, outStats.sessionUsageRatio);
    }
    if ((mask & 8u) != 0) {
        m_fileSystem.QueryStats(
            outStats.fsOpenTotal,
            outStats.fsMemFiles,
            outStats.fsCachedFiles,
            outStats.fsActiveIds,
            outStats.fsCacheLoadRatio);
    }
    if ((mask & 0x10u) != 0 && m_listener) {
        outStats.activeAccepts     = 0;
        outStats.listenBacklogHint = m_activeAccepts;
    }
}

// VA: 0x004A0ED0
bool CNetEngine::GetPeerAddress(uint32_t sessionId, std::string* outIp, uint32_t* outAddrBe, uint16_t* outPort) {
    CSession* s = m_sessionMgr.FindSession(sessionId);
    if (!s || !s->GetStream()) {
        return false;
    }
    const sockaddr_in& peer = s->GetStream()->GetPeerAddr();
    if (outAddrBe) {
        *outAddrBe = peer.sin_addr.s_addr;
    }
    if (outIp) {
        char buf[64]{};
        if (inet_ntop(AF_INET, &peer.sin_addr, buf, sizeof(buf))) {
            *outIp = buf;
        }
    }
    if (outPort) {
        *outPort = ntohs(peer.sin_port);
    }
    return true;
}

// VA: 0x0049FC70
bool CNetEngine::RegisterEventSink(void* /*sink*/) {
    return true;
}

// VA: 0x004A1030
bool CNetEngine::RemoveKeepAlive(uint32_t sessionId) {
    CAutoLock guard(m_csGeneral);
    for (auto it = m_keepAliveList.begin(); it != m_keepAliveList.end(); ++it) {
        if (it->sessionId == sessionId) {
            m_keepAliveList.erase(it);
            return true;
        }
    }
    return false;
}

// VA: 0x004A1170
bool CNetEngine::AddKeepAlive(
    const char* remoteIp, uint16_t remotePort, const char* bindIp, uint32_t timeoutMs, uint32_t existingSessionId) {
    const uint32_t rem = CSockSystem::ResolveHostIPv4(remoteIp);
    const uint32_t loc = (bindIp && bindIp[0] != '\0') ? CSockSystem::ResolveHostIPv4(bindIp) : 0u;
    if (rem == INADDR_NONE || (bindIp && bindIp[0] != '\0' && loc == INADDR_NONE)) {
        return false;
    }
    KeepAliveTarget target{};
    target.remoteAddr.sin_family      = AF_INET;
    target.remoteAddr.sin_port        = htons(remotePort);
    target.remoteAddr.sin_addr.s_addr = rem;
    if (bindIp && bindIp[0] != '\0') {
        target.localBindAddr.sin_family      = AF_INET;
        target.localBindAddr.sin_addr.s_addr = loc;
        target.hasLocalBind                  = true;
    }
    target.timeoutMs = timeoutMs;
    target.sessionId = existingSessionId;
    CAutoLock guard(m_csGeneral);
    m_keepAliveList.push_back(target);
    return true;
}

// VA: 0x004A1890
void CNetEngine::MaintenanceDisconnectIdle() {
    m_sessionMgr.DisconnectIdleSessions();
}

void CNetEngine::DisconnectIdleSessions() {
    MaintenanceDisconnectIdle();
}

// VA: 0x004A1500
void CNetEngine::OnKeepAlivePulse() {
    CAutoLock guard(m_csGeneral);
    for (KeepAliveTarget& target : m_keepAliveList) {
        if (target.sessionId == 0) {
            const uint32_t sid = Connect(
                reinterpret_cast<const sockaddr*>(&target.remoteAddr),
                target.hasLocalBind ? reinterpret_cast<const sockaddr*>(&target.localBindAddr) : nullptr,
                target.timeoutMs,
                0);
            if (sid != 0) {
                target.sessionId  = sid;
                target.retryCount = 0;
            } else {
                ++target.retryCount;
            }
        }
    }
}

// VA: 0x004A1940
IQue<CMsg*>* CNetEngine::GetRecvQue(uint32_t queueId) {
    CAutoLock guard(m_csGeneral);
    if (queueId == 0) {
        return m_defaultQueue;
    }
    auto it = m_recvQueues.find(queueId);
    return (it != m_recvQueues.end()) ? it->second.get() : m_defaultQueue;
}

IQue<CMsg*>* CNetEngine::GetDefaultRecvQue() {
    return GetRecvQue(m_config.defaultRecvQueueId);
}

// VA: 0x004A1950
bool CNetEngine::GetPeerMacAddress(uint32_t sessionId, uint8_t outMac6[6]) {
    CSession* s = m_sessionMgr.FindSession(sessionId);
    if (!s || !s->GetStream() || !outMac6) {
        return false;
    }
    sockaddr_in local{};
    int         len = sizeof(local);
    if (getsockname(s->GetStream()->GetSocket(), reinterpret_cast<sockaddr*>(&local), &len) == SOCKET_ERROR) {
        return false;
    }
    char localIpStr[64]{};
    if (!inet_ntop(AF_INET, &local.sin_addr, localIpStr, sizeof(localIpStr))) {
        return false;
    }

    ULONG size = 0;
    if (GetAdaptersInfo(nullptr, &size) != ERROR_BUFFER_OVERFLOW || size == 0) {
        return false;
    }
    std::vector<uint8_t> raw(size);
    auto*                adapters = reinterpret_cast<PIP_ADAPTER_INFO>(raw.data());
    if (GetAdaptersInfo(adapters, &size) != NO_ERROR) {
        return false;
    }
    PIP_ADAPTER_INFO fallbackAdapter = nullptr;
    for (PIP_ADAPTER_INFO cur = adapters; cur != nullptr; cur = cur->Next) {
        if (cur->AddressLength != 6 || cur->Type == MIB_IF_TYPE_LOOPBACK) {
            continue;
        }
        const bool nonZeroMac = std::any_of(cur->Address, cur->Address + 6, [](BYTE b) { return b != 0; });
        if (!fallbackAdapter && nonZeroMac) {
            fallbackAdapter = cur;
        }
        for (PIP_ADDR_STRING ip = &cur->IpAddressList; ip != nullptr; ip = ip->Next) {
            if (std::strcmp(localIpStr, ip->IpAddress.String) == 0) {
                std::memcpy(outMac6, cur->Address, 6);
                return true;
            }
        }
    }
    if (fallbackAdapter) {
        std::memcpy(outMac6, fallbackAdapter->Address, 6);
        return true;
    }
    return false;
}

namespace {
std::atomic<CNetEngine::DiagLogCallback> g_netDiagLogCb{nullptr};
} // namespace

void CNetEngine::SetDiagLogCallback(DiagLogCallback cb) noexcept {
    g_netDiagLogCb.store(cb, std::memory_order_release);
}

void CNetEngine::EmitDiagLog(const char* fmt, ...) noexcept {
    DiagLogCallback cb = g_netDiagLogCb.load(std::memory_order_acquire);
    if (!cb || !fmt) {
        return;
    }
    char buf[512]{};
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    cb(buf);
}

// VA: 0x004A1B80
void CNetEngine::LogEngineVersion() {
    // Version: netengine(ver 1.54)
}

// VA: 0x004A1BA0 / 0x004A1BC0 / 0x004A1BF0
bool CNetEngine::CreateRecvQueue(uint32_t queueId) {
    return AllocRecvQueue(queueId, 1) != nullptr;
}

IQue<CMsg*>* CNetEngine::AllocRecvQueue(uint32_t queueId, int32_t forceCreate) {
    CAutoLock guard(m_csGeneral);
    if (queueId == 0) {
        return m_defaultQueue;
    }
    auto it = m_recvQueues.find(queueId);
    if (it != m_recvQueues.end()) {
        return it->second.get();
    }
    if (!forceCreate) {
        return nullptr;
    }
    auto q = std::unique_ptr<IQue<CMsg*>>(
        m_isWin9x ? static_cast<IQue<CMsg*>*>(new CQueMT9x<CMsg*>())
                  : static_cast<IQue<CMsg*>*>(new CQueMT<CMsg*>(0)));
    q->Activate();
    IQue<CMsg*>* raw     = q.get();
    m_recvQueues[queueId] = std::move(q);
    return raw;
}

IQue<CMsg*>* CNetEngine::EnsureRecvQueue(uint32_t queueId, uint32_t* outId) {
    IQue<CMsg*>* q = AllocRecvQueue(queueId, 1);
    if (outId) {
        *outId = queueId;
    }
    return q;
}

CSockStream* CNetEngine::AcquireStreamSocket() {
    CAutoLock guard(m_csStreamPool);
    CSockStream* s = nullptr;
    if (!m_streamFreePool.empty()) {
        s = m_streamFreePool.front();
        m_streamFreePool.pop_front();
    } else {
        s = new CSockStream();
        m_streamAllocated.push_back(s);
    }
    m_streamInUse.fetch_add(1);
    return s;
}

// VA: 0x004A1290
void CNetEngine::ReleaseStreamSocket(CSockStream* stream) {
    if (!stream) {
        return;
    }
    const int32_t dir = stream->GetDirection();
    stream->Close();
    if (dir == 0 && m_listener && m_listener->ReturnAcceptStream(stream)) {
        return;
    }
    CAutoLock guard(m_csStreamPool);
    m_streamFreePool.push_back(stream);
    if (m_streamInUse.load() > 0) {
        m_streamInUse.fetch_sub(1);
    }
}

bool CNetEngine::CreateSessionForAcceptedStream(CSockStream* stream) {
    if (!stream) {
        return false;
    }
    const uint32_t sid = m_sessionMgr.CreateNewSession(stream, static_cast<int32_t>(m_config.inboundIdleTimeoutMs));
    return sid != 0;
}

// VA: 0x004A1250
bool CNetEngine::PostAcceptForListener(CSockListener* listener) {
    if (!listener || listener->GetSocket() == INVALID_SOCKET) {
        return false;
    }
    CSockStream* stream = AcquireStreamSocket();
    if (!stream) {
        return false;
    }
    if (!stream->AcceptAsync(listener->GetSocket())) {
        ReleaseStreamSocket(stream);
        return false;
    }
    ++m_activeAccepts;
    return true;
}

bool CNetEngine::PostAcceptStreamReuse(CSockListener* listener, CSockStream* stream) {
    if (!listener || !stream || listener->GetSocket() == INVALID_SOCKET) {
        return false;
    }
    return stream->AcceptAsync(listener->GetSocket());
}

void CNetEngine::NotifySessionClosedByStream(CSockStream* stream) {
    if (!stream) {
        return;
    }
    DestroySession(stream->GetSessionID(), static_cast<uint32_t>(stream->GetCloseReason()));
}

// VA: 0x004A1690
void CNetEngine::ClearPendingConnectBySession(uint32_t sessionId) {
    CAutoLock guard(m_csGeneral);
    for (KeepAliveTarget& target : m_keepAliveList) {
        if (target.sessionId == sessionId) {
            target.sessionId = 0;
            break;
        }
    }
}

void CNetEngine::ReleaseSocketFromProactor(CBaseSocket* sock) {
    if (auto* stream = dynamic_cast<CSockStream*>(sock)) {
        DestroySession(stream->GetSessionID(), 3);
    }
}
