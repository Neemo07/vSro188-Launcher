#pragma once

// Native File: JMX_Library/NetEngine/NetEngine.cpp (header companion)
// RTTI Classes:
//   CNetEngine                 (VTable VA: 0x00E1A20C, 41 methods)
//   CQue<class CSession *>     (VTable VA: 0x00E1A200, 1 method)
//   CQue<class CSockStream *>  (VTable VA: 0x00E1A2B4, 1 method)
//   CQue<class CSockDatagram *>(VTable VA: 0x00E1A2BC, 1 method)
//   CQue<class CMsg *>         (VTable VA: 0x00E1A2C4, 1 method)

#include "BSNet.h"
#include "FileSystem.h"
#include "Msg.h"
#include "Que.h"
#include "Session.h"
#include "SynchObject.h"
#include "System.h"

#include <atomic>
#include <cstdint>
#include <deque>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <vector>

class CSockDatagram;
class CSockListener;
class CSockStream;
class CServiceObject;
class CServiceObjectSock;
class CBaseSocket;

struct KeepAliveTarget {
    sockaddr_in remoteAddr{};
    sockaddr_in localBindAddr{};
    bool        hasLocalBind{false};
    uint32_t    timeoutMs{5000};
    uint32_t    sessionId{0};
    int32_t     retryCount{0};
};

// VA: 0x0049FC60..0x004A1BF0
class CNetEngine : public IBSNet {
public:
    static CNetEngine* Global() noexcept { return s_globalInstance; }

    // VA: 0x0049FD30
    CNetEngine();

    // VA: 0x0049FE40 / 0x0049FF30
    ~CNetEngine() override;

    // IUnknownInterface + IBSNet (41-slot interface)
    // VA: 0x004A0050
    int QueryInterface(int iid, void** outPtr) override;
    bool QueryInterfaceGuid(const uint32_t iid4[4], void** outPtr);

    // VA: 0x0049FC60 / 0x004A00E0
    int32_t AddRef() override;
    int32_t Release() override;

    // VA: 0x004A0150
    bool Startup(const NetEngineConfig& cfg) override;

    // VA: 0x004A03D0
    uint32_t Connect(const sockaddr* remoteAddr, const sockaddr* localBind,
                     uint32_t timeoutMs, int32_t registerKeepAlive) override;

    // VA: 0x004A0300
    uint32_t ConnectHost(const char* hostOrIp, uint16_t port, const char* bindIp,
                         uint32_t timeoutMs, int32_t registerKeepAlive) override;

    // VA: 0x004A0520
    bool Listen(const sockaddr* bindAddr) override;

    // VA: 0x004A0490
    bool ListenHost(const char* bindIp, uint16_t port) override;

    // VA: 0x004A0620
    bool CreateService(uint32_t serviceId, CServiceObject* existingSvc,
                       int32_t serviceType, int32_t initParam, const void* extraData) override;

    // VA: 0x004A0700
    bool NotifyServiceUnused(uint32_t, uint32_t, uint32_t, uint32_t) override { return false; }

    // VA: 0x004A0710
    bool StartThreadGroup(uint32_t serviceId, int32_t threadCount, const void* affinityCfg,
                          int32_t priority, uint32_t stackSize, int32_t suspended,
                          uint32_t* outThreadIds) override;

    // VA: 0x004A07A0
    bool StopThreadGroup(uint32_t serviceId) override;

    // VA: 0x004A07D0
    bool WaitThreadGroup(uint32_t serviceId) override;

    // VA: 0x004A0800
    bool DestroyService(uint32_t serviceId) override;

    // VA: 0x004A0D10
    void QueryStats(uint32_t mask, NetEngineStats& outStats) override;

    // VA: 0x004A0ED0
    bool GetPeerAddress(uint32_t sessionId, std::string* outIp,
                        uint32_t* outAddrBe, uint16_t* outPort) override;

