// Native File: JMX_Library/NetEngine/SockStream.cpp
// RTTI Class: CSockStream (0x00E1A990)
// VAs: 0x004A6EE0, 0x004AFF50..0x004B2430

#include "SockStream.h"
#include "NetEngine.h"
#include "ServiceObject.h"
#include "Session.h"
#include "SockSystem.h"

#include <cstring>

// VA: 0x004AFF50
CSockStream::CSockStream() {
    m_sendBuf.Init(IoOpType::Send, false);
    m_recvBuf.Init(IoOpType::RecvCont, false);
    m_disconnectBuf.Init(IoOpType::Disconnect, false);
    m_sendBuf.ownerSocket       = this;
    m_recvBuf.ownerSocket       = this;
    m_disconnectBuf.ownerSocket = this;
    m_sendBuf.AllocateStorage();
    m_recvBuf.AllocateStorage();
    ResetSessionState();
}

// VA: 0x004A6EE0 / 0x004B00D0
CSockStream::~CSockStream() {
    Close();
    if (m_sendQueue) {
        delete m_sendQueue;
        m_sendQueue = nullptr;
    }
}

// VA: 0x004B01E0
void CSockStream::ResetSessionState() {
    CAutoLock guard(m_cs);
    m_msgCopyOffset   = 0;
    m_recvBytesCopied = 0;
    m_sendBuf.Reset();
    m_recvBuf.Reset();
    m_disconnectBuf.Reset();
    m_isSendingFile = 0;
    m_session       = nullptr;
    m_lastRecvTick  = 0;
    m_handshakeDone = 0;
    m_closeReason   = 0;
    m_secFlags      = 0;
    m_seqSeed2      = 0;
    m_seqSeed1      = 0;
    m_seqCurrent    = 0;
    m_crcCtx.Reset();
    std::memset(&m_peerAddr, 0, sizeof(m_peerAddr));

    CNetEngine* engine = CNetEngine::Global();
    if (m_pendingSendMsg) {
        m_pendingSendMsg->FlushReadToWrite();
        if (engine) {
            engine->FreeMsg(m_pendingSendMsg);
        }
        m_pendingSendMsg = nullptr;
    }
    if (m_partialRecvMsg) {
        m_partialRecvMsg->FlushReadToWrite();
        if (engine) {
            engine->FreeMsg(m_partialRecvMsg);
        }
        m_partialRecvMsg = nullptr;
    }
    m_handshakeMask = 0;
}

// VA: 0x004B0450
int32_t CSockStream::Close() {
    CAutoLock   guard(m_cs);
    CNetEngine* engine = CNetEngine::Global();
    if (m_sendQueue && engine) {
        CMsg* queued = nullptr;
        while (m_sendQueue->Pop(&queued, 0, 1) && queued) {
            engine->FreeMsg(queued);
            queued = nullptr;
        }
    }
    if (m_state == 1 && m_socket != INVALID_SOCKET) {
        if (m_direction) {
            shutdown(m_socket, SD_SEND);
            char  dummy[8]{};
            DWORD bytesRet = 0;
            WSAIoctl(m_socket, FIONREAD, nullptr, 0, dummy, sizeof(dummy), &bytesRet, nullptr, nullptr);
        } else {
            linger l{1, 0};
            setsockopt(m_socket, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&l), sizeof(l));
        }
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }
    m_state = -1;
    if (!engine || !engine->IsShuttingDown()) {
        ResetSessionState();
    }
    return 0;
}

// VA: 0x004B0350
uint8_t CSockStream::RequestGracefulClose(uint32_t closeReason) {
    CAutoLock guard(m_cs);
    uint8_t   status = 0;
    if (!m_handshakeDone) {
        status = 3;
    }
    if (m_closeReason != 0) {
        status = 2;
    } else if (status == 0) {
        m_closeReason = static_cast<int32_t>(closeReason);
        if (CSockSystem::s_pfnTransmitFile) {
            if (!CSockSystem::s_pfnTransmitFile(
                    m_socket, nullptr, 0, 0, &m_disconnectBuf.overlapped, nullptr, TF_DISCONNECT | TF_REUSE_SOCKET) &&
                WSAGetLastError() != ERROR_IO_PENDING) {
                CBaseSocket::Close();
            }
        } else {
            CBaseSocket::Close();
        }
        return 1;
    }
    if (closeReason == 2) {
        CBaseSocket::Close();
    }
    return status;
}

// VA: 0x004B0A90
int32_t CSockStream::BindProactor(CServiceObjectSock* proactor, int32_t param) {
    if (!proactor) {
        return 0;
    }
    if (!proactor->AttachSocket(m_socket, reinterpret_cast<ULONG_PTR>(this), this, param)) {
        return 0;
    }
    return PostRecv() == 0 ? 1 : 0;
}

// VA: 0x004B05F0
void CSockStream::ConfigureRuntimeMode() {
    CNetEngine* engine = CNetEngine::Global();
    const bool  isWin9x = engine && engine->IsWin9xPlatform();
    m_streamMode = isWin9x ? 1 : (engine ? engine->GetStreamSendMode(m_direction) : 0);
    if (m_streamMode == 1 && !m_sendQueue) {
        if (isWin9x) {
            m_sendQueue = new CQueMT9x<CMsg*>();
        } else {
            m_sendQueue = new CQueMT<CMsg*>(0);
        }
    }
}

