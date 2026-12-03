#pragma once

// Native File: Silkroad/Launcher/ui/DIB.cpp (header companion)
// RTTI class: CDIB (vtable 0x004961CC, slot 0 = 0x0043E1C0)
// Anchors: 0x00439C50 (512x512 8bpp fallback BMP synthesis), 0x00444480 (CDIB::Load).

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

class CDIB {
public:
    CDIB() noexcept = default;
    CDIB(CDIB&& other) noexcept;
    CDIB& operator=(CDIB&& other) noexcept;
    CDIB(const CDIB&) = delete;
    CDIB& operator=(const CDIB&) = delete;
    virtual ~CDIB();

    bool Load(const std::string& path);
    bool LoadFromMemory(const void* data, size_t bytes);
    bool LoadFrameFromMemory(const void* data, size_t bytes, uint32_t frame, uint32_t frames);
    bool LoadVerticalFrameFromMemory(const void* data, size_t bytes, uint32_t frame, uint32_t frames);
    bool Crop(int32_t x, int32_t y, int32_t width, int32_t height);
    bool CreateFallback(int32_t width = 512, int32_t height = 512);

    [[nodiscard]] HBITMAP Bitmap() const noexcept { return m_bitmap; }
    [[nodiscard]] int32_t Width() const noexcept { return m_width; }
    [[nodiscard]] int32_t Height() const noexcept { return m_height; }
    [[nodiscard]] int32_t BitsPerPixel() const noexcept { return m_bpp; }
    [[nodiscard]] bool HasAlpha() const noexcept { return m_hasAlpha; }
    [[nodiscard]] const std::vector<std::byte>& Pixels() const noexcept { return m_pixels; }

    bool Draw(HDC dc, int32_t x, int32_t y, int32_t width, int32_t height) const;
    bool DrawPart(HDC dc, int32_t x, int32_t y, int32_t width, int32_t height,
                  int32_t sourceX, int32_t sourceY, int32_t sourceWidth,
                  int32_t sourceHeight) const;

private:
    bool LoadPngFromMemory(const void* data, size_t bytes);
    bool AssignBgra(int32_t width, int32_t height, std::vector<std::byte> pixels);
    bool ExtractRegion(int32_t x, int32_t y, int32_t width, int32_t height);

    HBITMAP              m_bitmap{nullptr};
    int32_t              m_width{0};
    int32_t              m_height{0};
    int32_t              m_bpp{0};
    bool                 m_hasAlpha{false};
    std::vector<std::byte> m_pixels;
};