    // VA: 0x0049FC70
    bool RegisterEventSink(void* sink) override;

    // VA: 0x004A0840
    bool SetSecurity(uint32_t sessionId, uint8_t flags,
                     uint32_t crcSeed, uint8_t crcTableIdx) override;

    // VA: 0x004A0930
    CMsg* AllocMsg(int32_t encrypted) override;

    // VA: 0x004A0A00
    void FreeMsg(CMsg* msg) override;

    // VA: 0x004A08A0
    int32_t SendMsg(uint32_t sessionId, CMsg* msg) override;

    // VA: 0x004A0AE0
    bool OpenFileForSession(uint32_t sessionId, uint32_t kind, std::string& path,
                            size_t size, int32_t seekPos, uint32_t flags) override;

    // VA: 0x004A0BF0 / 0x004A0CC0
    int32_t CloseFileOrSession(uint32_t sessionId, uint32_t fileId) override;

    // VA: 0x0049FC90
    bool DestroySession(uint32_t sessionId, uint32_t closeReason) override;

    // VA: 0x004A0FD0
    bool AttachInboundDatagram(uint32_t dgramId, const sockaddr* addr) override;

    // VA: 0x004A0FF0
    bool GetLocalListenPort(uint16_t* outPort) override;

    // VA: 0x004A0CC0 helper
    uint32_t GetOpenFileHandle(uint32_t sessionId) override;

    // CSession+36 accessor: the sink IFile of an active file transfer, handed to
    // CFileTransMgr::OnFileTransferEvent when the peer reports completion.
    IFile* GetOpenFile(uint32_t sessionId);

    // VA: 0x004A1030
    bool RemoveKeepAlive(uint32_t sessionId) override;

    // VA: 0x004A1170
    bool AddKeepAlive(const char* remoteIp, uint16_t remotePort, const char* bindIp,
                      uint32_t timeoutMs, uint32_t existingSessionId) override;

    // VA: 0x004A1790
    bool FlushOutbound() override { return true; }

    // VA: 0x004A0EC0
    void ReservedSlot30() override {}

    // VA: 0x004A1880
    void SetDebugFlag(bool flag) override { m_debugFlag = flag; }

    // VA: 0x004A1890
    void MaintenanceDisconnectIdle() override;

    // VA: 0x004A1940
    IQue<CMsg*>* GetRecvQue(uint32_t queueId) override;

    // VA: 0x004A1950
    bool GetPeerMacAddress(uint32_t sessionId, uint8_t outMac6[6]) override;

    // VA: 0x004A1B70
    void SetSecurityMode(uint8_t mode) override { m_config.securityMode = mode; }

    // VA: 0x004A1B80
    void LogEngineVersion() override;

    using DiagLogCallback = void (*)(const char* text);
    static void SetDiagLogCallback(DiagLogCallback cb) noexcept;
    static void EmitDiagLog(const char* fmt, ...) noexcept;

    // Live transfer progress. The network thread invokes the observer after
    // each 0x1001 chunk lands in the session's sink, with the cumulative byte
    // count; CClientProcess turns that into 0x13F6 patch-progress notifications.
    using FileProgressObserver = void (*)(void* context, uint32_t sessionId, uint32_t receivedBytes);
    void SetFileProgressObserver(FileProgressObserver observer, void* context) noexcept {
        m_fileProgressObserver = observer;
        m_fileProgressContext  = context;
    }
    void NotifyFileProgress(uint32_t sessionId, uint32_t receivedBytes) noexcept {
        if (m_fileProgressObserver != nullptr) {
            m_fileProgressObserver(m_fileProgressContext, sessionId, receivedBytes);
        }
    }

    // VA: 0x004A1BA0 / 0x004A1BC0 / 0x004A1BF0
    bool CreateRecvQueue(uint32_t queueId) override;
    IQue<CMsg*>* AllocRecvQueue(uint32_t queueId, int32_t forceCreate) override;
    IQue<CMsg*>* EnsureRecvQueue(uint32_t queueId, uint32_t* outId) override;

