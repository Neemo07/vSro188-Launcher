#pragma once

// Native File: JMX_Library/NetEngine/ClientNet.cpp (header companion)
// RTTI Classes:
//   IClientNet (N/A No COL)
//   CClientNet (VTable VA: 0x00E1B24C, 33 methods)

#include "ClientProcess.h"
#include "NetEngine.h"

#include <cstdint>
#include <functional>
#include <utility>
#include <list>
#include <string>

// VA: 0x00E1B24C (33 virtual slots matching CClientNet)
struct IClientNet {
    virtual ~IClientNet() = default;                                                      // [ 0]
    virtual bool    Shutdown() = 0;                                                       // [ 1]
    virtual void    RequestKeepAlive() = 0;                                               // [ 2]
    virtual void    RequestDisconnectKeepAlive() = 0;                                     // [ 3]
    virtual bool    Login(const char* username, const char* password,
                          uint8_t shardGroup, uint32_t shardId) = 0;                      // [ 4]
    virtual bool    ReconnectToGateway() = 0;                                             // [ 5]
    virtual bool    IsQueuePingReady() = 0;                                               // [ 6]
    virtual bool    RequestShardList() = 0;                                               // [ 7]
    virtual bool    RequestCharacterList() = 0;                                           // [ 8]
    virtual CMsg*   AllocMsg(uint16_t opcode, int32_t encrypted) = 0;                     // [ 9]
    virtual void    FreeMsg(CMsg* msg) = 0;                                               // [10]
    virtual int32_t SendMsg(CMsg* msg) = 0;                                               // [11]
    virtual IQue<CMsg*>* GetGameRecvQueue() = 0;                                          // [12]
    virtual const std::list<DownloadPatchFile*>* GetPatchFileList() = 0;                  // [13]
    virtual const std::string* GetGatewayIpPtr() = 0;                                     // [14]
    virtual const std::string* GetAgentIpPtr() = 0;                                       // [15]
    virtual const ClientNetPatchProgress* GetPatchProgress() = 0;                         // [16]
    virtual bool    PingCheck(const char* host, uint16_t port, uint32_t timeoutMs) = 0;   // [17]
    virtual bool    SendPeerMsg(uint8_t peerIdx, CMsg* msg) = 0;                          // [18]
    virtual bool    GetLocalPeerAddress(uint32_t* outAddrBe, std::string* outHost) = 0;   // [19]
    virtual bool    GetNoticeStrings(std::string& outTitle, std::string& outText) = 0;    // [20]
    virtual bool    SendSimplePeerPing(uint16_t opcode, uint32_t payload) = 0;            // [21]
    virtual bool    BroadcastToPeers(CMsg* msg) = 0;                                      // [22]
    virtual bool    VerifyServerVersion(const char* host, uint32_t verLo, uint32_t verHi) = 0; // [23]
    virtual bool    SendKeepAliveCheck() = 0;                                             // [24]
    virtual const std::vector<ArticleEntry>* GetArticleList() = 0;                       // [25]
    virtual bool    IsConnected() = 0;                                                    // [26]
    virtual bool    GetPatchBannerStrings(std::string& outA, std::string& outB) = 0;      // [27]
    virtual bool    GetConnectingFlag() = 0;                                              // [28]
    virtual const uint32_t* GetCaptchaResult() = 0;                                       // [29]
    virtual bool    SendCaptchaAnswer(const std::string& answer) = 0;                     // [30]
    virtual bool    BindWindowHandle(HWND hwnd) = 0;                                      // [31]
};

// VA: 0x004C76C0..0x004C9990
class CClientNet final : public IClientNet {
public:
    // VA: 0x004C8B40
    CClientNet();

    // VA: 0x004C8BC0 / 0x004C8BF0
    ~CClientNet() override;

    // VA: 0x004C8CA0
    uint8_t StartupAndConnect(
        uint32_t                         locale,
        uint32_t                         clientTag,
        uint8_t                          serviceType,
        const char*                      serviceName,
        uint32_t                         version,
        const std::list<DivisionEntry>&  divisions,
        uint8_t*                         outDivisionIdx,
        uint16_t                         gatewayPort,
        const char*                      clientRootDir,
        uint32_t                         unusedFlag,
        bool                             useQueueDispatch);

