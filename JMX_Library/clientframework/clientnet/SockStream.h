#pragma once

// Native File: JMX_Library/NetEngine/SockStream.cpp (header companion)
// RTTI Class: CSockStream (VTable VA: 0x00E1A990, 5 methods)

#include "BaseSocket.h"
#include "BlowFish.h"
#include "KeyExchange.h"
#include "Msg.h"
#include "Que.h"

#include <cstdint>

class CSession;

// VA: 0x004A6EE0, 0x004AFF50..0x004B2430
class CSockStream : public CBaseSocket {
public:
    // VA: 0x004AFF50
    CSockStream();

    // VA: 0x004A6EE0 / 0x004B00D0
    ~CSockStream() override;

    // VA: 0x004B0A90
    int32_t BindProactor(CServiceObjectSock* proactor, int32_t param) override;

    // VA: 0x004B1570
    int32_t OnIOComplete(uint32_t bytesTransferred, IoOverlappedHeader* overlapped) override;

    // VA: 0x004AFD20
    void OnTimerTick() override {}

    // VA: 0x004B0450
    int32_t Close() override;

    // VA: 0x004B01E0
    void ResetSessionState();

    // VA: 0x004B0870
    bool Connect(const sockaddr* localBind, const sockaddr* remoteAddr);

    // VA: 0x004B0900
    bool AcceptAsync(SOCKET listenSocket);

    // VA: 0x004B0990
    int32_t AcceptSyncOrComplete(SOCKET listenSocket);

    // VA: 0x004B05F0
    void ConfigureRuntimeMode();

    // VA: 0x004B0350
    uint8_t RequestGracefulClose(uint32_t closeReason);

    // VA: 0x004B0B00
    bool SendSecurityPacket(uint8_t flags, uint32_t crcSeed = 0, uint8_t crcTableIdx = 0);

    // VA: 0x004B10D0 / 0x004B1150 / 0x004B1200
    int32_t SendMsg(CMsg* msg);

    // VA: 0x004B1A20 / 0x004B18B0
    bool BeginFileTransfer();
    void ClearSendingFile() noexcept { m_isSendingFile = 0; }

    // VA: 0x004B1A30
    int32_t PostRecv();
    bool    StartReceiving() { return PostRecv() == 0; }

    // VA: 0x004B0740 / 0x004B0770 / 0x004B0840
    void             BindSession(CSession* session) noexcept { m_session = session; }
    [[nodiscard]] uint32_t GetSessionID() const noexcept;
    [[nodiscard]] uint32_t GetIdleTimeMs() const noexcept;
    [[nodiscard]] const sockaddr_in& GetPeerAddr() const noexcept { return m_peerAddr; }
    [[nodiscard]] int32_t  GetCloseReason() const noexcept { return m_closeReason; }
    [[nodiscard]] IoOverlappedBuffer* GetRecvBuffer() noexcept { return &m_recvBuf; }
    [[nodiscard]] IoOverlappedBuffer* GetSendBuffer() noexcept { return &m_sendBuf; }
    [[nodiscard]] IQue<CMsg*>*        GetSendQueue() const noexcept { return m_sendQueue; }

    bool    AcceptUpdateContext(SOCKET listenSocket);

private:
    int32_t SendRawControlMsg(CMsg* msg);
    // VA: 0x004B0CC0
    void ApplySecurityState(uint8_t flags, uint32_t crcSeed, uint8_t crcTableIdx) noexcept;

    // VA: 0x004B0D70
    bool WrapOutgoingMsg(CMsg*& msg);

    // VA: 0x004B0F60
    int32_t UnwrapIncomingMsg(uint16_t& outDataSize);

    // VA: 0x004B1AF0
    int32_t OnRecvCompleted(uint32_t bytesTransferred, IoOverlappedHeader* overlapped);

    // VA: 0x004B1730 / 0x004B1750
    int32_t OnSendCompleted(uint32_t bytesTransferred, IoOverlappedHeader* overlapped);

    // VA: 0x004B18B0
    int32_t OnFileChunkSent(CMsg* sentMsg, uint32_t bytesSent);

    // VA: 0x004B1370
    int32_t PostWSASend(IoOverlappedHeader* ioHeader);

    // VA: 0x004B16F0
    bool PopNextSendMessage();

    // VA: 0x004B1100
    int32_t PrepareSendMessage(CMsg*& msg);

    // VA: 0x004B1DA0
    int32_t OnMsgReceivedBeforeHandshake(CMsg* msg);

    // VA: 0x004B22B0
    bool CheckSecurityModeCompleted() const noexcept;

    // VA: 0x004B2300 / 0x004B23B0
    int32_t OnSessionMessage(CMsg* msg);

    // VA: 0x004B2400
    void TransitionToAuthenticated();

    uint8_t  NextOutgoingSeq() noexcept;
    uint8_t  NextExpectedIncomingSeq() noexcept;

    sockaddr_in        m_peerAddr{};            // +80
    IoOverlappedBuffer m_sendBuf{};             // +96
    IoOverlappedBuffer m_recvBuf{};             // +164
    IoOverlappedBuffer m_disconnectBuf{};       // +232
    uint32_t           m_lastRecvTick{0};       // +300
    int32_t            m_closeReason{0};        // +304
    CMsg*              m_pendingSendMsg{nullptr}; // +308
    CMsg*              m_partialRecvMsg{nullptr}; // +312
    CSession*          m_session{nullptr};      // +316
    IQue<CMsg*>*       m_sendQueue{nullptr};    // +320
    uint32_t           m_msgCopyOffset{0};      // +324
    uint32_t           m_recvBytesCopied{0};    // +328
    volatile LONG      m_outstandingSends{0};   // +332
    int32_t            m_isSendingFile{0};      // +336
    int32_t            m_handshakeDone{0};      // +340
    CBlowFish          m_blowfish;              // +344
    SCrcContext        m_crcCtx;                // +356
    uint8_t            m_seqCurrent{0};         // +364
    uint8_t            m_seqSeed1{0};           // +365
    uint8_t            m_seqSeed2{0};           // +366
    uint8_t            m_secFlags{0};           // +367
    CKeySender         m_keySender;             // +368
    CKeyRepicient      m_keyRecipient;          // +440
    uint8_t            m_handshakeMask{0};      // +512
    int32_t            m_streamMode{0};         // 0=direct, 1=queued
};
