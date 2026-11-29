// Native File: JMX_Library/clientframework/clientnet/_clientnet_module.cpp
// Module-span helpers: Msg framing, IoOverlappedBuffer, 256-table CRC32 digest, Net PRNG
// VAs: 0x0049EF20, 0x0049EFA0, 0x0049EFD0, 0x004ACE70, 0x004AF6C0, 0x004AF830, 0x004AF960,
//      0x004AFB80, 0x004B3B10..0x004B3FD0, 0x004BF900, 0x004BF9B0, 0x004BF9E0,
//      0x004C4690, 0x004C46F0, 0x004C4720, 0x004CC920, 0x004D2820, 0x004D36A0

#include "Msg.h"

#include <array>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace {

// Exact 256 CRC32 polynomials from sro_client.exe .rdata VA: 0x00EE44A0..0x00EE48A0
constexpr std::array<uint32_t, 256> kCrcPolynomials = {
    0x968BD6B1u, 0x77073096u, 0xEE0E612Cu, 0x990951BAu, 0x076DC419u, 0x706AF48Fu, 0xE963A535u, 0x9E6495A3u,
    0x0EDB8832u, 0x79DCB8A4u, 0xE0D5E91Eu, 0x97D2D988u, 0x09B64C2Bu, 0x7EB17CBDu, 0xE7B82D07u, 0x90BF1D91u,
    0x1DB71064u, 0x6AB020F2u, 0xF3B17148u, 0x8CBE41DEu, 0x1ADAD47Du, 0x6DDDE4EBu, 0xF4D4B551u, 0x83D385C7u,
    0x136C9856u, 0x646BA8C0u, 0xFD62F97Au, 0x8A65C9ECu, 0x14015C4Fu, 0x63066CD9u, 0xFA0F3D63u, 0x8D080DF5u,
    0x3B6E20C8u, 0x4C69105Eu, 0xD56041E4u, 0xA2677172u, 0x3C03E4D1u, 0x4B04D447u, 0xD20D85FDu, 0xA50AB56Bu,
    0x35B5A8FAu, 0x42B2986Cu, 0xDBBBC9D6u, 0xACBCF940u, 0x32D86CE3u, 0x45DF5C75u, 0xDCD60DCFu, 0xABD13D59u,
    0x26D930ACu, 0x51DE003Au, 0xC8D75180u, 0xBFD06116u, 0x21B4F4B5u, 0x56B3C423u, 0xCFBA9599u, 0xB8B7A50Fu,
    0x2802B89Eu, 0x5F058808u, 0xC6ECD9B2u, 0xB10BE924u, 0x2F6F7C87u, 0x58684C11u, 0xC1611DABu, 0xB6662D3Du,
    0x76DC4190u, 0x01DB7106u, 0x98D220BCu, 0xEFD5102Au, 0x71B18589u, 0x06B6B51Fu, 0x9FBFE4A5u, 0xE8B8D433u,
    0x7807C9A2u, 0x0FA0F934u, 0x9609A88Eu, 0xE10E9818u, 0x7F6A0DBBu, 0x086D3D2Du, 0x91646C97u, 0xE6635C01u,
    0x6B6B51F4u, 0x1C6C6162u, 0x856530D8u, 0xF262004Eu, 0x6C0695EDu, 0x1B01A57Bu, 0x8208F4C1u, 0xF50FC457u,
    0x63B0D9C6u, 0x12B7E950u, 0x8BBEB8EAu, 0xFCB9887Cu, 0x62DD1DDFu, 0x15DA2D49u, 0x8CD37CF3u, 0xFBD44C65u,
    0x4DB26158u, 0x3AB551CEu, 0xA3BC0074u, 0xD4BB30E2u, 0x4ADFA541u, 0x3DD895D7u, 0xA4D1C46Du, 0xD3D6F4FBu,
    0x4369E96Au, 0x346ED9FCu, 0xAD678846u, 0xDA60B8D0u, 0x44042D73u, 0x33031DE5u, 0xAA0A4C5Fu, 0xDD0D7CC9u,
    0x5005713Cu, 0x270241AAu, 0xBE0B1010u, 0xC90C2086u, 0x5768B525u, 0x206F85B3u, 0xB966D409u, 0xCE61E49Fu,
    0x5EDEF90Eu, 0x29D9C908u, 0xB0D09822u, 0xC757A8B4u, 0x59B33D17u, 0x3EB40D81u, 0xB7BD5C3Bu, 0xC0BA6CADu,
    0xEDB88320u, 0x9ABFB3B6u, 0x03B6E20Cu, 0x74B1D29Au, 0xEAD54739u, 0x9DD277AFu, 0x04DB2615u, 0x73DC1683u,
    0xE3630B12u, 0x94643B84u, 0x0D6D6A3Eu, 0x7A6A5AA8u, 0xE40ECF0Bu, 0x9309FF9Du, 0x0A00AE27u, 0x7D079EB1u,
    0xF00F9344u, 0x8708A2D2u, 0x1E01F268u, 0x6906C2FEu, 0xF762575Du, 0x806567CBu, 0x196C3671u, 0x6E6B06E7u,
    0xFED41B76u, 0x89D32BE0u, 0x10DA7A5Au, 0x67DD4ACCu, 0xF9B9DF6Fu, 0x8EBEEFF9u, 0x17B7BE43u, 0x60B08ED5u,
    0xD6D6A3E8u, 0xA1D1937Eu, 0x38D8C2C4u, 0x4FDFF252u, 0xD1BB67F1u, 0xA6BC5767u, 0x3FB506DDu, 0x48B2364Bu,
    0xD80D2BDAu, 0xAF0A1B4Cu, 0x36034AF6u, 0x41047A60u, 0xDF60EFC3u, 0xA867DF55u, 0x316E8EEFu, 0x46690E79u,
    0xCB51B38Cu, 0xBC63831Au, 0x256FD2A0u, 0x5268E236u, 0xCC0C7795u, 0xBB0B4703u, 0x220214B9u, 0x5505262Fu,
    0xC5B63BBEu, 0xB2BD0B28u, 0x2BB45A92u, 0x5CB36A04u, 0xC2D7FFA7u, 0xB5D0CF31u, 0x2CD99E8Bu, 0x5BDEAE1Du,
    0x9B6472B0u, 0xECE3F226u, 0x756AA39Cu, 0x026D930Au, 0x9C0906A9u, 0xEB0E363Fu, 0x72076885u, 0x05000713u,
    0x95BF4882u, 0xE2B87A14u, 0x7BB12BAEu, 0x0CB61B38u, 0x92D28E9Bu, 0xE5D5BE0Du, 0x7CDCEFB7u, 0x0BDBDF21u,
    0x86D3D294u, 0xF1D4E242u, 0x68DDB3F8u, 0x1FDA836Eu, 0x81BE16CDu, 0xF6B9265Bu, 0x6FB077E1u, 0x18B74777u,
    0x88085AE0u, 0xF10F6A70u, 0x66063BCAu, 0x11010B5Cu, 0x8F659EFFu, 0xF862AE69u, 0x616BFFD3u, 0x166CCF45u,
    0xA00AE278u, 0xD70DD2EEu, 0x4E048354u, 0x3903B3C2u, 0xA7672661u, 0xD06016F7u, 0x4969474Du, 0x3E6E77DBu,
    0xAED16A4Au, 0xD9D65ADCu, 0x40DF0B66u, 0x37D83BF0u, 0xA9BCAE53u, 0xDEBB9EC5u, 0x47B2CF7Fu, 0x30B5FFE9u,
    0xBDBDF91Cu, 0xCABACD8Au, 0x53B39E30u, 0x24BCA3A6u, 0xBAD03B05u, 0xCDD706A3u, 0x54DE57E9u, 0x23D967BFu,
    0xB366722Eu, 0xC4614AB8u, 0x5D381B02u, 0x2B6F2B94u, 0xB4CBBE37u, 0xC3CC8EA1u, 0x5A0DDF1Bu, 0x2D02ED8Du,
};