// VA: 0x004B0870
bool CSockStream::Connect(const sockaddr* localBind, const sockaddr* remoteAddr) {
    if (!remoteAddr || !CreateSocketHandle(1, SOCK_STREAM, true)) {
        return false;
    }
    if (localBind) {
        bind(m_socket, localBind, sizeof(sockaddr_in));
    }
    if (connect(m_socket, remoteAddr, sizeof(sockaddr_in)) == SOCKET_ERROR) {
        return false;
    }
    ConfigureRuntimeMode();
    m_lastRecvTick = GetTickCount();
    std::memcpy(&m_peerAddr, remoteAddr, sizeof(sockaddr_in));
    return true;
}

// VA: 0x004B0900
bool CSockStream::AcceptAsync(SOCKET listenSocket) {
    if (!CreateSocketHandle(0, SOCK_STREAM, true)) {
        return false;
    }
    CNetEngine* engine = CNetEngine::Global();
    if (engine && engine->IsWin9xPlatform()) {
        // Win9x accepts synchronously on FD_ACCEPT
    } else if (CSockSystem::s_pfnAcceptEx) {
        DWORD bytes = 0;
        if (!CSockSystem::s_pfnAcceptEx(
                listenSocket, m_socket, m_recvBuf.storage, 0, 32, 32, &bytes, &m_recvBuf.overlapped) &&
            WSAGetLastError() != ERROR_IO_PENDING) {
            CBaseSocket::Close();
            return false;
        }
    } else {
        return false;
    }
    ConfigureRuntimeMode();
    m_lastRecvTick = GetTickCount();
    return true;
}

// VA: 0x004B0AD0
bool CSockStream::AcceptUpdateContext(SOCKET listenSocket) {
    return setsockopt(
               m_socket,
               SOL_SOCKET,
               SO_UPDATE_ACCEPT_CONTEXT,
               reinterpret_cast<const char*>(&listenSocket),
               sizeof(listenSocket)) != SOCKET_ERROR;
}

// VA: 0x004B0990
int32_t CSockStream::AcceptSyncOrComplete(SOCKET listenSocket) {
    if (listenSocket == INVALID_SOCKET) {
        return 0x8002;
    }
    CNetEngine* engine = CNetEngine::Global();
    if (engine && engine->IsWin9xPlatform()) {
        m_socket = accept(listenSocket, nullptr, nullptr);
        if (m_socket == INVALID_SOCKET) {
            return 0x8002;
        }
        int len = sizeof(sockaddr_in);
        getpeername(m_socket, reinterpret_cast<sockaddr*>(&m_peerAddr), &len);
    } else {
        if (!AcceptUpdateContext(listenSocket)) {
            return 0x800E;
        }
        if (CSockSystem::s_pfnGetAcceptExSockaddrs && m_recvBuf.storage) {
            LPSOCKADDR localSa  = nullptr;
            LPSOCKADDR remoteSa = nullptr;
            int        localLen = 0;
            int        remoteLen = 0;
            CSockSystem::s_pfnGetAcceptExSockaddrs(
                m_recvBuf.storage, 0, 32, 32, &localSa, &localLen, &remoteSa, &remoteLen);
            if (remoteSa && remoteLen >= static_cast<int>(sizeof(sockaddr_in))) {
                std::memcpy(&m_peerAddr, remoteSa, sizeof(sockaddr_in));
            }
        }
    }
    return 0;
}

// VA: 0x004B0770
uint32_t CSockStream::GetSessionID() const noexcept {
    return m_session ? m_session->GetSessionID() : 0;
}

// VA: 0x004B0740
uint32_t CSockStream::GetIdleTimeMs() const noexcept {
    return GetTickCount() - m_lastRecvTick;
}

uint8_t CSockStream::NextOutgoingSeq() noexcept {
    const uint8_t next = static_cast<uint8_t>(m_seqSeed2 * (m_seqSeed1 + static_cast<uint8_t>(~m_seqCurrent)));
    m_seqCurrent       = static_cast<uint8_t>(next ^ (next >> 4));
    return m_seqCurrent;
}

uint8_t CSockStream::NextExpectedIncomingSeq() noexcept {
    return NextOutgoingSeq();
}

// VA: 0x004B0CC0
void CSockStream::ApplySecurityState(uint8_t flags, uint32_t crcSeed, uint8_t crcTableIdx) noexcept {
    m_secFlags = flags;
    if ((flags & 1u) != 0) {
        return;
    }
    if ((flags & 2u) != 0) {
        // Key updated explicitly via BlowFish / SendSecurityPacket
    }
    if ((flags & 4u) != 0) {
        uint32_t prng = crcSeed ? crcSeed : 0x9AC12B36u; // (uint32_t)-1698712650
        const uint8_t b0 = AdvanceNetPrng(prng);
        const uint8_t b1 = AdvanceNetPrng(prng);
        const uint8_t b2 = AdvanceNetPrng(prng);
        const uint8_t b3 = AdvanceNetPrng(prng);

        uint8_t seed1 = static_cast<uint8_t>(b1 ^ b0);
        uint8_t seed2 = static_cast<uint8_t>(b2 ^ b3);
        if (seed1 == 0) seed1 = 1;
        if (seed2 == 0) seed2 = 1;
        m_seqSeed1   = seed1;
        m_seqSeed2   = seed2;
        m_seqCurrent = static_cast<uint8_t>(seed2 ^ seed1);

        m_crcCtx.accumulator = 0xFFFFFFFFu;
        m_crcCtx.tableIndex  = crcTableIdx ? static_cast<uint32_t>(crcTableIdx) : 1u;
    }
}

