#pragma once

// Native Module: JMX_Library/NetEngine (Msg & Overlapped I/O transport header)
// Binary Evidence:
//   CMsg ctor/dtor/realloc: VAs 0x0049EF20, 0x0049EFA0, 0x0049EFD0, 0x004AF6C0
//   CMsg write/read:        VAs 0x004ACE70, 0x004AF830, 0x004B3B10..0x004B3FD0, 0x004CC920, 0x004D2820, 0x004D36A0
//   IoOverlappedBuffer:     VAs 0x004AF960, 0x004C4690, 0x004C46F0, 0x004C4720
//   Crc256 + PRNG:          VAs 0x004BF900, 0x004BF9B0, 0x004BF9E0, 0x004AFB80

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>

#pragma pack(push, 1)
struct WireMsgHeader {
    uint16_t size{0};     // +0: bits 0..14 = payload length, bit 15 (0x8000) = encrypted flag
    uint16_t opcode{0};   // +2: message ID
    uint8_t  sequence{0}; // +4: rolling handshake security sequence byte
    uint8_t  crc{0};      // +5: CRC digest byte
};
#pragma pack(pop)
static_assert(std::is_trivially_copyable_v<WireMsgHeader>);
static_assert(std::is_standard_layout_v<WireMsgHeader>);
static_assert(sizeof(WireMsgHeader) == 6, "WireMsgHeader must be exactly 6 bytes on the wire");
static_assert(offsetof(WireMsgHeader, opcode) == 2);
static_assert(offsetof(WireMsgHeader, sequence) == 4);
static_assert(offsetof(WireMsgHeader, crc) == 5);

enum class IoOpType : uint32_t {
    RecvInit   = 0,
    RecvCont   = 1,
    Send       = 2,
    Disconnect = 3,
};

// Win64-safe OVERLAPPED prefix shared at offset 0 of both IoOverlappedBuffer and CMsg
// Replaces raw x86 OVERLAPPED[1].Internal / OVERLAPPED[1].Offset casts.
struct IoOverlappedHeader {
    OVERLAPPED overlapped{};                 // Must remain at offset 0
    IoOpType   opType{IoOpType::RecvCont};   // Original x86 offset +20
    uint32_t   opSubtype{0};                 // Original x86 offset +24 (1 = file-transfer chunk)
    uint32_t   isStreamBuffer{1};            // Original x86 offset +28 (0 = pooled CMsg, 1 = streaming IoOverlappedBuffer)
    uint32_t   wsaBufCount{1};               // Original x86 offset +32
    WSABUF     wsaBuf{};                     // Native x64 pointer-safe WSABUF (len + CHAR* buf)
    void*      ownerSocket{nullptr};         // CBaseSocket* owning this operation
};
static_assert(std::is_standard_layout_v<IoOverlappedHeader>);
static_assert(offsetof(IoOverlappedHeader, overlapped) == 0, "OVERLAPPED must stay at offset 0");

// VA: 0x004AF960, 0x004C4690, 0x004C46F0, 0x004C4720
struct IoOverlappedBuffer : public IoOverlappedHeader {
    static constexpr uint32_t kStorageCapacity = 0x2000; // 8192 bytes

    IoOverlappedBuffer() noexcept = default;
    ~IoOverlappedBuffer() noexcept;

    IoOverlappedBuffer(const IoOverlappedBuffer&)            = delete;
    IoOverlappedBuffer& operator=(const IoOverlappedBuffer&) = delete;

    // VA: 0x004C4690
    void Init(IoOpType type, bool createEvent = false) noexcept;

    // VA: 0x004C46F0
    bool AllocateStorage() noexcept;

    // VA: 0x004C4720
    void Reset() noexcept;

    // VA: 0x004AF960
    void PrepareWSABuf() noexcept;

    uint8_t*    storage{nullptr};   // 8192-byte transfer buffer
    uint32_t    writePos{0};
    uint32_t    readPos{0};
    sockaddr_in peerAddr{};         // Used by CSockDatagram WSASendTo / WSARecvFrom
    int32_t     peerAddrLen{sizeof(sockaddr_in)};
};
static_assert(!std::is_polymorphic_v<IoOverlappedBuffer>, "IoOverlappedBuffer must have no vptr before OVERLAPPED");

// VA: 0x004BF9B0, 0x004BF9E0
struct SCrcContext {
    uint32_t tableIndex{0};
    uint32_t accumulator{0xFFFFFFFFu};

    void Reset() noexcept {
        tableIndex  = 0;
        accumulator = 0xFFFFFFFFu;
    }
};

// VA: 0x004BF900
void InitCrcTables() noexcept;

// VA: 0x004BF9E0
uint8_t ComputeCrcByte(const uint8_t* data, SCrcContext& ctx, size_t len) noexcept;

// VA: 0x004AFB80
uint8_t AdvanceNetPrng(uint32_t& state) noexcept;