std::array<uint32_t, 256 * 256> g_crcTables{}; // VA: 0x0111B0B0
std::once_flag                  g_crcOnce{};   // VA: 0x0111B0AC

} // namespace

// VA: 0x004BF900
void InitCrcTables() noexcept {
    std::call_once(g_crcOnce, []() {
        for (size_t polyIdx = 0; polyIdx < 256; ++polyIdx) {
            const uint32_t poly = kCrcPolynomials[polyIdx];
            uint32_t*      row  = &g_crcTables[polyIdx * 256];
            for (uint32_t i = 0; i < 256; ++i) {
                uint32_t c = i;
                for (int bit = 0; bit < 8; ++bit) {
                    c = ((c & 1u) != 0) ? ((c >> 1) ^ poly) : (c >> 1);
                }
                row[i] = c;
            }
        }
    });
}

// VA: 0x004BF9E0
uint8_t ComputeCrcByte(const uint8_t* data, SCrcContext& ctx, size_t len) noexcept {
    if (!data) {
        return 0;
    }
    InitCrcTables();
    ctx.accumulator = 0xFFFFFFFFu;
    const size_t base = (ctx.tableIndex & 0xFFu) * 256u;
    for (size_t i = 0; i < len; ++i) {
        const uint8_t idx = static_cast<uint8_t>((ctx.accumulator ^ data[i]) & 0xFFu);
        ctx.accumulator   = g_crcTables[base + idx] ^ (ctx.accumulator >> 8);
    }
    const uint16_t lo = static_cast<uint16_t>(ctx.accumulator & 0xFFFFu);
    const uint16_t hi = static_cast<uint16_t>((ctx.accumulator >> 16) & 0xFFFFu);
    return static_cast<uint8_t>((lo + hi + (hi >> 8) + (lo >> 8)) & 0xFFu);
}