// VA: 0x004B0B00
bool CSockStream::SendSecurityPacket(uint8_t flags, uint32_t crcSeed, uint8_t crcTableIdx) {
    CAutoLock   guard(m_cs);
    CNetEngine* engine = CNetEngine::Global();
    if (!engine || m_direction == 1) {
        return true;
    }
    ApplySecurityState(flags, crcSeed, crcTableIdx);
    const uint8_t engineMode = engine->GetSecurityMode();
    uint8_t wireFlags = flags;
    if ((engineMode & 2u) != 0) {
        wireFlags |= 8u;
    }

    CMsg* msg = engine->AllocMsg(0);
    if (!msg) {
        return false;
    }
    msg->SetMsgID(0x5000u);
    msg->WriteUInt8(wireFlags);
    if ((wireFlags & 2u) != 0) {
        uint8_t fixedPlaceholder[8]{};
        msg->WriteBytes(fixedPlaceholder, 8);
    }
    if ((wireFlags & 4u) != 0) {
        msg->WriteUInt32(crcSeed);
        msg->WriteUInt32(crcTableIdx);
    }
    m_handshakeMask = 6;
    if ((engineMode & 2u) != 0) {
        HandshakeInitPayload challenge{};
        m_keySender.CreateChallenge(challenge);
        msg->WriteBytes(&challenge, sizeof(challenge));
        m_handshakeMask |= 8u;
    }
    const int32_t rc = SendRawControlMsg(msg);
    msg->FlushReadToWrite();
    engine->FreeMsg(msg);
    return rc == 0;
}

int32_t CSockStream::SendRawControlMsg(CMsg* msg) {
    if (!msg) {
        return 0x8009;
    }
    InterlockedIncrement(&msg->m_refCount);
    if (m_streamMode == 1 && m_sendQueue) {
        m_sendQueue->Post(msg);
        if (m_sendBuf.writePos == m_sendBuf.readPos) {
            return OnSendCompleted(0, &m_sendBuf);
        }
        return 0;
    }
    return PostWSASend(msg);
}

// VA: 0x004B0D70
bool CSockStream::WrapOutgoingMsg(CMsg*& msg) {
    if (!msg || (m_session && m_session->IsRawMode())) {
        return false;
    }
    WireMsgHeader* hdr       = msg->Header();
    const size_t   plainSize = static_cast<size_t>(msg->GetDataSize()) + CMsg::kHeaderSize;

    if ((m_secFlags & 4u) != 0) {
        if (m_direction == 1) {
            hdr->sequence = NextOutgoingSeq();
            hdr->crc      = 0;
            hdr->crc      = ComputeCrcByte(msg->Data(), m_crcCtx, plainSize);
        } else {
            hdr->sequence = 0;
            hdr->crc      = 0;
        }
    }

    if ((m_secFlags & 2u) == 0 || !msg->IsEncrypted()) {
        if ((m_secFlags & 2u) == 0 && msg->IsEncrypted()) {
            msg->SetEncryptedFlag(false);
        }
        return false;
    }

    const size_t bodyToEncrypt = static_cast<size_t>(msg->GetDataSize()) + 4u; // opcode + sec + crc + payload
    const size_t encLen        = CBlowFish::GetOutputLength(bodyToEncrypt);
    if (encLen + 2u > CMsg::kInlineCapacity) {
        msg->SetEncryptedFlag(false);
        return false;
    }
    CNetEngine* engine = CNetEngine::Global();
    if (!engine) {
        return false;
    }
    CMsg* encMsg = engine->AllocMsg(1);
    if (!encMsg) {
        return false;
    }
    std::memcpy(encMsg->Data(), msg->Data(), 2);
    m_blowfish.Encode(msg->Data() + 2, encMsg->Data() + 2, bodyToEncrypt);
    encMsg->Header()->size = static_cast<uint16_t>((bodyToEncrypt - 4u) | 0x8000u);
    const uint16_t totalWire = static_cast<uint16_t>(encLen + 2u);
    if (totalWire >= CMsg::kHeaderSize && static_cast<int32_t>(totalWire) <= encMsg->Capacity()) {
        encMsg->SetWritePos(totalWire);
        encMsg->SetReadPos(totalWire);
    }
    msg = encMsg;
    return true;
}

