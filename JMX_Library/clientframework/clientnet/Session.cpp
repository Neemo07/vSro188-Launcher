// Native File: JMX_Library/NetEngine/Session.cpp
// RTTI Class: CSession (0x00E1A494)
// VAs: 0x004AD010..0x004AEBE0

#include "Session.h"
#include "FileSystem.h"
#include "NetEngine.h"
#include "Que.h"
#include "SockStream.h"

#include <cstdlib>
#include <cstdio>
#include <cstring>

// VA: 0x004AD110 / 0x004AEBE0
CSession::~CSession() {
    Close(0);
    m_link.Unlink();
}

// VA: 0x004AD010 / 0x004AD230
void CSession::ResetState() noexcept {
    m_rawMode          = false;
    m_sessionId        = 0;
    m_eventMask        = 0;
    m_fileProgress     = 0;
    m_activeFile       = nullptr;
    m_stream           = nullptr;
    m_timeoutMs        = 0;
    m_lastActivityTick = 0;
}

// VA: 0x004AD250
void CSession::PostSystemNotice(uint16_t sysMsgId, uint32_t sessionId, uint32_t code) {
    CNetEngine* engine = CNetEngine::Global();
    if (!engine) {
        return;
    }
    IQue<CMsg*>* recvQue = engine->GetRecvQue(m_eventMask);
    if (std::getenv("SRO_LIVE_TRACE")) {
        std::printf("[NetTrace] PostSystemNotice msg=0x%04X sid=%u code=%u mask=%u recvQue=%p\n",
                    sysMsgId, sessionId, code, m_eventMask, static_cast<void*>(recvQue));
        std::fflush(stdout);
    }
    if (!recvQue) {
        return;
    }
    CMsg* msg = engine->AllocMsg(0);
    if (!msg) {
        return;
    }
    msg->SetMsgID(sysMsgId);
    msg->SetSessionID(sessionId);
    msg->WriteUInt32(sessionId);
    msg->WriteUInt32(code);
    msg->SetReadPos(static_cast<uint16_t>(CMsg::kHeaderSize));
    recvQue->Post(msg);
}

// VA: 0x004AD2E0
bool CSession::Open(CSockStream* stream, uint32_t sessionId, int32_t timeoutMs) {
    CAutoLock guard(m_cs);
    m_stream    = stream;
    m_sessionId = sessionId;
    if (stream) {
        stream->BindSession(this);
    }
    m_timeoutMs        = static_cast<uint32_t>(timeoutMs);
    m_lastActivityTick = GetTickCount();

    CNetEngine* engine = CNetEngine::Global();
    if (!engine) {
        return false;
    }
    m_eventMask = engine->GetDefaultRecvQueID();
    ResetState();
    m_stream           = stream;
    m_sessionId        = sessionId;
    m_eventMask        = engine->GetDefaultRecvQueID();
    m_timeoutMs        = static_cast<uint32_t>(timeoutMs);
    m_lastActivityTick = GetTickCount();

    PostSystemNotice(0x1001u, m_sessionId, stream ? static_cast<uint32_t>(stream->GetDirection()) : 0u);
    if (!stream) {
        return false;
    }
    if (CServiceObjectSock* proactor = engine->GetStreamProactor(stream->GetDirection())) {
        return stream->BindProactor(proactor, 0) != 0;
    }
    return stream->StartReceiving();
}

// VA: 0x004AD190
void CSession::Close(uint32_t reasonCode) {
    CNetEngine* engine = CNetEngine::Global();
    if (engine && engine->IsShuttingDown()) {
        return;
    }
    if (m_eventMask != 0) {
        const uint32_t code = m_stream ? static_cast<uint32_t>(m_stream->GetCloseReason()) : reasonCode;
        PostSystemNotice(0x1002u, m_sessionId, code);
    }
    if (m_sessionId != 0 && engine && m_stream && m_stream->GetDirection() == 1) {
        engine->ClearPendingConnectBySession(m_sessionId);
    }
    if (m_stream) {
        CSockStream* s = m_stream;
        m_stream       = nullptr;
        engine ? engine->ReleaseStreamSocket(s) : (void)s->Close();
    }
    CloseFile(false);
    ResetState();
}

// VA: 0x004AD580
bool CSession::SetSecurity(uint8_t flags, uint32_t crcSeed, uint8_t crcTableIdx) {
    CAutoLock guard(m_cs);
    if (!m_stream) {
        return false;
    }
    return m_stream->SendSecurityPacket(flags, crcSeed, crcTableIdx);
}

// VA: 0x004AD660
bool CSession::OpenFile(uint32_t kind, std::string& path, size_t size, int32_t seekPos) {
    CAutoLock guard(m_cs);
    if (m_activeFile || !m_stream || size == 0 || kind > 2) {
        return false;
    }
    auto* fs = CFileSystem::GetSingleton();
    if (!fs) {
        return false;
    }
    uint32_t fid = 0;
    int32_t  rc  = fs->OpenFile(static_cast<int32_t>(kind), path, size, m_sessionId, &fid);
    if (rc != 0) {
        return false;
    }
    IFile* f = fs->GetFile(fid);
    if (!f) {
        return false;
    }
    m_activeFile   = f;
    m_fileProgress = 0;
    if (seekPos > 0) {
        if (static_cast<size_t>(seekPos) >= f->GetFileSize()) {
            CloseFile(false);
            return false;
        }
        f->Seek(m_sessionId, static_cast<size_t>(seekPos));
        m_fileProgress = static_cast<size_t>(seekPos);
    }
    // The opened file is a download sink: the server streams the bytes back as
    // 0x1001 chunks that OnSessionMessage writes into it. Do not enter the
    // send-file loop, which would push the (empty) sink to the peer.
    return true;
}

