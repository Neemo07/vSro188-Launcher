#pragma once

// Native File: JMX_Library/NetEngine/BSNet.cpp (header companion)
// RTTI Tag: IBSNet (N/A No COL), inherits IUnknownInterface
// Binary Evidence: CNetEngine vtable 0x00E1A20C (41 methods), QueryInterface IID at VA 0x004A0050

#include "UnknownInterface.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>

#include <cstdint>
#include <string>

class CMsg;
class CServiceObject;
template <typename T>
class IQue;

// Exact 16-byte IID from CNetEngine::QueryInterface (VA: 0x004A0050)
// dwords: 0xA4AF69F3, 0x4242C8B3, 0x8F07969A, 0xF8B17EF2
inline constexpr uint32_t kIidIBSNet[4] = {
    0xA4AF69F3u, 0x4242C8B3u, 0x8F07969Au, 0xF8B17EF2u
};

// Startup configuration copied into CNetEngine at +8 (0x94 = 148 bytes in x86; layout-safe C++ struct on x64)
struct NetEngineConfig {
    uint8_t     securityMode{1};            // +8  bit0: blowfish/crc handshake, bit1: DH key exchange
    uint8_t     winsockMinorVer{2};         // +9
    uint8_t     winsockMajorVer{2};         // +10
    uint8_t     reserved1{0};
    uint32_t    engineFlags{1};             // +12 bit0: server/listen capability
    uint32_t    preAcceptCount{10};         // +16
    uint32_t    maxAcceptsPerPoll{0xFFFFFFFFu}; // +20
    uint32_t    defaultSendQueueId{0};      // +24
    uint32_t    defaultRecvQueueId{0};      // +28
    uint32_t    defaultFileMode{0};         // +32
    uint32_t    maxFileTransfers{0};        // +36
    size_t      fileCacheLimitBytes{0};     // Cache budget passed to CFileSystem::Initialize
    uint32_t    maxInboundSessions{50};
    uint32_t    maxOutboundSessions{50};
    uint32_t    outboundIdleTimeoutMs{5000};
    uint32_t    inboundIdleTimeoutMs{30000};
    uint32_t    streamModeOutbound{0};      // 0=direct WSASend, 1=queued stream buffer
    uint32_t    streamModeInbound{0};
    uint32_t    sendQueueLimitOutbound{0xFFFFFFFFu};
    uint32_t    sendQueueLimitInbound{0xFFFFFFFFu};
    uint32_t    listenServiceId{0};         // 0xEE5C7C in ClientNet
    uint32_t    connectServiceId{0};        // 0xEE5C80 in ClientNet
    uint32_t    maintainerServiceId{0};     // 0xEE5C84 in ClientNet
    const char* serviceTag{nullptr};        // +140 ("Gateway" / "Client" etc.)
};

struct NetEngineStats {
    uint32_t msgAllocated{0};
    uint32_t msgPoolTotal{0};
    float    msgUsageRatio{0.0f};
    uint32_t sockActive{0};
    uint32_t sockPoolTotal{0};
    float    sockUsageRatio{0.0f};
    uint32_t sessionActive{0};
    uint32_t sessionPoolTotal{0};
    float    sessionUsageRatio{0.0f};
    uint32_t fsOpenTotal{0};
    uint32_t fsMemFiles{0};
    uint32_t fsCachedFiles{0};
    uint32_t fsActiveIds{0};
    float    fsCacheLoadRatio{0.0f};
    uint32_t activeAccepts{0};
    uint32_t listenBacklogHint{0};
    uint32_t pendingInboundCount{0};
};

