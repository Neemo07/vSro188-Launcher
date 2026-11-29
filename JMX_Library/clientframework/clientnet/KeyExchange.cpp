// Native File: JMX_Library/NetEngine/KeyExchange.cpp
// RTTI Classes: CKeyExchangeBase (0x00E1AF50), CKeySender (0x00E1A980), CKeyRepicient (0x00E1A988)
// VAs: 0x004C4130..0x004C4670, 0x004C6E50..0x004C70C0

#include "KeyExchange.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <objbase.h>

#include <cstdlib>
#include <cstring>

namespace NetKeyMath {

// VA: 0x004C6E50
uint32_t ModPow32(uint32_t base, uint32_t exp, uint32_t mod) noexcept {
    if (mod == 0) {
        return 0;
    }
    if (exp == 0) {
        return 1;
    }
    uint64_t acc = 1;
    uint64_t cur = base % mod;
    while (exp != 0) {
        if ((exp & 1u) != 0) {
            acc = (acc * cur) % mod;
        }
        exp >>= 1;
        cur = (cur * cur) % mod;
    }
    return static_cast<uint32_t>(acc);
}

// VA: 0x004C6F60 / 0x004C6F80
bool FermatPrimeCheck(uint32_t candidate) noexcept {
    if (candidate <= 3u) {
        return candidate >= 2u;
    }
    for (int i = 0; i < 5; ++i) {
        const uint32_t a = (static_cast<uint32_t>(std::rand()) % (candidate - 3u)) + 2u;
        if (ModPow32(a, candidate - 1u, candidate) != 1u) {
            return false;
        }
    }
    return true;
}

// VA: 0x004C6EF0
uint32_t GeneratePrime31() noexcept {
    GUID guid{};
    CoCreateGuid(&guid);
    uint32_t v = guid.Data1 & 0x7FFFFFFFu;
    if ((guid.Data1 & 1u) == 0) {
        ++v;
    }
    if (v < 5u) {
        v = 5u;
    }
    while (!FermatPrimeCheck(v)) {
        v += 2u;
        if (v >= 0x7FFFFFFEu) {
            v = 5u;
        }
    }
    return v;
}

} // namespace NetKeyMath

// VA: 0x004C4130
CKeyExchangeBase::CKeyExchangeBase() noexcept = default;

// VA: 0x004C41E0
CKeyExchangeBase::~CKeyExchangeBase() = default;

// VA: 0x004C4230
void CKeyExchangeBase::TransformKeyBlock(uint8_t* block8, uint8_t shift, uint32_t mixKey) noexcept {
    const uint8_t b0 = static_cast<uint8_t>(mixKey & 0xFFu);
    const uint8_t b1 = static_cast<uint8_t>((mixKey >> 8) & 0xFFu);
    const uint8_t b2 = static_cast<uint8_t>((mixKey >> 16) & 0xFFu);
    const uint8_t b3 = static_cast<uint8_t>((mixKey >> 24) & 0xFFu);

    block8[0] ^= static_cast<uint8_t>(shift + b0 + block8[0]);
    block8[1] ^= static_cast<uint8_t>(shift + b1 + block8[1]);
    block8[2] ^= static_cast<uint8_t>(shift + b2 + block8[2]);
    block8[3] ^= static_cast<uint8_t>(shift + b3 + block8[3]);
    block8[4] ^= static_cast<uint8_t>(shift + b0 + block8[4]);
    block8[5] ^= static_cast<uint8_t>(shift + b1 + block8[5]);
    block8[6] ^= static_cast<uint8_t>(shift + b2 + block8[6]);
    block8[7] ^= static_cast<uint8_t>(shift + b3 + block8[7]);
}

// VA: 0x004C42B0
void CKeyExchangeBase::SetSharedBlowfishKey(uint32_t mixKey, uint32_t lowDword, uint32_t highDword) noexcept {
    uint32_t buf[2]{lowDword, highDword};
    TransformKeyBlock(reinterpret_cast<uint8_t*>(buf), static_cast<uint8_t>(mixKey & 3u), mixKey);
    m_blowfish.Initialize(reinterpret_cast<const uint8_t*>(buf), 8);
}

// VA: 0x004C4300
void CKeyExchangeBase::SignBlock(uint8_t* outBlock8, uint32_t mixKey, uint32_t firstDword, uint32_t secondDword) const noexcept {
    uint32_t words[2]{firstDword, secondDword};
    auto*    bytes = reinterpret_cast<uint8_t*>(words);
    TransformKeyBlock(bytes, static_cast<uint8_t>(firstDword & 7u), mixKey);
    m_blowfish.Encode(bytes, outBlock8, 8);
}