// VA: 0x004B0F60
int32_t CSockStream::UnwrapIncomingMsg(uint16_t& outDataSize) {
    if (!m_partialRecvMsg) {
        return 0x8009;
    }
    WireMsgHeader* hdr = m_partialRecvMsg->Header();
    outDataSize        = hdr->size & 0x7FFFu;
    if (m_session && m_session->IsRawMode()) {
        return 0;
    }

    const bool encrypted = (hdr->size & 0x8000u) != 0;
    if (!encrypted && hdr->opcode == 0x1001u) {
        return 0;
    }
    if (encrypted) {
        if ((m_secFlags & 2u) == 0) {
            return 0x8011;
        }
        const size_t encBytes = CBlowFish::GetOutputLength(static_cast<size_t>(outDataSize) + 4u);
        if (encBytes + 2u > 0x1000u) {
            return 0x800D;
        }
        m_blowfish.Decode(m_partialRecvMsg->Data() + 2, m_partialRecvMsg->Data() + 2, encBytes);
    }

    if ((m_secFlags & 4u) != 0) {
        if (m_direction != 0) {
            if (hdr->sequence != 0) return 0x800B;
            if (hdr->crc != 0) return 0x800C;
        } else {
            const uint8_t expectedSeq = NextExpectedIncomingSeq();
            if (hdr->sequence != expectedSeq) {
                return 0x800B;
            }
            const uint8_t recvCrc = hdr->crc;
            hdr->crc              = 0;
            const uint8_t calcCrc = ComputeCrcByte(
                m_partialRecvMsg->Data(), m_crcCtx, static_cast<size_t>(outDataSize) + CMsg::kHeaderSize);
            if (recvCrc != calcCrc) {
                return 0x800C;
            }
        }
    }
    return 0;
}

// VA: 0x004B1100
int32_t CSockStream::PrepareSendMessage(CMsg*& msg) {
    if (m_closeReason == 6 || m_socket == INVALID_SOCKET) {
        return 0x8002;
    }
    bool replaced = false;
    if (m_handshakeDone == 1) {
        replaced = WrapOutgoingMsg(msg);
    }
    msg->opSubtype = 0;
    if (!replaced) {
        InterlockedIncrement(&msg->m_refCount);
    }
    return 0;
}

// VA: 0x004B10D0 / 0x004B1150 / 0x004B1200
int32_t CSockStream::SendMsg(CMsg* msg) {
    if (!msg) {
        return 0x8009;
    }
    if (!m_secFlags || !m_handshakeDone) {
        return 0x8010;
    }
    CAutoLock guard(m_cs);
    CMsg*     sendPtr = msg;
    const int32_t prepRc = PrepareSendMessage(sendPtr);
    if (prepRc != 0) {
        return prepRc;
    }

    if (m_streamMode == 1 && m_sendQueue) {
        CNetEngine* engine = CNetEngine::Global();
        const uint32_t limit = engine ? engine->GetSendQueueLimit(m_direction) : 0xFFFFFFFFu;
        if (limit != 0xFFFFFFFFu && static_cast<uint32_t>(m_sendQueue->Count()) > limit) {
            if (sendPtr != msg && engine) {
                engine->FreeMsg(sendPtr);
            }
            return 0x8015; // NERR_PEER_DOESNT_RESPONSE
        }
        m_sendQueue->Post(sendPtr);
        if (m_sendBuf.writePos == m_sendBuf.readPos) {
            return OnSendCompleted(0, &m_sendBuf);
        }
        return 0;
    }

    return PostWSASend(sendPtr);
}

// VA: 0x004B1370
int32_t CSockStream::PostWSASend(IoOverlappedHeader* ioHeader) {
    if (!ioHeader) {
        return 0x8009;
    }
    if (ioHeader->isStreamBuffer == 0) {
        auto* m      = static_cast<CMsg*>(ioHeader);
        m->wsaBuf.buf = reinterpret_cast<CHAR*>(m->Data());
        m->wsaBuf.len = m->WritePos();
        m->opType     = IoOpType::Send;
    } else {
        if (m_sendBuf.writePos == m_sendBuf.readPos) {
            return 6;
        }
        m_sendBuf.opType = IoOpType::Send;
        m_sendBuf.PrepareWSABuf();
    }
    InterlockedIncrement(&m_outstandingSends);
    DWORD sent = 0;
    if (WSASend(m_socket, &ioHeader->wsaBuf, ioHeader->wsaBufCount, &sent, 0, &ioHeader->overlapped, nullptr) ==
        SOCKET_ERROR) {
        const int err = WSAGetLastError();
        if (err == WSA_IO_PENDING) {
            return 0;
        }
        InterlockedDecrement(&m_outstandingSends);
        if (err == WSAEWOULDBLOCK || err == ERROR_NOT_ENOUGH_MEMORY || err == WSAENOBUFS) {
            return 0x8005;
        }
        return 0x8002;
    }
    return 0;
}

// VA: 0x004B16F0
bool CSockStream::PopNextSendMessage() {
    if (!m_pendingSendMsg && m_sendQueue) {
        CMsg* next = nullptr;
        if (m_sendQueue->Pop(&next, 0, 1) && next) {
            m_pendingSendMsg = next;
            m_msgCopyOffset  = 0;
            return true;
        }
        return false;
    }
    return m_pendingSendMsg != nullptr;
}

