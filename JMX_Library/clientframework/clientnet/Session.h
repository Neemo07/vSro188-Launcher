#pragma once

// Native File: JMX_Library/NetEngine/Session.cpp (header companion)
// RTTI Classes:
//   CSession            (VTable VA: 0x00E1A494, 1 method)
//   CClassLink<CSession>(VTable VA: 0x00E1A49C, 1 method)

#include "IDPool.h"
#include "JMX_Library/bslib/ClassLink.h"
#include "Msg.h"
#include "SynchObject.h"

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

class CNetEngine;
class CSockStream;
class IFile;

// VA: 0x004AD060..0x004ADCB0, 0x004AEBE0
class CSession {
public:
    // VA: 0x004AD060
    CSession() noexcept = default;

    // VA: 0x004AD110 / 0x004AEBE0
    virtual ~CSession();

    // VA: 0x004AD010 / 0x004AD230
    void ResetState() noexcept;

    // VA: 0x004AD2E0
    bool Open(CSockStream* stream, uint32_t sessionId, int32_t timeoutMs);

    // VA: 0x004AD190
    void Close(uint32_t reasonCode);

    // VA: 0x004AD580
    bool SetSecurity(uint8_t flags, uint32_t crcSeed = 0, uint8_t crcTableIdx = 0);

    // VA: 0x004AD660
    bool OpenFile(uint32_t kind, std::string& path, size_t size, int32_t seekPos);

    // VA: 0x004ADC80 / 0x004ADC20
    void CloseFile(bool notifySendComplete = false);

    // VA: 0x004ADB80
    bool AdvanceFileProgress(size_t deltaBytes) noexcept;

    // VA: 0x004ADCB0
    int32_t SendMsg(CMsg* msg);

    // VA: 0x004AD490
    bool CheckTimeout(uint32_t maxIdleMs);

    // VA: 0x004AD250
    void PostSystemNotice(uint16_t sysMsgId, uint32_t sessionId, uint32_t code);

    [[nodiscard]] uint32_t     GetSessionID() const noexcept { return m_sessionId; }
    [[nodiscard]] CSockStream* GetStream() const noexcept { return m_stream; }
    [[nodiscard]] IFile*       GetActiveFile() const noexcept { return m_activeFile; }
    // Cumulative bytes accepted by the active sink, seek offset included.
    [[nodiscard]] size_t       GetFileProgress() const noexcept { return m_fileProgress; }
    void                       SetEventMask(uint32_t mask) noexcept { m_eventMask = mask; }
    [[nodiscard]] uint32_t     GetEventMask() const noexcept { return m_eventMask; }
    void                       SetRawMode(bool raw) noexcept { m_rawMode = raw; }
    [[nodiscard]] bool         IsRawMode() const noexcept { return m_rawMode; }

    CClassLink<CSession> m_link;

private:
    bool               m_rawMode{false};     // +20 (1 = raw/bypass security wrap/unwrap)
    uint32_t           m_sessionId{0};       // +24
    uint32_t           m_eventMask{0};       // +28
    size_t             m_fileProgress{0};    // +32
    IFile*             m_activeFile{nullptr}; // +36
    CSockStream*       m_stream{nullptr};    // +40
    CCriticalSectionBS m_cs;                 // +44
    uint32_t           m_timeoutMs{0};
    uint32_t           m_lastActivityTick{0};
};

// VA: 0x0049F8B0..0x0049FB10, 0x004AE040..0x004AE970
class CSessionMgr {
public:
    CSessionMgr() noexcept = default;
    ~CSessionMgr();

    // VA: 0x0049FA40
    bool Initialize(uint32_t maxSessions);

    // VA: 0x0049F9E0
    void ShutdownAll();

    // VA: 0x004AE040
    uint32_t CreateNewSession(CSockStream* stream, int32_t timeoutMs);

    // VA: 0x004AE1C0
    bool DestroySession(uint32_t sessionId, uint32_t closeReason);

    // VA: 0x0049FB10
    CSession* FindSession(uint32_t sessionId);

    // VA: 0x004AE4D0
    void DisconnectIdleSessions();

    // VA: 0x004ADED0
    void QueryStats(uint32_t& usedCount, uint32_t& poolTotal, float& ratio);

    [[nodiscard]] size_t Capacity() const noexcept { return m_slots.size(); }

private:
    CCriticalSectionBS     m_cs;
    uint32_t               m_maxSessions{0};
    CIDPool                m_idPool;
    std::vector<CSession*> m_slots;
    std::deque<CSession*>  m_freePool;
    std::vector<CSession*> m_allocatedPool;
    uint32_t               m_activeCount{0};
};