// VA: 0x004AFB80
uint8_t AdvanceNetPrng(uint32_t& state) noexcept {
    uint32_t x = state;
    for (int i = 0; i < 32; ++i) {
        const uint32_t feedback =
            (x ^ ((x ^ ((x ^ ((x ^ ((x ^ (x >> 2)) >> 2)) >> 1)) >> 1)) >> 1)) & 1u;
        x = feedback | (((x >> 1) | (x << 31)) & 0xFFFFFFFEu);
    }
    state = x;
    return static_cast<uint8_t>(x & 0xFFu);
}

IoOverlappedBuffer::~IoOverlappedBuffer() noexcept {
    if (overlapped.hEvent) {
        WSACloseEvent(overlapped.hEvent);
        overlapped.hEvent = nullptr;
    }
    if (storage) {
        std::free(storage);
        storage = nullptr;
    }
}

// VA: 0x004C4690
void IoOverlappedBuffer::Init(IoOpType type, bool createEvent) noexcept {
    if (overlapped.hEvent) {
        WSACloseEvent(overlapped.hEvent);
    }
    std::memset(&overlapped, 0, sizeof(overlapped));
    opType         = type;
    opSubtype      = 0;
    isStreamBuffer = 1;
    wsaBufCount    = 1;
    wsaBuf         = {};
    ownerSocket    = nullptr;
    writePos       = 0;
    readPos        = 0;
    if (createEvent) {
        overlapped.hEvent = WSACreateEvent();
    }
}

// VA: 0x004C46F0
bool IoOverlappedBuffer::AllocateStorage() noexcept {
    if (storage) {
        std::free(storage);
        storage = nullptr;
    }
    storage = static_cast<uint8_t*>(std::malloc(kStorageCapacity));
    if (storage) {
        std::memset(storage, 0, kStorageCapacity);
        return true;
    }
    return false;
}

// VA: 0x004C4720
void IoOverlappedBuffer::Reset() noexcept {
    opSubtype = 0;
    if (overlapped.hEvent) {
        WSAResetEvent(overlapped.hEvent);
    }
    writePos = 0;
    readPos  = 0;
}

// VA: 0x004AF960
void IoOverlappedBuffer::PrepareWSABuf() noexcept {
    switch (opType) {
        case IoOpType::RecvInit:
            wsaBuf.buf   = reinterpret_cast<CHAR*>(storage);
            wsaBuf.len   = kStorageCapacity - 1;
            wsaBufCount  = 1;
            break;
        case IoOpType::RecvCont:
            wsaBuf.buf   = reinterpret_cast<CHAR*>(storage + writePos);
            wsaBuf.len   = kStorageCapacity - writePos;
            wsaBufCount  = 1;
            break;
        case IoOpType::Send:
            wsaBuf.buf   = reinterpret_cast<CHAR*>(storage);
            wsaBuf.len   = writePos;
            wsaBufCount  = 1;
            break;
        default:
            break;
    }
}