// VA: 0x004B1730 / 0x004B1750
int32_t CSockStream::OnSendCompleted(uint32_t bytesTransferred, IoOverlappedHeader* overlapped) {
    CNetEngine* engine = CNetEngine::Global();
    if (m_streamMode == 0) {
        if (overlapped && overlapped->isStreamBuffer == 0 && engine) {
            engine->FreeMsg(static_cast<CMsg*>(overlapped));
        }
        return 0;
    }

    if (overlapped && bytesTransferred > 0) {
        auto* buf = static_cast<IoOverlappedBuffer*>(overlapped);
        if (buf->readPos + bytesTransferred <= buf->writePos) {
            buf->readPos += bytesTransferred;
        }
        if (buf->readPos == buf->writePos) {
            buf->readPos  = 0;
            buf->writePos = 0;
        } else if (buf->readPos > 0) {
            const uint32_t remain = buf->writePos - buf->readPos;
            std::memmove(buf->storage, buf->storage + buf->readPos, remain);
            buf->writePos = remain;
            buf->readPos  = 0;
        }
    }

    while (PopNextSendMessage()) {
        const uint16_t hdrSize = m_pendingSendMsg->Header()->size;
        uint32_t       msgTotal = 0;
        if ((hdrSize & 0x8000u) != 0) {
            const size_t enc = CBlowFish::GetOutputLength(static_cast<size_t>(hdrSize & 0x7FFFu) + 4u);
            msgTotal         = static_cast<uint32_t>(enc + 2u);
        } else {
            msgTotal = static_cast<uint32_t>((hdrSize & 0x7FFFu) + CMsg::kHeaderSize);
        }
        const uint32_t remainMsg = msgTotal - m_msgCopyOffset;
        const uint32_t availBuf  = IoOverlappedBuffer::kStorageCapacity - m_sendBuf.writePos;
        const uint32_t copyLen   = (remainMsg < availBuf) ? remainMsg : availBuf;
        if (copyLen > 0) {
            std::memcpy(
                m_sendBuf.storage + m_sendBuf.writePos,
                m_pendingSendMsg->Data() + m_msgCopyOffset,
                copyLen);
            m_sendBuf.writePos += copyLen;
            m_msgCopyOffset += copyLen;
        }
        if (m_msgCopyOffset < msgTotal) {
            break;
        }
        if (m_pendingSendMsg->opSubtype == 1) {
            OnFileChunkSent(m_pendingSendMsg, msgTotal);
        } else if (engine) {
            engine->FreeMsg(m_pendingSendMsg);
        }
        m_pendingSendMsg = nullptr;
        m_msgCopyOffset  = 0;
    }

    if (m_sendBuf.writePos == m_sendBuf.readPos) {
        return 0;
    }
    return PostWSASend(&m_sendBuf);
}

// VA: 0x004B1A20
bool CSockStream::BeginFileTransfer() {
    m_isSendingFile = 1;
    return OnFileChunkSent(nullptr, 0) == 0;
}

// VA: 0x004B18B0
int32_t CSockStream::OnFileChunkSent(CMsg* sentMsg, uint32_t bytesSent) {
    CNetEngine* engine = CNetEngine::Global();
    if (sentMsg && engine) {
        engine->FreeMsg(sentMsg);
    }
    if (!m_session) {
        return 0x8009;
    }
    IFile* f = m_session->GetActiveFile();
    if (!f) {
        return 0x800F;
    }
    const size_t dataSent = (bytesSent >= CMsg::kHeaderSize) ? (bytesSent - CMsg::kHeaderSize) : 0;
    if (m_session->AdvanceFileProgress(dataSent)) {
        m_session->CloseFile(true);
        return 0;
    }
    if (!engine) {
        return 0x8009;
    }
    CMsg* chunkMsg = engine->AllocMsg(0);
    if (!chunkMsg) {
        return 0x800F;
    }
    chunkMsg->SetMsgID(0x1001u);
    const uint32_t readBytes = f->ReadChunk(GetSessionID(), chunkMsg->Data() + chunkMsg->WritePos(), 4090u);
    chunkMsg->WriteBytes(nullptr, 0); // ensure header matches
    chunkMsg->Header()->size = static_cast<uint16_t>(readBytes | (chunkMsg->Header()->size & 0x8000u));
    chunkMsg->opSubtype      = 1;
    if (static_cast<int32_t>(readBytes + CMsg::kHeaderSize) <= chunkMsg->Capacity()) {
        chunkMsg->SetReadPos(static_cast<uint16_t>(readBytes + CMsg::kHeaderSize));
        chunkMsg->SetWritePos(static_cast<uint16_t>(readBytes + CMsg::kHeaderSize));
    }
    if (m_streamMode == 1 && m_sendQueue) {
        m_sendQueue->Post(chunkMsg);
        if (m_sendBuf.writePos == m_sendBuf.readPos) {
            return OnSendCompleted(0, &m_sendBuf);
        }
        return 0;
    }
    return PostWSASend(chunkMsg);
}

// VA: 0x004B1A30
int32_t CSockStream::PostRecv() {
    if (m_recvBuf.writePos == m_recvBuf.readPos) {
        m_recvBuf.writePos = 0;
    } else {
        const uint32_t remain = m_recvBuf.writePos - m_recvBuf.readPos;
        std::memmove(m_recvBuf.storage, m_recvBuf.storage + m_recvBuf.readPos, remain);
        m_recvBuf.writePos = remain;
    }
    m_recvBuf.readPos = 0;
    m_recvBuf.PrepareWSABuf();
    DWORD flags = 0;
    DWORD recvd = 0;
    if (WSARecv(
            m_socket,
            &m_recvBuf.wsaBuf,
            m_recvBuf.wsaBufCount,
            &recvd,
            &flags,
            &m_recvBuf.overlapped,
            nullptr) == SOCKET_ERROR) {
        const int err = WSAGetLastError();
        if (err == WSA_IO_PENDING) {
            return 0;
        }
        if (err == WSAEWOULDBLOCK || err == ERROR_NOT_ENOUGH_MEMORY || err == WSAENOBUFS) {
            return 0x8005;
        }
        return 0x8002;
    }
    return 0;
}

