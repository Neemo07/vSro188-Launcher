// Native File: third_party/zlib-1.1.4/zlib.c
// Binary Evidence: VA 0x004D8E00 (uncompress), VA 0x004D9050/0x004D9060 (inflate RFC 1950 + RFC 1951)

#include "zlib.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

namespace {

struct BitReader {
    const uint8_t* data{nullptr};
    size_t         size{0};
    size_t         bytePos{0};
    uint32_t       bitBuf{0};
    int            bitCount{0};

    bool EnsureBits(int n) noexcept {
        while (bitCount < n) {
            if (bytePos >= size) {
                return false;
            }
            bitBuf |= static_cast<uint32_t>(data[bytePos++]) << bitCount;
            bitCount += 8;
        }
        return true;
    }

    bool ReadBits(int n, uint32_t& out) noexcept {
        if (!EnsureBits(n)) {
            return false;
        }
        out = bitBuf & ((1u << n) - 1u);
        bitBuf >>= n;
        bitCount -= n;
        return true;
    }

    void AlignToByte() noexcept {
        const int drop = bitCount & 7;
        bitBuf >>= drop;
        bitCount -= drop;
    }

    bool ReadAlignedBytes(uint8_t* dst, size_t n) noexcept {
        AlignToByte();
        while (n > 0 && bitCount >= 8) {
            *dst++ = static_cast<uint8_t>(bitBuf & 0xFFu);
            bitBuf >>= 8;
            bitCount -= 8;
            --n;
        }
        if (bytePos + n > size) {
            return false;
        }
        if (n > 0) {
            std::memcpy(dst, data + bytePos, n);
            bytePos += n;
        }
        return true;
    }
};

struct HuffmanTree {
    static constexpr int kMaxBits = 15;
    std::array<int, kMaxBits + 1> count{};
    std::array<int, kMaxBits + 1> offset{};
    std::vector<int>              symbols;

    bool Build(const int* lengths, int numSyms) {
        count.fill(0);
        for (int i = 0; i < numSyms; ++i) {
            if (lengths[i] < 0 || lengths[i] > kMaxBits) {
                return false;
            }
            if (lengths[i] > 0) {
                ++count[static_cast<size_t>(lengths[i])];
            }
        }
        if (count[0] == numSyms) {
            symbols.clear();
            return true;
        }

        int left = 1;
        for (int len = 1; len <= kMaxBits; ++len) {
            left <<= 1;
            left -= count[static_cast<size_t>(len)];
            if (left < 0) {
                return false;
            }
        }

        offset[1] = 0;
        for (int len = 1; len < kMaxBits; ++len) {
            offset[static_cast<size_t>(len + 1)] = offset[static_cast<size_t>(len)] + count[static_cast<size_t>(len)];
        }

        symbols.assign(static_cast<size_t>(numSyms), 0);
        auto nextIdx = offset;
        for (int sym = 0; sym < numSyms; ++sym) {
            const int len = lengths[sym];
            if (len != 0) {
                symbols[static_cast<size_t>(nextIdx[static_cast<size_t>(len)]++)] = sym;
            }
        }
        return true;
    }

    bool Decode(BitReader& br, int& outSym) const noexcept {
        int code  = 0;
        int first = 0;
        int index = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            uint32_t bit = 0;
            if (!br.ReadBits(1, bit)) {
                return false;
            }
            code |= static_cast<int>(bit);
            const int cnt = count[static_cast<size_t>(len)];
            if (code - cnt < first) {
                const int pos = index + (code - first);
                if (pos < 0 || static_cast<size_t>(pos) >= symbols.size()) {
                    return false;
                }
                outSym = symbols[static_cast<size_t>(pos)];
                return true;
            }
            index += cnt;
            first += cnt;
            first <<= 1;
            code <<= 1;
        }
        return false;
    }
};

uint32_t ComputeAdler32(const uint8_t* data, size_t len) noexcept {
    constexpr uint32_t kModAdler = 65521u;
    uint32_t           s1        = 1u;
    uint32_t           s2        = 0u;
    for (size_t i = 0; i < len; ++i) {
        s1 = (s1 + data[i]) % kModAdler;
        s2 = (s2 + s1) % kModAdler;
    }
    return (s2 << 16) | s1;
}