// VA: 0x004C4330
bool CKeyExchangeBase::VerifyBlock(const uint8_t* expected8, uint32_t firstDword, uint32_t mixKey, uint32_t secondDword) const noexcept {
    uint8_t computed[8]{};
    SignBlock(computed, mixKey, firstDword, secondDword);
    return std::memcmp(expected8, computed, 8) == 0;
}

// VA: 0x004C4410
void CKeyExchangeBase::DeriveFinalSessionKey(uint8_t outKey8[8]) const noexcept {
    std::memcpy(outKey8, &m_challengeLow, 4);
    std::memcpy(outKey8 + 4, &m_challengeHigh, 4);
    TransformKeyBlock(outKey8, 3u, m_agreedSecret);
}

// VA: 0x004C4490
void CKeySender::CreateChallenge(HandshakeInitPayload& outPayload) noexcept {
    GUID guid{};
    CoCreateGuid(&guid);
    std::memcpy(&m_challengeLow, guid.Data4, 4);
    std::memcpy(&m_challengeHigh, guid.Data4 + 4, 4);

    // VA: 0x004C6FC0
    m_dhGen   = NetKeyMath::GeneratePrime31();
    m_dhPrime = NetKeyMath::GeneratePrime31();
    if (m_dhGen > m_dhPrime) {
        const uint32_t tmp = m_dhGen;
        m_dhGen   = m_dhPrime;
        m_dhPrime = tmp;
    }
    m_paramGen   = m_dhGen;
    m_paramPrime = m_dhPrime;

    // VA: 0x004C6FF0
    GUID privGuid{};
    CoCreateGuid(&privGuid);
    m_dhPriv       = privGuid.Data1 & 0x7FFFFFFFu;
    m_localPub     = NetKeyMath::ModPow32(m_dhGen, m_dhPriv, m_dhPrime);
    m_senderPub    = m_localPub;

    outPayload.seed        = m_challengeLow;
    outPayload.encKeyLow   = m_challengeHigh;
    outPayload.dhGenerator = m_paramGen;
    outPayload.dhPrime     = m_paramPrime;
    outPayload.publicKey   = m_senderPub;
}

// VA: 0x004C4520
bool CKeySender::VerifyPeerResponse(const HandshakeResponsePayload& payload) noexcept {
    m_recipientPub = payload.publicKey;
    m_peerPub      = payload.publicKey;
    // VA: 0x004C7040
    m_sharedSecret = NetKeyMath::ModPow32(m_peerPub, m_dhPriv, m_dhPrime);
    m_agreedSecret = m_sharedSecret;

    SetSharedBlowfishKey(m_agreedSecret, m_senderPub, m_recipientPub);
    return VerifyBlock(payload.signature, m_recipientPub, m_agreedSecret, m_senderPub);
}

// VA: 0x004C4570
void CKeySender::CreateServerAckSignature(uint8_t outSig8[8]) const noexcept {
    SignBlock(outSig8, m_agreedSecret, m_senderPub, m_recipientPub);
}

// VA: 0x004C45F0
void CKeyRepicient::AcceptChallenge(const HandshakeInitPayload& payload) noexcept {
    m_challengeLow  = payload.seed;
    m_challengeHigh = payload.encKeyLow;
    m_paramPrime    = payload.dhPrime;
    m_paramGen      = payload.dhGenerator;
    m_senderPub     = payload.publicKey;

    // VA: 0x004C7060
    GUID privGuid{};
    CoCreateGuid(&privGuid);
    m_dhGen      = m_paramGen;
    m_dhPrime    = m_paramPrime;
    m_dhPriv     = privGuid.Data1 & 0x7FFFFFFFu;
    m_localPub   = NetKeyMath::ModPow32(m_dhGen, m_dhPriv, m_dhPrime);
    m_recipientPub = m_localPub;

    // VA: 0x004C70C0
    m_peerPub      = m_senderPub;
    m_sharedSecret = NetKeyMath::ModPow32(m_senderPub, m_dhPriv, m_dhPrime);
    m_agreedSecret = m_sharedSecret;

    SetSharedBlowfishKey(m_agreedSecret, m_senderPub, m_recipientPub);
}

// VA: 0x004C4650
void CKeyRepicient::BuildResponse(HandshakeResponsePayload& outPayload) const noexcept {
    outPayload.publicKey = m_recipientPub;
    SignBlock(outPayload.signature, m_agreedSecret, m_recipientPub, m_senderPub);
}

// VA: 0x004C4670
bool CKeyRepicient::VerifyServerAckSignature(const uint8_t sig8[8]) const noexcept {
    return VerifyBlock(sig8, m_senderPub, m_agreedSecret, m_recipientPub);
}