// VA: 0x004B1AF0
int32_t CSockStream::OnRecvCompleted(uint32_t bytesTransferred, IoOverlappedHeader* /*overlapped*/) {
    m_lastRecvTick = GetTickCount();
    if (!m_isSendingFile && m_handshakeDone == 0 && !m_recvBuf.storage) {
        return 0x8007;
    }
    CNetEngine* engine = CNetEngine::Global();
    if (!engine) {
        return 0x8009;
    }
    if (bytesTransferred > 0) {
        m_recvBuf.writePos += bytesTransferred;
    }

    while (true) {
        if (!m_partialRecvMsg) {
            if (m_recvBuf.writePos - m_recvBuf.readPos < CMsg::kHeaderSize) {
                if (bytesTransferred == 0) {
                    return 0x8002;
                }
                return PostRecv();
            }
            m_partialRecvMsg = engine->AllocMsg(0);
            if (!m_partialRecvMsg) {
                return 0x800F;
            }
            const uint32_t avail  = m_recvBuf.writePos - m_recvBuf.readPos;
            const uint32_t toCopy = (avail < CMsg::kHeaderSize) ? avail : static_cast<uint32_t>(CMsg::kHeaderSize);
            std::memcpy(m_partialRecvMsg->Data(), m_recvBuf.storage + m_recvBuf.readPos, toCopy);
            m_recvBuf.readPos += toCopy;
            m_recvBytesCopied = toCopy;

            const size_t totalNeeded = static_cast<size_t>(m_partialRecvMsg->GetDataSize()) + CMsg::kHeaderSize;
            if (totalNeeded > CMsg::kInlineCapacity) {
                if (totalNeeded > 0x7FFFu || !m_partialRecvMsg->EnsureCapacity(totalNeeded)) {
                    m_partialRecvMsg->FlushReadToWrite();
                    engine->FreeMsg(m_partialRecvMsg);
                    m_partialRecvMsg  = nullptr;
                    m_recvBytesCopied = 0;
                    return 0x800D;
                }
            }
        }

        const uint16_t rawSize = m_partialRecvMsg->Header()->size;
        size_t         wireBytes = 0;
        if ((m_secFlags & 2u) != 0 && (rawSize & 0x8000u) != 0) {
            const size_t enc = CBlowFish::GetOutputLength(static_cast<size_t>(rawSize & 0x7FFFu) + 4u);
            wireBytes        = enc + 2u;
        } else {
            wireBytes = static_cast<size_t>(rawSize & 0x7FFFu) + CMsg::kHeaderSize;
        }

        if (wireBytes < m_recvBytesCopied) {
            m_partialRecvMsg->FlushReadToWrite();
            engine->FreeMsg(m_partialRecvMsg);
            m_partialRecvMsg  = nullptr;
            m_recvBytesCopied = 0;
            return 0x800D;
        }

        const size_t needMore = wireBytes - m_recvBytesCopied;
        if (static_cast<int32_t>(m_recvBytesCopied + needMore) > m_partialRecvMsg->Capacity()) {
            m_partialRecvMsg->FlushReadToWrite();
            engine->FreeMsg(m_partialRecvMsg);
            m_partialRecvMsg  = nullptr;
            m_recvBytesCopied = 0;
            return 0x800D;
        }

        const uint32_t avail = m_recvBuf.writePos - m_recvBuf.readPos;
        const size_t   copy  = (needMore < avail) ? needMore : avail;
        if (copy > 0) {
            std::memcpy(
                m_partialRecvMsg->Data() + m_recvBytesCopied,
                m_recvBuf.storage + m_recvBuf.readPos,
                copy);
            m_recvBuf.readPos += static_cast<uint32_t>(copy);
            m_recvBytesCopied += static_cast<uint32_t>(copy);
        }
        if (copy != needMore) {
            if (bytesTransferred == 0) {
                return 0x8002;
            }
            return PostRecv();
        }

        uint16_t      plainPayloadSize = 0;
        const int32_t unwrapRc         = UnwrapIncomingMsg(plainPayloadSize);
        if (unwrapRc != 0) {
            m_partialRecvMsg->FlushReadToWrite();
            engine->FreeMsg(m_partialRecvMsg);
            m_partialRecvMsg  = nullptr;
            m_recvBytesCopied = 0;
            return unwrapRc;
        }
        if (static_cast<int32_t>(plainPayloadSize + CMsg::kHeaderSize) > m_partialRecvMsg->Capacity()) {
            m_partialRecvMsg->FlushReadToWrite();
            engine->FreeMsg(m_partialRecvMsg);
            m_partialRecvMsg  = nullptr;
            m_recvBytesCopied = 0;
            return 0x800D;
        }
        m_partialRecvMsg->SetReadPos(static_cast<uint16_t>(CMsg::kHeaderSize));
        m_partialRecvMsg->SetWritePos(static_cast<uint16_t>(plainPayloadSize + CMsg::kHeaderSize));
        m_partialRecvMsg->SetSessionID(GetSessionID());

        const int32_t dispatchRc =
            m_handshakeDone ? OnSessionMessage(m_partialRecvMsg) : OnMsgReceivedBeforeHandshake(m_partialRecvMsg);
        if (dispatchRc != 0) {
            m_partialRecvMsg->FlushReadToWrite();
            engine->FreeMsg(m_partialRecvMsg);
            m_partialRecvMsg  = nullptr;
            m_recvBytesCopied = 0;
            return dispatchRc;
        }
        m_partialRecvMsg  = nullptr;
        m_recvBytesCopied = 0;
    }
}

