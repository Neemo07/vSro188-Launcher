// Native File: JMX_Library/NetEngine/SockDatagram.cpp
// RTTI Class: CSockDatagram (0x00E1AF30)
// VAs: 0x004A6F40, 0x004C3320..0x004C40E0

#include "SockDatagram.h"
#include "NetEngine.h"
#include "ServiceObject.h"

#include <cstring>

// VA: 0x004C3330
CSockDatagram::CSockDatagram() {
    m_recvBuf.Init(IoOpType::RecvCont, false);
    m_recvBuf.ownerSocket = this;
    m_recvBuf.AllocateStorage();
    ResetState();
    m_asyncMode = 1;
}

// VA: 0x004A6F40 / 0x004C3430
CSockDatagram::~CSockDatagram() {
    Close();
    if (m_sendQueue) {
        delete m_sendQueue;
        m_sendQueue = nullptr;
    }
}

bool CSockDatagram::Bind(const sockaddr* localAddr) {
    if (!CreateSocketHandle(0, SOCK_DGRAM, true)) {
        return false;
    }
    if (localAddr) {
        if (bind(m_socket, localAddr, sizeof(sockaddr_in)) == SOCKET_ERROR) {
            return false;
        }
    }
    return true;
}

// VA: 0x004C36C0
void CSockDatagram::ResetState() {
    CAutoLock   guard(m_cs);
    CNetEngine* engine = CNetEngine::Global();
    m_recvBytesCopied  = 0;
    m_recvBuf.Reset();
    m_clientProcess = nullptr;
    m_outstandingSends = 0;
    m_reservedFlag     = 0;
    if (m_partialRecvMsg) {
        m_partialRecvMsg->FlushReadToWrite();
        if (engine) {
            engine->FreeMsg(m_partialRecvMsg);
        }
        m_partialRecvMsg = nullptr;
    }
}

// VA: 0x004C3590
int32_t CSockDatagram::Close() {
    CAutoLock   guard(m_cs);
    CNetEngine* engine = CNetEngine::Global();
    if (m_sendQueue && engine) {
        CMsg* queued = nullptr;
        while (m_sendQueue->Pop(&queued, 0, 1) && queued) {
            engine->FreeMsg(queued);
            queued = nullptr;
        }
    }
    if (m_socket != INVALID_SOCKET) {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }
    if (!engine || !engine->IsShuttingDown()) {
        ResetState();
    }
    return 0;
}

// VA: 0x004C40E0
IoOverlappedBuffer* CSockDatagram::GetOverlappedIfMatch(int32_t kind) noexcept {
    return (kind == 1) ? &m_recvBuf : nullptr;
}

// VA: 0x004C4090
int32_t CSockDatagram::BindProactor(CServiceObjectSock* proactor, int32_t param) {
    if (!proactor) {
        return 0;
    }
    if (!m_sendQueue) {
        m_sendQueue = proactor->GetOutboundQueue();
    }
    if (!proactor->AttachSocket(m_socket, reinterpret_cast<ULONG_PTR>(this), this, param)) {
        return 0;
    }
    return PostRecvFrom() == 0 ? 1 : 0;
}

// VA: 0x004C3810
int32_t CSockDatagram::UnwrapDatagramMsg(uint16_t& outDataSize) {
    if (!m_partialRecvMsg) {
        return 0x8009;
    }
    const uint16_t raw = m_partialRecvMsg->Header()->size;
    outDataSize        = raw & 0x7FFFu;
    if ((raw & 0x8000u) != 0) {
        return 0x8011;
    }
    return 0;
}

int32_t CSockDatagram::WrapDatagramMsg(CMsg*& msg) {
    if (!msg) {
        return 0x8009;
    }
    InterlockedIncrement(&msg->m_refCount);
    msg->opType         = IoOpType::Send;
    msg->opSubtype      = 0;
    msg->isStreamBuffer = 0;
    return 0;
}

// VA: 0x004C39F0
int32_t CSockDatagram::SendTo(const sockaddr* to, CMsg* msg) {
    if (!to || !msg) {
        return 0x8009;
    }
    CAutoLock     guard(m_cs);
    const int32_t rc = WrapDatagramMsg(msg);
    if (rc != 0) {
        return rc;
    }
    std::memcpy(&msg->m_datagramPeerAddr, to, sizeof(sockaddr_in));
    msg->wsaBuf.buf = reinterpret_cast<CHAR*>(msg->Data());
    msg->wsaBuf.len = msg->WritePos();

    DWORD sent = 0;
    if (WSASendTo(m_socket, &msg->wsaBuf, msg->wsaBufCount, &sent, 0, to, sizeof(sockaddr_in), &msg->overlapped, nullptr) ==
        SOCKET_ERROR) {
        const int err = WSAGetLastError();
        if (err != WSA_IO_PENDING) {
            if (CNetEngine::Global()) {
                CNetEngine::Global()->FreeMsg(msg);
            }
            if (err == WSAEWOULDBLOCK || err == ERROR_NOT_ENOUGH_MEMORY || err == WSAENOBUFS) {
                return 0x8005;
            }
            return 0x8002;
        }
    }
    InterlockedIncrement(&m_outstandingSends);
    return 0;
}