    // Internal coordination hooks for Session / SockStream / SockListener / Proactor / Maintainer
    [[nodiscard]] bool     IsShuttingDown() const noexcept { return m_shuttingDown.load(); }
    [[nodiscard]] bool     IsWin9xPlatform() const noexcept { return m_isWin9x; }
    [[nodiscard]] uint8_t  GetSecurityMode() const noexcept { return m_config.securityMode; }
    [[nodiscard]] uint32_t GetDefaultRecvQueID() const noexcept { return m_config.defaultRecvQueueId; }
    [[nodiscard]] uint32_t GetPreAcceptCount() const noexcept { return m_config.preAcceptCount; }
    [[nodiscard]] int32_t  GetStreamSendMode(int32_t direction) const noexcept {
        return direction ? static_cast<int32_t>(m_config.streamModeOutbound)
                         : static_cast<int32_t>(m_config.streamModeInbound);
    }
    [[nodiscard]] uint32_t GetSendQueueLimit(int32_t direction) const noexcept {
        return direction ? m_config.sendQueueLimitOutbound : m_config.sendQueueLimitInbound;
    }

    CSockStream* AcquireStreamSocket();
    void         ReleaseStreamSocket(CSockStream* stream);
    bool         CreateSessionForAcceptedStream(CSockStream* stream);
    bool         PostAcceptForListener(CSockListener* listener);
    bool         PostAcceptStreamReuse(CSockListener* listener, CSockStream* stream);
    void         NotifySessionClosedByStream(CSockStream* stream);
    void         ClearPendingConnectBySession(uint32_t sessionId);
    void         ReleaseSocketFromProactor(CBaseSocket* sock);
    void         DisconnectIdleSessions();
    void         OnKeepAlivePulse();
    IQue<CMsg*>* GetDefaultRecvQue();
    CServiceObject* FindService(uint32_t serviceId);
    CServiceObjectSock* GetStreamProactor(int32_t direction);

private:
    struct ServiceThreadGroup;

    inline static CNetEngine* s_globalInstance = nullptr; // VA: 0x0111A084

    CSystem                       m_system;
    CFileSystem                   m_fileSystem;
    NetEngineConfig               m_config{};
    bool                          m_isWin9x{false};
    std::atomic<bool>             m_shuttingDown{false};
    bool                          m_debugFlag{false};
    std::atomic<int32_t>          m_refCount{1};

    CCriticalSectionBS            m_csGeneral;
    CCriticalSectionBS            m_csMsgPool;
    CCriticalSectionBS            m_csStreamPool;

    CSessionMgr                   m_sessionMgr;
    CSockListener*                m_listener{nullptr};

    // Pooled objects
    std::deque<CMsg*>             m_msgFreePool;
    std::vector<CMsg*>            m_msgAllocated;
    std::atomic<uint32_t>         m_msgInUse{0};

    std::deque<CSockStream*>      m_streamFreePool;
    std::vector<CSockStream*>     m_streamAllocated;
    std::atomic<uint32_t>         m_streamInUse{0};

    // Named services + worker thread groups + message queues
    std::map<uint32_t, std::unique_ptr<CServiceObject>>    m_services;
    std::map<uint32_t, CServiceObject*>                    m_serviceRefs;
    std::map<uint32_t, std::unique_ptr<ServiceThreadGroup>> m_threadGroups;
    std::map<uint32_t, std::unique_ptr<IQue<CMsg*>>>       m_recvQueues;
    IQue<CMsg*>*                                           m_defaultQueue{nullptr};

    std::list<KeepAliveTarget>    m_keepAliveList;
    uint32_t                      m_activeAccepts{0};

    FileProgressObserver          m_fileProgressObserver{nullptr};
    void*                         m_fileProgressContext{nullptr};
};