// VA: 0x0049EF20, 0x0049EFA0, 0x0049EFD0, 0x004AF6C0
class CMsg : public IoOverlappedHeader {
public:
    static constexpr size_t kInlineCapacity = 4096;
    static constexpr size_t kHeaderSize     = sizeof(WireMsgHeader);

    // VA: 0x0049EF20
    CMsg() noexcept;

    // VA: 0x0049EFA0
    ~CMsg() noexcept;

    CMsg(const CMsg&)            = delete;
    CMsg& operator=(const CMsg&) = delete;

    // VA: 0x0049EF20 / pool re-acquire reset
    void ResetForReuse(bool encrypted = false) noexcept;

    // VA: 0x0049EFD0 / 0x004AF6C0
    bool EnsureCapacity(size_t requiredBytes) noexcept;

    // Header accessors
    [[nodiscard]] WireMsgHeader*       Header() noexcept { return reinterpret_cast<WireMsgHeader*>(m_pData); }
    [[nodiscard]] const WireMsgHeader* Header() const noexcept { return reinterpret_cast<const WireMsgHeader*>(m_pData); }

    [[nodiscard]] uint16_t GetMsgID() const noexcept { return Header()->opcode; }
    void                   SetMsgID(uint16_t opcode) noexcept { Header()->opcode = opcode; }

    [[nodiscard]] uint16_t GetDataSize() const noexcept { return Header()->size & 0x7FFFu; }
    [[nodiscard]] bool     IsEncrypted() const noexcept { return (Header()->size & 0x8000u) != 0; }
    void                   SetEncryptedFlag(bool enc) noexcept;

    [[nodiscard]] uint8_t* Data() noexcept { return m_pData; }
    [[nodiscard]] const uint8_t* Data() const noexcept { return m_pData; }

    [[nodiscard]] uint16_t ReadPos() const noexcept { return m_readPos; }
    [[nodiscard]] uint16_t WritePos() const noexcept { return m_writePos; }
    [[nodiscard]] int32_t  Capacity() const noexcept { return m_capacity; }
    [[nodiscard]] uint16_t RemainingRead() const noexcept {
        return (m_writePos >= m_readPos) ? static_cast<uint16_t>(m_writePos - m_readPos) : 0;
    }

    void SetReadPos(uint16_t pos) noexcept { m_readPos = pos; }
    void SetWritePos(uint16_t pos) noexcept { m_writePos = pos; }
    void FlushReadToWrite() noexcept { m_readPos = m_writePos; }

    void SetReadMode(int32_t mode) noexcept { m_readMode = mode; }
    [[nodiscard]] int32_t ReadMode() const noexcept { return m_readMode; }

    void                   SetSessionID(uint32_t sid) noexcept { m_sessionId = sid; }
    [[nodiscard]] uint32_t GetSessionID() const noexcept { return m_sessionId; }

    // Write / Read primitives matching VAs 0x004ACE70, 0x004AF830, 0x004B3B10..0x004D36A0
    // VA: 0x004ACE70
    uint16_t WriteBytes(const void* src, size_t len);
    // VA: 0x004AF830
    void ReadBytes(void* dst, size_t len);

    // VA: 0x004B3B10 / 0x004B3B40
    CMsg& WriteUInt8(uint8_t val);
    CMsg& ReadUInt8(uint8_t& val);

    // VA: 0x004D2820
    CMsg& WriteUInt16(uint16_t val);
    CMsg& ReadUInt16(uint16_t& val);

    // VA: 0x004B3BA0
    CMsg& WriteUInt32(uint32_t val);
    CMsg& ReadUInt32(uint32_t& val);

    // VA: 0x004B3C00
    CMsg& WriteUInt64(uint64_t val);
    CMsg& ReadUInt64(uint64_t& val);

    // VA: 0x004B3C90
    CMsg& ReadBytes12(void* dst12);
    // VA: 0x004B3C60
    CMsg& ReadBytes20(void* dst20);

    // VA: 0x004CC920 / 0x004D36A0
    CMsg& WriteAnsiString(const char* str);
    CMsg& WriteAnsiString(const std::string& str);
    CMsg& ReadAnsiString(std::string& out);

    // Pool reference & state counters (VA: 0x004A0930, 0x004A0A00, 0x004A2A20)
    volatile LONG m_refCount{0};
    volatile LONG m_inPoolUse{0};
    sockaddr_in   m_datagramPeerAddr{};

private:
    void BindBufferPointers(uint8_t* buf, int32_t capacity) noexcept;

    uint8_t  m_inlineBuf[kInlineCapacity]{};
    uint8_t* m_pData{nullptr};
    uint8_t* m_pLargeBuf{nullptr};
    uint16_t m_readPos{static_cast<uint16_t>(kHeaderSize)};
    uint16_t m_writePos{static_cast<uint16_t>(kHeaderSize)};
    int32_t  m_readMode{1};
    int32_t  m_capacity{static_cast<int32_t>(kInlineCapacity)};
    uint32_t m_sessionId{0};
};
static_assert(!std::is_polymorphic_v<CMsg>, "CMsg must have no vptr before OVERLAPPED");
