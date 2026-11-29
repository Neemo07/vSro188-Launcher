#pragma once

// Native File: third_party/zlib-1.1.4/zlib.c (header companion)
// Binary Evidence: sro_client.exe VA 0x004D8E00 (zlib uncompress entry used by CUncompZlib at 0x004CCA00)

#include <cstdint>

using Bytef  = uint8_t;
using uLong  = uint32_t;
using uLongf = uint32_t;

inline constexpr int Z_OK            = 0;
inline constexpr int Z_STREAM_END    = 1;
inline constexpr int Z_NEED_DICT     = 2;
inline constexpr int Z_ERRNO         = -1;
inline constexpr int Z_STREAM_ERROR  = -2;
inline constexpr int Z_DATA_ERROR    = -3;
inline constexpr int Z_MEM_ERROR     = -4;
inline constexpr int Z_BUF_ERROR     = -5;
inline constexpr int Z_VERSION_ERROR = -6;

#ifdef __cplusplus
extern "C" {
#endif

// VA: 0x004D8E00
int sro_zlib_uncompress(Bytef* dest, uLongf* destLen, const Bytef* source, uLong sourceLen);

#ifdef __cplusplus
}
#endif