// VA: 0x004B1570
int32_t CSockStream::OnIOComplete(uint32_t bytesTransferred, IoOverlappedHeader* overlapped) {
    CAutoLock guard(m_cs);
    if (m_isSendingFile && overlapped && overlapped->opType == IoOpType::RecvCont) {
        return 0;
    }
    if (!overlapped) {
        return 0x8003;
    }
    if (m_socket == INVALID_SOCKET) {
        return 0x8008;
    }
    if (overlapped->opType == IoOpType::Send) {
        const LONG prev = InterlockedExchange(&m_outstandingSends, m_outstandingSends);
        if (prev == 0) {
            return 18;
        }
        InterlockedDecrement(&m_outstandingSends);
        return OnSendCompleted(bytesTransferred, overlapped);
    }
    if (overlapped->opType == IoOpType::RecvCont || overlapped->opType == IoOpType::RecvInit) {
        return OnRecvCompleted(bytesTransferred, overlapped);
    }
    return 0;
}

// VA: 0x004B22B0
bool CSockStream::CheckSecurityModeCompleted() const noexcept {
    CNetEngine* engine = CNetEngine::Global();
    const uint8_t mode = engine ? engine->GetSecurityMode() : 0;
    if ((mode & 1u) != 0) {
        if ((m_handshakeMask & 0x10u) == 0 && (m_handshakeMask & 2u) != 0 && (m_handshakeMask & 4u) != 0) {
            return true;
        }
    }
    if ((mode & 2u) != 0) {
        if ((m_handshakeMask & 2u) != 0 && (m_handshakeMask & 4u) != 0 &&
            (m_handshakeMask & 8u) != 0 && (m_handshakeMask & 0x10u) != 0) {
            return true;
        }
    }
    return false;
}

// VA: 0x004B2400 -> 0x004AD400
void CSockStream::TransitionToAuthenticated() {
    m_handshakeDone = 1;
    if (m_session) {
        m_session->PostSystemNotice(0x1003u, m_session->GetSessionID(), 6u);
    }
}

// VA: 0x004B2300 / 0x004B23B0
int32_t CSockStream::OnSessionMessage(CMsg* msg) {
    if (!msg || !m_session) {
        return 0x8009;
    }
    CNetEngine* engine = CNetEngine::Global();
    if (msg->GetMsgID() == 0x1001u) {
        IFile* f = m_session->GetActiveFile();
        if (!f || !f->IsValid()) {
            msg->FlushReadToWrite();
            if (engine) engine->FreeMsg(msg);
            return 0x800F;
        }
        const uint16_t dataLen = msg->GetDataSize();
        const uint32_t written = f->Write(GetSessionID(), msg->Data() + msg->ReadPos(), dataLen);
        // The sink stays open until the download server reports the file as
        // delivered (0xA004); CFileTransMgr imports from the still-open IFile
        // and closes it afterwards.
        m_session->AdvanceFileProgress(written);
        // The launcher's gauge rows previously waited for 0x6902, an opcode the
        // shipped download server never sends. Feed the same progress from the
        // bytes actually written to the sink so the rows advance per chunk.
        if (engine) {
            engine->NotifyFileProgress(GetSessionID(),
                                       static_cast<uint32_t>(m_session->GetFileProgress()));
        }
        msg->FlushReadToWrite();
        if (engine) engine->FreeMsg(msg);
        return 0;
    }

    if (engine) {
        IQue<CMsg*>* recvQue = engine->GetRecvQue(m_session->GetEventMask());
        if (!recvQue) {
            return 0x8013;
        }
        recvQue->Post(msg);
        return 0;
    }
    return 0x8013;
}

