// Native File: Silkroad/Launcher/ui/DIB.cpp
// VAs: 0x0043E1C0 (scalar deleting dtor), 0x00439C50 (fallback synth),
//      0x00444480 (CDIB::Load), 0x004443F0 (copy).

#include "DIB.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>

namespace {

#pragma pack(push, 1)
struct BitmapFileHeader {
    uint16_t type;
    uint32_t size;
    uint16_t reserved1;
    uint16_t reserved2;
    uint32_t offset;
};

struct BitmapInfoHeader {
    uint32_t size;
    int32_t  width;
    int32_t  height;
    uint16_t planes;
    uint16_t bitCount;
    uint32_t compression;
    uint32_t sizeImage;
    int32_t  xPixelsPerMeter;
    int32_t  yPixelsPerMeter;
    uint32_t colorsUsed;
    uint32_t colorsImportant;
};
#pragma pack(pop)

uint16_t ReadU16(const std::byte* p) noexcept {
    uint16_t value{};
    std::memcpy(&value, p, sizeof(value));
    return value;
}

uint32_t ReadU32(const std::byte* p) noexcept {
    uint32_t value{};
    std::memcpy(&value, p, sizeof(value));
    return value;
}

int32_t ReadI32(const std::byte* p) noexcept {
    int32_t value{};
    std::memcpy(&value, p, sizeof(value));
    return value;
}

} // namespace

CDIB::CDIB(CDIB&& other) noexcept
    : m_bitmap(other.m_bitmap), m_width(other.m_width), m_height(other.m_height),
      m_bpp(other.m_bpp), m_pixels(std::move(other.m_pixels)) {
    other.m_bitmap = nullptr;
}

CDIB& CDIB::operator=(CDIB&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    if (m_bitmap) {
        DeleteObject(m_bitmap);
    }
    m_bitmap = other.m_bitmap;
    m_width = other.m_width;
    m_height = other.m_height;
    m_bpp = other.m_bpp;
    m_pixels = std::move(other.m_pixels);
    other.m_bitmap = nullptr;
    return *this;
}

CDIB::~CDIB() {
    if (m_bitmap) {
        DeleteObject(m_bitmap);
        m_bitmap = nullptr;
    }
}

bool CDIB::LoadFromMemory(const void* data, size_t bytes) {
    if (!data || bytes < sizeof(BitmapFileHeader) + sizeof(BitmapInfoHeader)) {
        return false;
    }
    const auto* raw = static_cast<const std::byte*>(data);
    if (ReadU16(raw) != 0x4D42) {
        return false;
    }
    const uint32_t pixelOffset = ReadU32(raw + 10);
    const uint32_t infoSize = ReadU32(raw + 14);
    if (infoSize < sizeof(BitmapInfoHeader) || pixelOffset >= bytes) {
        return false;
    }
    const auto* info = raw + 14;
    const int32_t width = ReadI32(info + 4);
    const int32_t height = ReadI32(info + 8);
    const uint16_t bpp = ReadU16(info + 14);
    if (width <= 0 || height == 0 || bpp == 0 || bpp > 32) {
        return false;
    }
    const size_t absHeight = static_cast<size_t>(height < 0 ? -height : height);
    const size_t stride = ((static_cast<size_t>(width) * bpp + 31u) / 32u) * 4u;
    const size_t needed = stride * absHeight;
    if (pixelOffset + needed > bytes) {
        return false;
    }

    const size_t paletteEntries = bpp <= 8 ? (ReadU32(info + 32) != 0 ? ReadU32(info + 32) : (size_t{1} << bpp)) : 0;
    const size_t paletteBytes = paletteEntries * sizeof(RGBQUAD);
    if (pixelOffset < sizeof(BitmapFileHeader) + infoSize + paletteBytes) {
        return false;
    }

    m_pixels.assign(raw + pixelOffset, raw + pixelOffset + needed);
    m_width = width;
    m_height = height;
    m_bpp = bpp;

    std::vector<std::byte> dibInfo(sizeof(BITMAPINFOHEADER) + paletteBytes, std::byte{0});
    auto* header = reinterpret_cast<BITMAPINFOHEADER*>(dibInfo.data());
    header->biSize = sizeof(BITMAPINFOHEADER);
    header->biWidth = width;
    header->biHeight = height;
    header->biPlanes = 1;
    header->biBitCount = bpp;
    header->biCompression = BI_RGB;
    header->biClrUsed = static_cast<uint32_t>(paletteEntries);
    if (paletteBytes != 0) {
        std::memcpy(dibInfo.data() + sizeof(BITMAPINFOHEADER), raw + 14 + infoSize, paletteBytes);
    }

    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, reinterpret_cast<BITMAPINFO*>(dibInfo.data()),
                                       DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap || !bits) {
        if (bitmap) {
            DeleteObject(bitmap);
        }
        return false;
    }
    std::memcpy(bits, m_pixels.data(), needed);
    if (m_bitmap) {
        DeleteObject(m_bitmap);
    }
    m_bitmap = bitmap;
    return true;
}