// VA: 0x0049EF20
CMsg::CMsg() noexcept {
    std::memset(&overlapped, 0, sizeof(overlapped));
    opType         = IoOpType::Send;
    opSubtype      = 0;
    isStreamBuffer = 0; // pooled CMsg
    wsaBufCount    = 1;
    ownerSocket    = nullptr;
    BindBufferPointers(m_inlineBuf, static_cast<int32_t>(kInlineCapacity));
}

// VA: 0x0049EFA0
CMsg::~CMsg() noexcept {
    if (m_pLargeBuf) {
        std::free(m_pLargeBuf);
        m_pLargeBuf = nullptr;
    }
}

void CMsg::BindBufferPointers(uint8_t* buf, int32_t capacity) noexcept {
    m_pData    = buf;
    m_capacity = capacity;
    wsaBuf.buf = reinterpret_cast<CHAR*>(buf);
    wsaBuf.len = 0;
}

void CMsg::ResetForReuse(bool encrypted) noexcept {
    if (m_pLargeBuf) {
        std::free(m_pLargeBuf);
        m_pLargeBuf = nullptr;
    }
    std::memset(&overlapped, 0, sizeof(overlapped));
    opType         = IoOpType::Send;
    opSubtype      = 0;
    isStreamBuffer = 0;
    wsaBufCount    = 1;
    ownerSocket    = nullptr;
    m_readMode     = 1;
    m_sessionId    = 0;
    BindBufferPointers(m_inlineBuf, static_cast<int32_t>(kInlineCapacity));
    std::memset(m_inlineBuf, 0, kHeaderSize);
    m_readPos  = static_cast<uint16_t>(kHeaderSize);
    m_writePos = static_cast<uint16_t>(kHeaderSize);
    if (encrypted) {
        Header()->size |= 0x8000u;
    }
}

// VA: 0x0049EFD0 / 0x004AF6C0
bool CMsg::EnsureCapacity(size_t requiredBytes) noexcept {
    if (requiredBytes <= static_cast<size_t>(m_capacity)) {
        return true;
    }
    if (requiredBytes > 0x7FFFu) {
        return false;
    }
    auto* newBuf = static_cast<uint8_t*>(std::malloc(requiredBytes));
    if (!newBuf) {
        return false;
    }
    if (m_pData) {
        const size_t preserve = (m_writePos <= requiredBytes) ? m_writePos : requiredBytes;
        if (preserve > 0) {
            std::memcpy(newBuf, m_pData, preserve);
        } else {
            std::memcpy(newBuf, m_pData, kHeaderSize);
        }
    }
    if (m_pLargeBuf) {
        std::free(m_pLargeBuf);
    }
    m_pLargeBuf = newBuf;
    BindBufferPointers(newBuf, static_cast<int32_t>(requiredBytes));
    return true;
}

void CMsg::SetEncryptedFlag(bool enc) noexcept {
    if (enc) {
        Header()->size |= 0x8000u;
    } else {
        Header()->size &= ~0x8000u;
    }
}

// VA: 0x004ACE70
uint16_t CMsg::WriteBytes(const void* src, size_t len) {
    const size_t newWrite = static_cast<size_t>(m_writePos) + len;
    if (newWrite > static_cast<size_t>(m_capacity)) {
        throw 0;
    }
    if (len > 0 && src) {
        std::memcpy(m_pData + m_writePos, src, len);
    }
    m_writePos = static_cast<uint16_t>(newWrite);
    const uint16_t payloadLen = static_cast<uint16_t>(m_writePos - kHeaderSize);
    Header()->size            = static_cast<uint16_t>(payloadLen | (Header()->size & 0x8000u));
    return payloadLen;
}

// VA: 0x004AF830
void CMsg::ReadBytes(void* dst, size_t len) {
    if (static_cast<size_t>(m_readPos) + len > static_cast<size_t>(m_writePos)) {
        throw 0;
    }
    if (len > 0 && dst) {
        std::memcpy(dst, m_pData + m_readPos, len);
    }
    m_readPos = static_cast<uint16_t>(m_readPos + len);
}