    bool    Shutdown() override;                                                     // VA: 0x004C91A0
    void    RequestKeepAlive() override;                                             // VA: 0x004C9410
    void    RequestDisconnectKeepAlive() override;                                   // VA: 0x004C9480
    bool    Login(const char* username, const char* password,
                  uint8_t shardGroup, uint32_t shardId) override;                    // VA: 0x004C9290
    bool    ReconnectToGateway() override;                                           // VA: 0x004C94F0
    bool    IsQueuePingReady() override;                                             // VA: 0x004C9700
    bool    RequestShardList() override;                                             // VA: 0x004C93A0
    bool    RequestCharacterList() override;                                         // VA: 0x004C93D0
    CMsg*   AllocMsg(uint16_t opcode, int32_t encrypted) override;                   // VA: 0x004C91D0
    void    FreeMsg(CMsg* msg) override;                                             // VA: 0x004C9200
    int32_t SendMsg(CMsg* msg) override;                                             // VA: 0x004C9220
    IQue<CMsg*>* GetGameRecvQueue() override;                                        // VA: 0x004C9630
    const std::list<DownloadPatchFile*>* GetPatchFileList() override;                // VA: 0x004C8A50
    const std::string* GetGatewayIpPtr() override;                                   // VA: 0x004C8A60
    const std::string* GetAgentIpPtr() override;                                     // VA: 0x004C8A70
    const ClientNetPatchProgress* GetPatchProgress() override;                       // VA: 0x004C8A80
    bool    PingCheck(const char* host, uint16_t port, uint32_t timeoutMs) override; // VA: 0x004C8A90
    bool    SendPeerMsg(uint8_t peerIdx, CMsg* msg) override;                        // VA: 0x004C97A0
    bool    GetLocalPeerAddress(uint32_t* outAddrBe, std::string* outHost) override; // VA: 0x004C9820
    bool    GetNoticeStrings(std::string& outTitle, std::string& outText) override;  // VA: 0x004C9660
    bool    SendSimplePeerPing(uint16_t opcode, uint32_t payload) override;          // VA: 0x004C9740
    bool    BroadcastToPeers(CMsg* msg) override;                                    // VA: 0x004C9880
    bool    VerifyServerVersion(const char* host, uint32_t verLo, uint32_t verHi) override; // VA: 0x004C8AB0
    bool    SendKeepAliveCheck() override;                                           // VA: 0x004C9650
    const std::vector<ArticleEntry>* GetArticleList() override;                       // VA: 0x004C9640
    bool    IsConnected() override;                                                  // VA: 0x004C9650
    bool    GetPatchBannerStrings(std::string& outA, std::string& outB) override;    // VA: 0x004C9660
    bool    GetConnectingFlag() override;                                            // VA: 0x004C91C0
    const uint32_t* GetCaptchaResult() override;                                     // VA: 0x004C8B00
    bool    SendCaptchaAnswer(const std::string& answer) override;                   // VA: 0x004C96A0
    bool    BindWindowHandle(HWND hwnd) override;                                    // VA: 0x004C76C0

    [[nodiscard]] CNetEngine&     Engine() noexcept { return m_engine; }
    [[nodiscard]] CClientProcess& Process() noexcept { return m_process; }
    [[nodiscard]] const std::vector<uint8_t>& GetCaptchaImagePayload() const noexcept { return m_shared.captchaImage; }
    [[nodiscard]] uint8_t GetCaptchaFlags() const noexcept { return m_shared.captchaFlags; }

    // A patch that carries container targets needs the launcher's own Media
    // container closed while the transfer writes into it.
    void SetPatchContainerHook(std::function<void(bool)> hook) {
        m_process.SetPatchContainerHook(std::move(hook));
    }
    // Called on the network thread once the patch file list is parsed and before
    // the download session builds its requests, so a resume record can still
    // suppress those requests.
    void SetPatchFileListHook(std::function<void(uint32_t)> hook) {
        m_process.SetPatchFileListHook(std::move(hook));
    }

private:
    HWND                   m_hwnd{nullptr};
    CNetEngine             m_engine;
    CClientProcess         m_process;
    ClientNetSharedState   m_shared{};
    ClientNetPatchProgress m_patch{};
    bool                   m_engineStarted{false};
};