// VA: 0x00E1A20C (41 virtual methods implemented by CNetEngine)
struct IBSNet : public IUnknownInterface {
    virtual int32_t AddRef() = 0;                                                         // [ 1]
    virtual int32_t Release() = 0;                                                        // [ 2]
    virtual bool    Startup(const NetEngineConfig& cfg) = 0;                              // [ 3]
    virtual uint32_t Connect(const sockaddr* remoteAddr, const sockaddr* localBind,
                             uint32_t timeoutMs, int32_t registerKeepAlive) = 0;          // [ 4]
    virtual uint32_t ConnectHost(const char* hostOrIp, uint16_t port, const char* bindIp,
                                 uint32_t timeoutMs, int32_t registerKeepAlive) = 0;      // [ 5]
    virtual bool    Listen(const sockaddr* bindAddr) = 0;                                 // [ 6]
    virtual bool    ListenHost(const char* bindIp, uint16_t port) = 0;                    // [ 7]
    virtual bool    CreateService(uint32_t serviceId, CServiceObject* existingSvc,
                                  int32_t serviceType, int32_t initParam,
                                  const void* extraData) = 0;                             // [ 8]
    virtual bool    NotifyServiceUnused(uint32_t a, uint32_t b, uint32_t c, uint32_t d) = 0; // [ 9]
    virtual bool    StartThreadGroup(uint32_t serviceId, int32_t threadCount,
                                     const void* affinityCfg, int32_t priority,
                                     uint32_t stackSize, int32_t suspended,
                                     uint32_t* outThreadIds) = 0;                         // [10]
    virtual bool    StopThreadGroup(uint32_t serviceId) = 0;                              // [11]
    virtual bool    WaitThreadGroup(uint32_t serviceId) = 0;                              // [12]
    virtual bool    DestroyService(uint32_t serviceId) = 0;                               // [13]
    virtual void    QueryStats(uint32_t mask, NetEngineStats& outStats) = 0;              // [14]
    virtual bool    GetPeerAddress(uint32_t sessionId, std::string* outIp,
                                   uint32_t* outAddrBe, uint16_t* outPort) = 0;           // [15]
    virtual bool    RegisterEventSink(void* sink) = 0;                                    // [16]
    virtual bool    SetSecurity(uint32_t sessionId, uint8_t flags,
                                uint32_t crcSeed, uint8_t crcTableIdx) = 0;               // [17]
    virtual CMsg*   AllocMsg(int32_t encrypted) = 0;                                      // [18]
    virtual void    FreeMsg(CMsg* msg) = 0;                                               // [19]
    virtual int32_t SendMsg(uint32_t sessionId, CMsg* msg) = 0;                           // [20]
    virtual bool    OpenFileForSession(uint32_t sessionId, uint32_t kind,
                                       std::string& path, size_t size,
                                       int32_t seekPos, uint32_t flags) = 0;              // [21]
    virtual int32_t CloseFileOrSession(uint32_t sessionId, uint32_t fileId) = 0;          // [22]
    virtual bool    DestroySession(uint32_t sessionId, uint32_t closeReason) = 0;         // [23]
    virtual bool    AttachInboundDatagram(uint32_t dgramId, const sockaddr* addr) = 0;    // [24]
    virtual bool    GetLocalListenPort(uint16_t* outPort) = 0;                            // [25]
    virtual uint32_t GetOpenFileHandle(uint32_t sessionId) = 0;                           // [26]
    virtual bool    RemoveKeepAlive(uint32_t sessionId) = 0;                              // [27]
    virtual bool    AddKeepAlive(const char* remoteIp, uint16_t remotePort,
                                 const char* bindIp, uint32_t timeoutMs,
                                 uint32_t existingSessionId) = 0;                         // [28]
    virtual bool    FlushOutbound() = 0;                                                  // [29]
    virtual void    ReservedSlot30() = 0;                                                 // [30]
    virtual void    SetDebugFlag(bool flag) = 0;                                          // [31]
    virtual void    MaintenanceDisconnectIdle() = 0;                                      // [32]
    virtual IQue<CMsg*>* GetRecvQue(uint32_t queueId) = 0;                                // [33]
    virtual bool    GetPeerMacAddress(uint32_t sessionId, uint8_t outMac6[6]) = 0;        // [34]
    virtual void    SetSecurityMode(uint8_t mode) = 0;                                    // [35]
    virtual void    LogEngineVersion() = 0;                                               // [36]
    virtual bool    CreateRecvQueue(uint32_t queueId) = 0;                                // [37]
    virtual IQue<CMsg*>* AllocRecvQueue(uint32_t queueId, int32_t forceCreate) = 0;       // [38]
    virtual IQue<CMsg*>* EnsureRecvQueue(uint32_t queueId, uint32_t* outId) = 0;          // [39]
};