// VA: 0x004B3B10
CMsg& CMsg::WriteUInt8(uint8_t val) {
    WriteBytes(&val, sizeof(val));
    return *this;
}

// VA: 0x004B3B40 / 0x004B3D00
CMsg& CMsg::ReadUInt8(uint8_t& val) {
    if (m_readMode) {
        ReadBytes(&val, sizeof(val));
    } else {
        if (m_writePos <= kHeaderSize) {
            throw 0;
        }
        --m_writePos;
        val            = m_pData[m_writePos];
        Header()->size = static_cast<uint16_t>((m_writePos - kHeaderSize) | (Header()->size & 0x8000u));
    }
    return *this;
}

CMsg& CMsg::WriteUInt16(uint16_t val) {
    WriteBytes(&val, sizeof(val));
    return *this;
}

// VA: 0x004D2820
CMsg& CMsg::ReadUInt16(uint16_t& val) {
    if (m_readMode) {
        ReadBytes(&val, sizeof(val));
    } else {
        if (m_writePos < kHeaderSize + sizeof(val)) {
            throw 0;
        }
        m_writePos -= sizeof(val);
        std::memcpy(&val, m_pData + m_writePos, sizeof(val));
        Header()->size = static_cast<uint16_t>((m_writePos - kHeaderSize) | (Header()->size & 0x8000u));
    }
    return *this;
}

CMsg& CMsg::WriteUInt32(uint32_t val) {
    WriteBytes(&val, sizeof(val));
    return *this;
}

// VA: 0x004B3BA0
CMsg& CMsg::ReadUInt32(uint32_t& val) {
    if (m_readMode) {
        ReadBytes(&val, sizeof(val));
    } else {
        if (m_writePos < kHeaderSize + sizeof(val)) {
            throw 0;
        }
        m_writePos -= sizeof(val);
        std::memcpy(&val, m_pData + m_writePos, sizeof(val));
        Header()->size = static_cast<uint16_t>((m_writePos - kHeaderSize) | (Header()->size & 0x8000u));
    }
    return *this;
}

CMsg& CMsg::WriteUInt64(uint64_t val) {
    WriteBytes(&val, sizeof(val));
    return *this;
}

// VA: 0x004B3C00
CMsg& CMsg::ReadUInt64(uint64_t& val) {
    if (m_readMode) {
        ReadBytes(&val, sizeof(val));
    } else {
        if (m_writePos < kHeaderSize + sizeof(val)) {
            throw 0;
        }
        m_writePos -= sizeof(val);
        std::memcpy(&val, m_pData + m_writePos, sizeof(val));
        Header()->size = static_cast<uint16_t>((m_writePos - kHeaderSize) | (Header()->size & 0x8000u));
    }
    return *this;
}

// VA: 0x004B3C90
CMsg& CMsg::ReadBytes12(void* dst12) {
    ReadBytes(dst12, 12);
    return *this;
}

// VA: 0x004B3C60
CMsg& CMsg::ReadBytes20(void* dst20) {
    ReadBytes(dst20, 20);
    return *this;
}

// VA: 0x004CC920
CMsg& CMsg::WriteAnsiString(const char* str) {
    uint16_t len = str ? static_cast<uint16_t>(std::strlen(str)) : 0;
    if (static_cast<size_t>(len) + m_writePos >= static_cast<size_t>(m_capacity)) {
        len = static_cast<uint16_t>(m_capacity - m_writePos - 1);
    }
    WriteUInt16(len);
    if (len > 0) {
        WriteBytes(str, len);
    }
    return *this;
}

CMsg& CMsg::WriteAnsiString(const std::string& str) {
    return WriteAnsiString(str.c_str());
}

// VA: 0x004D36A0
CMsg& CMsg::ReadAnsiString(std::string& out) {
    if (!m_readMode) {
        return *this;
    }
    uint16_t strLen = 0;
    ReadBytes(&strLen, sizeof(strLen));
    if (strLen == 0) {
        out.clear();
        return *this;
    }
    const uint16_t avail = RemainingRead();
    if (strLen >= avail) {
        strLen = avail;
    }
    out.resize(strLen);
    ReadBytes(out.data(), strLen);
    return *this;
}

