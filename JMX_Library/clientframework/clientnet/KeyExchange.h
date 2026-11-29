#pragma once

// Native File: JMX_Library/NetEngine/KeyExchange.cpp (header companion)
// RTTI Classes:
//   CKeyExchangeBase (VTable VA: 0x00E1AF50, 1 method)
//   CKeySender       (VTable VA: 0x00E1A980, 1 method)
//   CKeyRepicient    (VTable VA: 0x00E1A988, 1 method; exact original typo preserved)

#include "BlowFish.h"

#include <array>
#include <cstdint>
#include <type_traits>

#pragma pack(push, 1)
struct HandshakeInitPayload {
    uint32_t seed{0};        // +0: low key / salt
    uint32_t encKeyLow{0};   // +4: high challenge dword
    uint32_t dhGenerator{0}; // +8: DH generator (g) - VA: 0x004C44FF / 0x004C45F6
    uint32_t dhPrime{0};     // +12: DH prime modulus (p) - VA: 0x004C4504 / 0x004C4600
    uint32_t publicKey{0};   // +16: sender DH public key
};
static_assert(std::is_trivially_copyable_v<HandshakeInitPayload>);
static_assert(sizeof(HandshakeInitPayload) == 20, "HandshakeInitPayload must be 20 bytes");

struct HandshakeResponsePayload {
    uint32_t publicKey{0};
    uint8_t  signature[8]{};
};
static_assert(std::is_trivially_copyable_v<HandshakeResponsePayload>);
static_assert(sizeof(HandshakeResponsePayload) == 12, "HandshakeResponsePayload must be 12 bytes");
#pragma pack(pop)

// Diffie-Hellman primitives (VAs: 0x004C6E50, 0x004C6EF0, 0x004C6F60, 0x004C6F80)
namespace NetKeyMath {
    uint32_t ModPow32(uint32_t base, uint32_t exp, uint32_t mod) noexcept;
    bool     FermatPrimeCheck(uint32_t candidate) noexcept;
    uint32_t GeneratePrime31() noexcept;
} // namespace NetKeyMath

// VA: 0x004C4130, 0x004C41C0, 0x004C41E0, 0x004C4230, 0x004C42B0, 0x004C4300, 0x004C4330, 0x004C4410
class CKeyExchangeBase {
public:
    // VA: 0x004C4130
    CKeyExchangeBase() noexcept;

    // VA: 0x004C41C0 / 0x004C41E0
    virtual ~CKeyExchangeBase();

    // VA: 0x004C4230
    static void TransformKeyBlock(uint8_t* block8, uint8_t shift, uint32_t mixKey) noexcept;

    // VA: 0x004C42B0
    void SetSharedBlowfishKey(uint32_t mixKey, uint32_t lowDword, uint32_t highDword) noexcept;

    // VA: 0x004C4300
    void SignBlock(uint8_t* outBlock8, uint32_t mixKey, uint32_t firstDword, uint32_t secondDword) const noexcept;

    // VA: 0x004C4330
    bool VerifyBlock(const uint8_t* expected8, uint32_t firstDword, uint32_t mixKey, uint32_t secondDword) const noexcept;

    // VA: 0x004C4410
    void DeriveFinalSessionKey(uint8_t outKey8[8]) const noexcept;

    uint32_t GetChallengeLow() const noexcept { return m_challengeLow; }
    uint32_t GetChallengeHigh() const noexcept { return m_challengeHigh; }

protected:
    uint32_t  m_dhGen{0};           // +4  (a1[1])
    uint32_t  m_dhPrime{0};         // +8  (a1[2])
    uint32_t  m_dhPriv{0};          // +12 (a1[3])
    uint32_t  m_peerPub{0};         // +16 (a1[4])
    uint32_t  m_localPub{0};        // +20 (a1[5])
    uint32_t  m_sharedSecret{0};    // +24 (a1[6])
    uint32_t  m_reserved{0};        // +28 (a1[7])
    CBlowFish m_blowfish;           // +32 (a1 + 8)
    uint32_t  m_paramPrime{0};      // +44 (a1[11])
    uint32_t  m_paramGen{0};        // +48 (a1[12])
    uint32_t  m_senderPub{0};       // +52 (a1[13])
    uint32_t  m_recipientPub{0};    // +56 (a1[14])
    uint32_t  m_agreedSecret{0};    // +60 (a1[15])
    uint32_t  m_challengeLow{0};    // +64 (a1[16])
    uint32_t  m_challengeHigh{0};   // +68 (a1[17])
};

// VA: 0x004C4430, 0x004AFBC0, 0x004AFC10, 0x004C4490, 0x004C4520, 0x004C4570
class CKeySender : public CKeyExchangeBase {
public:
    // VA: 0x004C4430
    CKeySender() noexcept = default;

    // VA: 0x004AFBC0 / 0x004AFC10
    ~CKeySender() override = default;

    // VA: 0x004C4490
    void CreateChallenge(HandshakeInitPayload& outPayload) noexcept;

    // VA: 0x004C4520
    bool VerifyPeerResponse(const HandshakeResponsePayload& payload) noexcept;

    // VA: 0x004C4570
    void CreateServerAckSignature(uint8_t outSig8[8]) const noexcept;
};

// VA: 0x004C4590, 0x004AFCC0, 0x004C45F0, 0x004C4650, 0x004C4670
class CKeyRepicient : public CKeyExchangeBase {
public:
    // VA: 0x004C4590
    CKeyRepicient() noexcept = default;

    // VA: 0x004AFCC0
    ~CKeyRepicient() override = default;

    // VA: 0x004C45F0
    void AcceptChallenge(const HandshakeInitPayload& payload) noexcept;

    // VA: 0x004C4650
    void BuildResponse(HandshakeResponsePayload& outPayload) const noexcept;

    // VA: 0x004C4670
    bool VerifyServerAckSignature(const uint8_t sig8[8]) const noexcept;
};