// VA: 0x004ADC80 / 0x004ADC20
void CSession::CloseFile(bool notifySendComplete) {
    CAutoLock guard(m_cs);
    if (m_activeFile) {
        auto* fs = CFileSystem::GetSingleton();
        if (fs) {
            fs->CloseFile(m_activeFile->GetFileID(), m_sessionId);
        }
        m_activeFile   = nullptr;
        m_fileProgress = 0;
    }
    if (notifySendComplete && m_stream) {
        m_stream->ClearSendingFile();
    }
}

// VA: 0x004ADB80
bool CSession::AdvanceFileProgress(size_t deltaBytes) noexcept {
    if (!m_activeFile) {
        return true;
    }
    m_fileProgress += deltaBytes;
    return m_fileProgress >= m_activeFile->GetFileSize();
}

// VA: 0x004ADCB0
int32_t CSession::SendMsg(CMsg* msg) {
    if (!m_stream || m_stream->GetSocket() == INVALID_SOCKET) {
        return 0x8008; // NERR_INVALID_SOCKET
    }
    return m_stream->SendMsg(msg);
}

// VA: 0x004AD490
bool CSession::CheckTimeout(uint32_t maxIdleMs) {
    CAutoLock guard(m_cs);
    if (!m_stream || m_stream->GetSocket() == INVALID_SOCKET || m_stream->GetState() == 6) {
        return false;
    }
    if (maxIdleMs == INFINITE) {
        return true;
    }
    return m_stream->GetIdleTimeMs() <= maxIdleMs;
}

CSessionMgr::~CSessionMgr() {
    ShutdownAll();
}

// VA: 0x0049FA40
bool CSessionMgr::Initialize(uint32_t maxSessions) {
    CAutoLock guard(m_cs);
    m_maxSessions = maxSessions;
    m_slots.assign(maxSessions + 1, nullptr);
    m_freePool.clear();
    m_allocatedPool.clear();
    m_activeCount = 0;
    return true;
}

// VA: 0x0049F9E0
void CSessionMgr::ShutdownAll() {
    CAutoLock guard(m_cs);
    for (CSession*& s : m_slots) {
        if (s) {
            s->Close(4);
            s->m_link.Unlink();
            s = nullptr;
        }
    }
    m_slots.clear();
    m_freePool.clear();
    for (CSession* s : m_allocatedPool) {
        delete s;
    }
    m_allocatedPool.clear();
    m_activeCount = 0;
}

// VA: 0x004AE040 / 0x004AE6D0
uint32_t CSessionMgr::CreateNewSession(CSockStream* stream, int32_t timeoutMs) {
    if (!stream) {
        return 0;
    }
    CAutoLock guard(m_cs);
    CSession* session = nullptr;
    if (!m_freePool.empty()) {
        session = m_freePool.front();
        m_freePool.pop_front();
    } else {
        session = new CSession();
        m_allocatedPool.push_back(session);
    }
    const uint32_t sid = m_idPool.AcquireID();
    if (sid == 0) {
        m_freePool.push_back(session);
        return 0;
    }
    if (sid >= m_slots.size()) {
        m_slots.resize(sid + 16, nullptr);
    }
    m_slots[sid] = session;
    if (!session->Open(stream, sid, timeoutMs)) {
        m_slots[sid] = nullptr;
        m_idPool.ReleaseID(sid);
        m_freePool.push_back(session);
        return 0;
    }
    ++m_activeCount;
    return sid;
}

// VA: 0x004AE1C0
bool CSessionMgr::DestroySession(uint32_t sessionId, uint32_t closeReason) {
    if (sessionId == 0) {
        return true;
    }
    CAutoLock guard(m_cs);
    if (sessionId >= m_slots.size() || !m_slots[sessionId]) {
        return true;
    }
    CSession*    session = m_slots[sessionId];
    CSockStream* stream  = session->GetStream();
    if (stream && stream->GetDirection() == 0 && closeReason != 6) {
        const uint8_t req = stream->RequestGracefulClose(closeReason);
        if (req == 1 || req == 2) {
            return true;
        }
    }
    session->m_link.Unlink();
    m_slots[sessionId] = nullptr;
    m_idPool.ReleaseID(sessionId);
    session->Close(closeReason);
    m_freePool.push_back(session);
    if (m_activeCount > 0) {
        --m_activeCount;
    }
    return true;
}

// VA: 0x0049FB10
CSession* CSessionMgr::FindSession(uint32_t sessionId) {
    CAutoLock guard(m_cs);
    if (sessionId == 0 || sessionId >= m_slots.size()) {
        return nullptr;
    }
    return m_slots[sessionId];
}

// VA: 0x004AE4D0
void CSessionMgr::DisconnectIdleSessions() {
    CAutoLock guard(m_cs);
    for (size_t sid = 1; sid < m_slots.size(); ++sid) {
        CSession* s = m_slots[sid];
        if (s && !s->CheckTimeout(30000)) {
            DestroySession(static_cast<uint32_t>(sid), 2);
        }
    }
}

// VA: 0x004ADED0
void CSessionMgr::QueryStats(uint32_t& usedCount, uint32_t& poolTotal, float& ratio) {
    CAutoLock guard(m_cs);
    usedCount = m_activeCount;
    poolTotal = static_cast<uint32_t>(m_allocatedPool.size());
    ratio     = (poolTotal > 0) ? (static_cast<float>(usedCount) / static_cast<float>(poolTotal)) : 0.0f;
}