// VA: 0x004C3E90
int32_t CSockDatagram::PostRecvFrom() {
    if (m_recvBuf.writePos == m_recvBuf.readPos) {
        m_recvBuf.writePos = 0;
    } else {
        const uint32_t remain = m_recvBuf.writePos - m_recvBuf.readPos;
        std::memmove(m_recvBuf.storage, m_recvBuf.storage + m_recvBuf.readPos, remain);
        m_recvBuf.writePos = remain;
    }
    m_recvBuf.readPos = 0;
    m_recvBuf.PrepareWSABuf();
    m_fromAddrLen = sizeof(sockaddr_in);

    DWORD flags = 0;
    DWORD recvd = 0;
    if (WSARecvFrom(
            m_socket,
            &m_recvBuf.wsaBuf,
            m_recvBuf.wsaBufCount,
            &recvd,
            &flags,
            reinterpret_cast<sockaddr*>(&m_fromAddr),
            &m_fromAddrLen,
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

// VA: 0x004C3E50
int32_t CSockDatagram::DispatchReceivedMsg(CMsg* msg) {
    CNetEngine* engine = CNetEngine::Global();
    if (!engine) {
        return 0x8013;
    }
    IQue<CMsg*>* recvQue = engine->GetDefaultRecvQue();
    if (!recvQue) {
        msg->FlushReadToWrite();
        engine->FreeMsg(msg);
        return 0x8013;
    }
    recvQue->Post(msg);
    return 0;
}

// VA: 0x004C3BC0
int32_t CSockDatagram::OnRecvFromCompleted(uint32_t bytesTransferred, IoOverlappedHeader* /*overlapped*/) {
    CNetEngine* engine = CNetEngine::Global();
    if (!engine || !m_recvBuf.storage) {
        return 0x8007;
    }
    if (bytesTransferred > 0) {
        m_recvBuf.writePos += bytesTransferred;
    }

    while (true) {
        if (!m_partialRecvMsg) {
            if (m_recvBuf.writePos - m_recvBuf.readPos < CMsg::kHeaderSize) {
                return PostRecvFrom();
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
            const size_t need = static_cast<size_t>(m_partialRecvMsg->GetDataSize()) + CMsg::kHeaderSize;
            if (need > CMsg::kInlineCapacity) {
                if (need > 0x7FFFu || !m_partialRecvMsg->EnsureCapacity(need)) {
                    m_partialRecvMsg->FlushReadToWrite();
                    engine->FreeMsg(m_partialRecvMsg);
                    m_partialRecvMsg  = nullptr;
                    m_recvBytesCopied = 0;
                    return 0x800D;
                }
            }
        }

        const uint16_t raw = m_partialRecvMsg->Header()->size;
        const size_t   wireLen = static_cast<size_t>(raw & 0x7FFFu) + CMsg::kHeaderSize;
        const size_t   needMore = (wireLen > m_recvBytesCopied) ? (wireLen - m_recvBytesCopied) : 0;
        const uint32_t avail    = m_recvBuf.writePos - m_recvBuf.readPos;
        const size_t   copy     = (needMore < avail) ? needMore : avail;
        if (copy > 0) {
            std::memcpy(
                m_partialRecvMsg->Data() + m_recvBytesCopied,
                m_recvBuf.storage + m_recvBuf.readPos,
                copy);
            m_recvBuf.readPos += static_cast<uint32_t>(copy);
            m_recvBytesCopied += static_cast<uint32_t>(copy);
        }
        if (copy != needMore) {
            return PostRecvFrom();
        }

        uint16_t      plainLen = 0;
        const int32_t rc       = UnwrapDatagramMsg(plainLen);
        if (rc != 0 || static_cast<int32_t>(plainLen + CMsg::kHeaderSize) > m_partialRecvMsg->Capacity()) {
            m_partialRecvMsg->FlushReadToWrite();
            engine->FreeMsg(m_partialRecvMsg);
            m_partialRecvMsg  = nullptr;
            m_recvBytesCopied = 0;
            return (rc != 0) ? rc : 0x800D;
        }
        m_partialRecvMsg->SetReadPos(static_cast<uint16_t>(CMsg::kHeaderSize));
        m_partialRecvMsg->SetWritePos(static_cast<uint16_t>(plainLen + CMsg::kHeaderSize));
        m_partialRecvMsg->m_datagramPeerAddr = m_fromAddr;

        const int32_t dispRc = DispatchReceivedMsg(m_partialRecvMsg);
        m_partialRecvMsg     = nullptr;
        m_recvBytesCopied    = 0;
        if (dispRc != 0) {
            return dispRc;
        }
    }
}

int32_t CSockDatagram::OnSendCompleted(uint32_t /*bytesTransferred*/, IoOverlappedHeader* overlapped) {
    CNetEngine* engine = CNetEngine::Global();
    if (overlapped && overlapped->isStreamBuffer == 0 && engine) {
        engine->FreeMsg(static_cast<CMsg*>(overlapped));
    }
    return 0;
}

// VA: 0x004C3F50
int32_t CSockDatagram::OnIOComplete(uint32_t bytesTransferred, IoOverlappedHeader* overlapped) {
    CAutoLock guard(m_cs);
    if (m_socket == INVALID_SOCKET) {
        return 0x8008;
    }
    if (!overlapped) {
        return 0x8003;
    }
    if (overlapped->opType == IoOpType::Send) {
        const LONG prev = InterlockedExchange(&m_outstandingSends, m_outstandingSends);
        if (prev == 0) {
            return 18;
        }
        InterlockedDecrement(&m_outstandingSends);
        return OnSendCompleted(bytesTransferred, overlapped);
    }
    return OnRecvFromCompleted(bytesTransferred, overlapped);
}
