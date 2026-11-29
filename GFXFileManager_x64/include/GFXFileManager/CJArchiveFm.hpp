#pragma once

#include <cstdint>
#include <cstring>

class IFileManager;

// Binary-compatible (widened for x64 pointers) Joymax buffered file stream wrapper.
// Layout matches sro_client.exe (CJArchiveFm @ 0x40ee60/0x40eec0/0x410f90/0x425d70)
// and GFXFileManager.dll (slots [10] @ 0x10011670/0x10017b40 and [14] @ 0x10012030).
class CJArchiveFm {
public:
    virtual ~CJArchiveFm() = default;

    [[nodiscard]] bool IsOpen() const noexcept { return m_hFile != -1; }
    [[nodiscard]] bool IsWriteMode() const noexcept { return m_bWriteMode != 0; }

    IFileManager* m_pFM{nullptr};
    int32_t       m_hFile{-1};
    uint32_t      m_dwLastBytesWritten{0};
    uint32_t      m_reserved{0};
    uint8_t       m_bWriteMode{0};
    uint8_t       m_bOwnHandle{0};
    uint8_t       m_pad[2]{};
    uint8_t*      m_pBufCur{nullptr};
    uint8_t*      m_pBufEnd{m_buffer};
    uint8_t       m_buffer[4096]{};
};