bool DecodeDeflateStream(BitReader& br, uint8_t* dest, size_t destCap, size_t& outLen) {
    static constexpr int kLenBase[29] = {
        3,  4,  5,  6,  7,  8,  9,  10, 11, 13,
        15, 17, 19, 23, 27, 31, 35, 43, 51, 59,
        67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static constexpr int kLenExtra[29] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1,
        1, 1, 2, 2, 2, 2, 3, 3, 3, 3,
        4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static constexpr int kDistBase[30] = {
        1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
        33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
        1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
    };
    static constexpr int kDistExtra[30] = {
        0, 0, 0, 0, 1, 1, 2,  2,  3,  3,
        4, 4, 5, 5, 6, 6, 7,  7,  8,  8,
        9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };
    static constexpr int kCodeLenOrder[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };

    outLen = 0;
    uint32_t bfinal = 0;
    do {
        uint32_t btype = 0;
        if (!br.ReadBits(1, bfinal) || !br.ReadBits(2, btype)) {
            return false;
        }
        if (btype == 0) {
            uint8_t hdr[4]{};
            if (!br.ReadAlignedBytes(hdr, 4)) {
                return false;
            }
            const uint16_t len  = static_cast<uint16_t>(hdr[0]) | (static_cast<uint16_t>(hdr[1]) << 8);
            const uint16_t nlen = static_cast<uint16_t>(hdr[2]) | (static_cast<uint16_t>(hdr[3]) << 8);
            if (static_cast<uint16_t>(~len) != nlen) {
                return false;
            }
            if (outLen + len > destCap) {
                return false;
            }
            if (!br.ReadAlignedBytes(dest + outLen, len)) {
                return false;
            }
            outLen += len;
        } else if (btype == 1 || btype == 2) {
            HuffmanTree litLenTree;
            HuffmanTree distTree;

            if (btype == 1) {
                std::array<int, 288> litLens{};
                for (int i = 0; i <= 143; ++i) litLens[static_cast<size_t>(i)] = 8;
                for (int i = 144; i <= 255; ++i) litLens[static_cast<size_t>(i)] = 9;
                for (int i = 256; i <= 279; ++i) litLens[static_cast<size_t>(i)] = 7;
                for (int i = 280; i <= 287; ++i) litLens[static_cast<size_t>(i)] = 8;
                std::array<int, 32> distLens{};
                distLens.fill(5);
                if (!litLenTree.Build(litLens.data(), 288) || !distTree.Build(distLens.data(), 32)) {
                    return false;
                }
            } else {
                uint32_t hlitRaw = 0, hdistRaw = 0, hclenRaw = 0;
                if (!br.ReadBits(5, hlitRaw) || !br.ReadBits(5, hdistRaw) || !br.ReadBits(4, hclenRaw)) {
                    return false;
                }
                const int hlit  = static_cast<int>(hlitRaw) + 257;
                const int hdist = static_cast<int>(hdistRaw) + 1;
                const int hclen = static_cast<int>(hclenRaw) + 4;
                if (hlit > 286 || hdist > 30) {
                    return false;
                }

                std::array<int, 19> clLens{};
                for (int i = 0; i < hclen; ++i) {
                    uint32_t v = 0;
                    if (!br.ReadBits(3, v)) {
                        return false;
                    }
                    clLens[static_cast<size_t>(kCodeLenOrder[i])] = static_cast<int>(v);
                }
                HuffmanTree clTree;
                if (!clTree.Build(clLens.data(), 19)) {
                    return false;
                }

                std::vector<int> allLens(static_cast<size_t>(hlit + hdist), 0);
                int idx = 0;
                while (idx < hlit + hdist) {
                    int sym = 0;
                    if (!clTree.Decode(br, sym)) {
                        return false;
                    }
                    if (sym < 16) {
                        allLens[static_cast<size_t>(idx++)] = sym;
                    } else {
                        int repeat = 0;
                        int val    = 0;
                        uint32_t extra = 0;
                        if (sym == 16) {
                            if (idx == 0 || !br.ReadBits(2, extra)) {
                                return false;
                            }
                            val    = allLens[static_cast<size_t>(idx - 1)];
                            repeat = 3 + static_cast<int>(extra);
                        } else if (sym == 17) {
                            if (!br.ReadBits(3, extra)) {
                                return false;
                            }
                            repeat = 3 + static_cast<int>(extra);
                        } else {
                            if (!br.ReadBits(7, extra)) {
                                return false;
                            }
                            repeat = 11 + static_cast<int>(extra);
                        }
                        if (idx + repeat > hlit + hdist) {
                            return false;
                        }
                        for (int r = 0; r < repeat; ++r) {
                            allLens[static_cast<size_t>(idx++)] = val;
                        }
                    }
                }
                if (!litLenTree.Build(allLens.data(), hlit) ||
                    !distTree.Build(allLens.data() + hlit, hdist)) {
                    return false;
                }
            }

            while (true) {
                int sym = 0;
                if (!litLenTree.Decode(br, sym)) {
                    return false;
                }
                if (sym < 256) {
                    if (outLen >= destCap) {
                        return false;
                    }
                    dest[outLen++] = static_cast<uint8_t>(sym);
                } else if (sym == 256) {
                    break;
                } else {
                    const int lenIdx = sym - 257;
                    if (lenIdx < 0 || lenIdx >= 29) {
                        return false;
                    }
                    uint32_t extraLen = 0;
                    if (kLenExtra[lenIdx] > 0 && !br.ReadBits(kLenExtra[lenIdx], extraLen)) {
                        return false;
                    }
                    const size_t matchLen = static_cast<size_t>(kLenBase[lenIdx]) + extraLen;

                    int distSym = 0;
                    if (!distTree.Decode(br, distSym) || distSym < 0 || distSym >= 30) {
                        return false;
                    }
                    uint32_t extraDist = 0;
                    if (kDistExtra[distSym] > 0 && !br.ReadBits(kDistExtra[distSym], extraDist)) {
                        return false;
                    }
                    const size_t matchDist = static_cast<size_t>(kDistBase[distSym]) + extraDist;
                    if (matchDist == 0 || matchDist > outLen || outLen + matchLen > destCap) {
                        return false;
                    }
                    for (size_t k = 0; k < matchLen; ++k) {
                        dest[outLen] = dest[outLen - matchDist];
                        ++outLen;
                    }
                }
            }
        } else {
            return false;
        }
    } while (bfinal == 0);

    return true;
}

} // namespace