// VA: 0x004B1DA0
int32_t CSockStream::OnMsgReceivedBeforeHandshake(CMsg* msg) {
    CNetEngine* engine = CNetEngine::Global();
    if (!msg || !engine) {
        return 0x8010;
    }

    auto dispatchRawSend = [&](CMsg* out) -> int32_t {
        if (!out) return 0x8009;
        CMsg* sendPtr = out;
        if (m_streamMode == 1 && m_sendQueue) {
            InterlockedIncrement(&sendPtr->m_refCount);
            m_sendQueue->Post(sendPtr);
            return (m_sendBuf.writePos == m_sendBuf.readPos) ? OnSendCompleted(0, &m_sendBuf) : 0;
        }
        InterlockedIncrement(&sendPtr->m_refCount);
        return PostWSASend(sendPtr);
    };

    if (m_direction == 1) {
        // Active (client) side handshake
        if (msg->GetMsgID() != 0x5000u) {
            m_handshakeMask = 0;
            return 0x8010;
        }
        uint8_t  flags       = 0;
        uint32_t crcSeed     = 0;
        uint32_t crcTableIdx = 0;
        uint8_t  dummyBlow[8]{};
        msg->ReadUInt8(flags);
        if ((flags & 2u) != 0) {
            msg->ReadBytes(dummyBlow, sizeof(dummyBlow));
        }
        if ((flags & 4u) != 0) {
            msg->ReadUInt32(crcSeed);
            msg->ReadUInt32(crcTableIdx);
        }

        if ((flags & 0x10u) == 0) {
            ApplySecurityState(flags, crcSeed, static_cast<uint8_t>(crcTableIdx));
            if ((flags & 1u) == 0 && (flags & 2u) != 0) {
                m_blowfish.Initialize(dummyBlow, sizeof(dummyBlow));
            }
            if ((flags & 8u) != 0) {
                HandshakeInitPayload challenge{};
                msg->ReadBytes20(&challenge);
                m_keyRecipient.AcceptChallenge(challenge);
                HandshakeResponsePayload response{};
                m_keyRecipient.BuildResponse(response);

                CMsg* reply = engine->AllocMsg(0);
                reply->SetMsgID(0x5000u);
                reply->WriteBytes(&response, sizeof(response));
                if ((m_secFlags & 4u) != 0) {
                    reply->Header()->sequence = NextOutgoingSeq();
                    reply->Header()->crc = ComputeCrcByte(reply->Data(), m_crcCtx, reply->WritePos());
                }
                const int32_t sendRc = dispatchRawSend(reply);
                reply->FlushReadToWrite();
                engine->FreeMsg(reply);
                if (sendRc != 0) return sendRc;
                msg->FlushReadToWrite();
                engine->FreeMsg(msg);
                return 0;
            }
            CMsg* ack = engine->AllocMsg(0);
            ack->SetMsgID(0x9000u);
            if ((flags & 4u) != 0) {
                ack->Header()->sequence = NextOutgoingSeq();
                ack->Header()->crc      = ComputeCrcByte(ack->Data(), m_crcCtx, ack->WritePos());
            } else {
                ack->Header()->sequence = 0;
                ack->Header()->crc      = 0;
            }
            const int32_t sendRc = dispatchRawSend(ack);
            ack->FlushReadToWrite();
            engine->FreeMsg(ack);
            msg->FlushReadToWrite();
            engine->FreeMsg(msg);
            if (sendRc != 0) return sendRc;
            TransitionToAuthenticated();
            return 0;
        }

        // Server Ack (0x5000 with bit 0x10 set)
        uint8_t serverSig[8]{};
        msg->ReadBytes(serverSig, sizeof(serverSig));
        if (!m_keyRecipient.VerifyServerAckSignature(serverSig)) {
            m_handshakeMask = 0;
            return 0x8010;
        }
        uint8_t finalKey[8]{};
        m_keyRecipient.DeriveFinalSessionKey(finalKey);
        m_blowfish.Initialize(finalKey, sizeof(finalKey));

        CMsg* ack = engine->AllocMsg(0);
        ack->SetMsgID(0x9000u);
        ack->Header()->sequence = NextOutgoingSeq();
        ack->Header()->crc      = ComputeCrcByte(ack->Data(), m_crcCtx, ack->WritePos());
        const int32_t sendRc    = dispatchRawSend(ack);
        ack->FlushReadToWrite();
        engine->FreeMsg(ack);
        msg->FlushReadToWrite();
        engine->FreeMsg(msg);
        if (sendRc != 0) return sendRc;
        TransitionToAuthenticated();
        return 0;
    }

    // Passive (server) side handshake
    if (m_handshakeMask == 0) {
        return 0x8010;
    }
    const uint16_t msgId = msg->GetMsgID();
    if (msgId == 0x5000u) {
        if ((m_handshakeMask & 2u) == 0 || (m_handshakeMask & 4u) == 0 || (m_handshakeMask & 8u) == 0) {
            m_handshakeMask = 0;
            return 0x8010;
        }
        if (msg->GetDataSize() != sizeof(HandshakeResponsePayload)) {
            m_handshakeMask = 0;
            return 0x8010;
        }
        HandshakeResponsePayload response{};
        msg->ReadBytes12(&response);
        if (!m_keySender.VerifyPeerResponse(response)) {
            m_handshakeMask = 0;
            return 0x8010;
        }
        CMsg* serverAck = engine->AllocMsg(0);
        serverAck->SetMsgID(0x5000u);
        serverAck->WriteUInt8(0x10u);
        uint8_t ackSig[8]{};
        m_keySender.CreateServerAckSignature(ackSig);
        serverAck->WriteBytes(ackSig, sizeof(ackSig));
        const int32_t sendRc = dispatchRawSend(serverAck);
        serverAck->FlushReadToWrite();
        engine->FreeMsg(serverAck);

        uint8_t finalKey[8]{};
        m_keySender.DeriveFinalSessionKey(finalKey);
        m_blowfish.Initialize(finalKey, sizeof(finalKey));
        m_handshakeMask |= 0x10u;
        if (sendRc != 0) return sendRc;
        msg->FlushReadToWrite();
        engine->FreeMsg(msg);
        return 0;
    }
    if (msgId == 0x9000u) {
        if (!CheckSecurityModeCompleted()) {
            m_handshakeMask = 0;
            return 0x8010;
        }
        msg->FlushReadToWrite();
        engine->FreeMsg(msg);
        TransitionToAuthenticated();
        return 0;
    }

    m_handshakeMask = 0;
    return 0x8010;
}