bool CDIB::LoadFrameFromMemory(const void* data, size_t bytes, uint32_t frame, uint32_t frames) {
    if (frames == 0 || frame >= frames || !LoadFromMemory(data, bytes)) {
        return false;
    }
    const int32_t frameWidth = m_width / static_cast<int32_t>(frames);
    if (frameWidth <= 0) {
        return false;
    }
    HDC screen = GetDC(nullptr);
    if (!screen) {
        return false;
    }
    HDC sourceDc = CreateCompatibleDC(screen);
    HDC targetDc = CreateCompatibleDC(screen);
    HBITMAP target = CreateCompatibleBitmap(screen, frameWidth, m_height);
    ReleaseDC(nullptr, screen);
    if (!sourceDc || !targetDc || !target) {
        if (sourceDc) DeleteDC(sourceDc);
        if (targetDc) DeleteDC(targetDc);
        if (target) DeleteObject(target);
        return false;
    }
    HGDIOBJ oldSource = SelectObject(sourceDc, m_bitmap);
    HGDIOBJ oldTarget = SelectObject(targetDc, target);
    const BOOL ok = BitBlt(targetDc, 0, 0, frameWidth, m_height, sourceDc,
                           static_cast<int>(frame) * frameWidth, 0, SRCCOPY);
    SelectObject(sourceDc, oldSource);
    SelectObject(targetDc, oldTarget);
    DeleteDC(sourceDc);
    DeleteDC(targetDc);
    if (!ok) {
        DeleteObject(target);
        return false;
    }
    DeleteObject(m_bitmap);
    m_bitmap = target;
    m_width = frameWidth;
    m_bpp = 32;
    m_pixels.clear();
    return true;
}

bool CDIB::LoadVerticalFrameFromMemory(const void* data, size_t bytes, uint32_t frame, uint32_t frames) {
    if (frames == 0 || frame >= frames || !LoadFromMemory(data, bytes)) {
        return false;
    }
    const int32_t frameHeight = m_height / static_cast<int32_t>(frames);
    if (frameHeight <= 0) {
        return false;
    }
    HDC screen = GetDC(nullptr);
    if (!screen) {
        return false;
    }
    HDC sourceDc = CreateCompatibleDC(screen);
    HDC targetDc = CreateCompatibleDC(screen);
    HBITMAP target = CreateCompatibleBitmap(screen, m_width, frameHeight);
    ReleaseDC(nullptr, screen);
    if (!sourceDc || !targetDc || !target) {
        if (sourceDc) DeleteDC(sourceDc);
        if (targetDc) DeleteDC(targetDc);
        if (target) DeleteObject(target);
        return false;
    }
    HGDIOBJ oldSource = SelectObject(sourceDc, m_bitmap);
    HGDIOBJ oldTarget = SelectObject(targetDc, target);
    const BOOL ok = BitBlt(targetDc, 0, 0, m_width, frameHeight, sourceDc,
                           0, static_cast<int>(frame) * frameHeight, SRCCOPY);
    SelectObject(sourceDc, oldSource);
    SelectObject(targetDc, oldTarget);
    DeleteDC(sourceDc);
    DeleteDC(targetDc);
    if (!ok) {
        DeleteObject(target);
        return false;
    }
    DeleteObject(m_bitmap);
    m_bitmap = target;
    m_height = frameHeight;
    m_bpp = 32;
    m_pixels.clear();
    return true;
}