// VA: 0x004D8E00
extern "C" int sro_zlib_uncompress(Bytef* dest, uLongf* destLen, const Bytef* source, uLong sourceLen) {
    if (!dest || !destLen || !source || sourceLen < 6) {
        return Z_DATA_ERROR;
    }

    const uint8_t cmf = source[0];
    const uint8_t flg = source[1];
    if ((cmf & 0x0Fu) != 8u || (cmf >> 4) > 7u) {
        return Z_DATA_ERROR;
    }
    if (((static_cast<uint32_t>(cmf) * 256u + flg) % 31u) != 0) {
        return Z_DATA_ERROR;
    }
    if ((flg & 0x20u) != 0) {
        return Z_DATA_ERROR; // preset dictionary not supported in patch transport
    }

    BitReader br;
    br.data    = source + 2;
    br.size    = sourceLen - 2;
    br.bytePos = 0;

    size_t produced = 0;
    if (!DecodeDeflateStream(br, dest, *destLen, produced)) {
        return (produced >= *destLen) ? Z_BUF_ERROR : Z_DATA_ERROR;
    }

    uint8_t trailer[4]{};
    if (!br.ReadAlignedBytes(trailer, 4)) {
        return Z_DATA_ERROR;
    }
    const uint32_t expectedAdler = (static_cast<uint32_t>(trailer[0]) << 24) |
                                   (static_cast<uint32_t>(trailer[1]) << 16) |
                                   (static_cast<uint32_t>(trailer[2]) << 8) |
                                   static_cast<uint32_t>(trailer[3]);
    if (ComputeAdler32(dest, produced) != expectedAdler) {
        return Z_DATA_ERROR;
    }

    *destLen = static_cast<uLongf>(produced);
    return Z_OK;
}
