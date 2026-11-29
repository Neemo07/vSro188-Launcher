#pragma once

// Native File: JMX_Library/NetEngine/UdpPing.cpp (header companion)
// RTTI Classes:
//   CUdpPingBase   (VTable VA: 0x00E1A370, 1 method)
//   CUdpPingServer (VTable VA: 0x00E1A378, 1 method)
//   CUdpPingClient (VTable VA: 0x00E1A380, 1 method)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>

#include <cstdint>
#include <list>
#include <string>
#include <type_traits>

#pragma pack(push, 1)
// Preserved wire packet from sro_client.exe VAs 0x004AAE60..0x004AB380
struct UdpPingPacket {
    uint16_t magic{0x5550}; // 'UP'
    uint16_t seq{0};
    uint32_t clientTick{0};
    uint32_t serverTick{0};
};
#pragma pack(pop)
static_assert(std::is_trivially_copyable_v<UdpPingPacket>);
static_assert(sizeof(UdpPingPacket) == 12, "UdpPingPacket must be 12 bytes");

// VA: 0x004AAC40, 0x004AAC70
class CUdpPingBase {
public:
    // VA: 0x004AAC40
    CUdpPingBase() noexcept = default;

    // VA: 0x004AAC70
    virtual ~CUdpPingBase() = default;

    // VA: 0x004AACB0 / 0x004AAD00
    static bool BuildSockAddr(const std::string& host, uint16_t port, sockaddr_in& outAddr) noexcept;

protected:
    SOCKET m_socket{INVALID_SOCKET};
    HANDLE m_hThread{nullptr};
    volatile LONG m_suspended{0};
};

// VA: 0x004AAE40, 0x004AAE60, 0x004AAF60, 0x004AAFB0
class CUdpPingServer : public CUdpPingBase {
public:
    CUdpPingServer() noexcept = default;
    ~CUdpPingServer() override;

    bool Start(uint16_t port);
    void Stop() noexcept;
    void Resume() noexcept;

private:
    static DWORD WINAPI ServerThreadProc(LPVOID param);
    bool                m_wsaActive{false};
};

// VA: 0x004AB260, 0x004AB2D0, 0x004AB380
class CUdpPingClient : public CUdpPingBase {
public:
    CUdpPingClient() noexcept = default;
    ~CUdpPingClient() override;

    bool Start();
    void Stop() noexcept;
    bool Ping(const std::string& host, uint16_t port, uint16_t seq = 0);

    [[nodiscard]] const std::list<UdpPingPacket>& History() const noexcept { return m_history; }

private:
    static DWORD WINAPI ClientThreadProc(LPVOID param);

    bool                     m_wsaActive{false};
    std::list<UdpPingPacket> m_history;
};