bool CDIB::Crop(int32_t x, int32_t y, int32_t width, int32_t height) {
    if (!m_bitmap || width <= 0 || height <= 0 || x < 0 || y < 0 ||
        x + width > m_width || y + height > m_height) {
        return false;
    }
    HDC screen = GetDC(nullptr);
    if (!screen) {
        return false;
    }
    HDC sourceDc = CreateCompatibleDC(screen);
    HDC targetDc = CreateCompatibleDC(screen);
    HBITMAP target = CreateCompatibleBitmap(screen, width, height);
    ReleaseDC(nullptr, screen);
    if (!sourceDc || !targetDc || !target) {
        if (sourceDc) DeleteDC(sourceDc);
        if (targetDc) DeleteDC(targetDc);
        if (target) DeleteObject(target);
        return false;
    }
    HGDIOBJ oldSource = SelectObject(sourceDc, m_bitmap);
    HGDIOBJ oldTarget = SelectObject(targetDc, target);
    const BOOL ok = BitBlt(targetDc, 0, 0, width, height, sourceDc, x, y, SRCCOPY);
    SelectObject(sourceDc, oldSource);
    SelectObject(targetDc, oldTarget);
    DeleteDC(sourceDc);
    DeleteDC(targetDc);
    if (!ok) {
        DeleteObject(target);
        return false;
    }
    DeleteObject(m_bitmap);
    m_bitmap = target;
    m_width = width;
    m_height = height;
    m_bpp = 32;
    m_pixels.clear();
    return true;
}

bool CDIB::Load(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return CreateFallback();
    }
    std::string bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    std::vector<std::byte> data(bytes.size());
    std::memcpy(data.data(), bytes.data(), bytes.size());
    if (!LoadFromMemory(data.data(), data.size())) {
        return CreateFallback();
    }
    return true;
}

bool CDIB::CreateFallback(int32_t width, int32_t height) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    const size_t rowBytes = (static_cast<size_t>(width) + 3u) & ~size_t{3};
    const size_t pixelBytes = rowBytes * static_cast<size_t>(height);
    const uint32_t paletteBytes = 256u * sizeof(RGBQUAD);
    const uint32_t fileSize = static_cast<uint32_t>(sizeof(BitmapFileHeader) +
        sizeof(BitmapInfoHeader) + paletteBytes + pixelBytes);

    std::vector<std::byte> raw(fileSize, std::byte{0});
    auto* bytes = raw.data();

    const auto writeU16 = [bytes](size_t off, uint16_t v) { std::memcpy(bytes + off, &v, sizeof(v)); };
    const auto writeU32 = [bytes](size_t off, uint32_t v) { std::memcpy(bytes + off, &v, sizeof(v)); };
    const auto writeI32 = [bytes](size_t off, int32_t v) { std::memcpy(bytes + off, &v, sizeof(v)); };

    writeU16(0, 0x4D42);
    writeU32(2, fileSize);
    writeU32(10, static_cast<uint32_t>(sizeof(BitmapFileHeader) + sizeof(BitmapInfoHeader) + paletteBytes));
    writeU32(14, sizeof(BitmapInfoHeader));
    writeI32(18, width);
    writeI32(22, height);
    writeU16(26, 1);
    writeU16(28, 8);
    writeU32(34, static_cast<uint32_t>(pixelBytes));

    auto* palette = reinterpret_cast<RGBQUAD*>(bytes + sizeof(BitmapFileHeader) + sizeof(BitmapInfoHeader));
    for (uint32_t i = 0; i < 256; ++i) {
        palette[i].rgbBlue = static_cast<BYTE>(i);
        palette[i].rgbGreen = static_cast<BYTE>(i);
        palette[i].rgbRed = static_cast<BYTE>(i);
    }
    return LoadFromMemory(raw.data(), raw.size());
}

bool CDIB::Draw(HDC dc, int32_t x, int32_t y, int32_t width, int32_t height) const {
    if (!dc || !m_bitmap) {
        return false;
    }
    HDC mem = CreateCompatibleDC(dc);
    if (!mem) {
        return false;
    }
    HGDIOBJ old = SelectObject(mem, m_bitmap);
    const BOOL ok = StretchBlt(dc, x, y, width, height, mem, 0, 0, m_width, m_height, SRCCOPY);
    SelectObject(mem, old);
    DeleteDC(mem);
    return ok != FALSE;
}
