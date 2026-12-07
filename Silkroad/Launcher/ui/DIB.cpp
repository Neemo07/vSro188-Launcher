// Native File: Silkroad/Launcher/ui/DIB.cpp
// VAs: 0x0043E1C0 (scalar deleting dtor), 0x00439C50 (fallback synth),
//      0x00444480 (CDIB::Load), 0x004443F0 (copy).

#include "DIB.h"

#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>

namespace {

using Microsoft::WRL::ComPtr;

// WIC needs COM on the thread that decodes. The launcher never initializes it,
// so do it once and keep the apartment alive for the process lifetime.
void EnsureComInitialized() noexcept {
    static const HRESULT kComResult = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    (void)kComResult;
}

bool IsPngSignature(const std::byte* raw, size_t bytes) noexcept {
    static constexpr unsigned char kSignature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    return bytes >= sizeof(kSignature) && std::memcmp(raw, kSignature, sizeof(kSignature)) == 0;
}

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
      m_bpp(other.m_bpp), m_hasAlpha(other.m_hasAlpha), m_pixels(std::move(other.m_pixels)) {
    other.m_bitmap = nullptr;
    other.m_hasAlpha = false;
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
    m_hasAlpha = other.m_hasAlpha;
    m_pixels = std::move(other.m_pixels);
    other.m_bitmap = nullptr;
    other.m_hasAlpha = false;
    return *this;
}

CDIB::~CDIB() {
    if (m_bitmap) {
        DeleteObject(m_bitmap);
        m_bitmap = nullptr;
    }
}

bool CDIB::LoadFromMemory(const void* data, size_t bytes) {
    if (!data || bytes < 8) {
        return false;
    }
    const auto* raw = static_cast<const std::byte*>(data);
    if (IsPngSignature(raw, bytes)) {
        return LoadPngFromMemory(data, bytes);
    }
    if (bytes < sizeof(BitmapFileHeader) + sizeof(BitmapInfoHeader) || ReadU16(raw) != 0x4D42) {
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

    std::vector<std::byte> pixels(raw + pixelOffset, raw + pixelOffset + needed);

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
    std::memcpy(bits, pixels.data(), needed);
    if (m_bitmap) {
        DeleteObject(m_bitmap);
    }
    m_bitmap = bitmap;
    m_pixels = std::move(pixels);
    m_width = width;
    m_height = height;
    m_bpp = bpp;
    m_hasAlpha = false;
    return true;
}

bool CDIB::LoadPngFromMemory(const void* data, size_t bytes) {
    if (!data || bytes > static_cast<size_t>(MAXDWORD)) {
        return false;
    }
    EnsureComInitialized();

    ComPtr<IWICImagingFactory> factory;
    HRESULT hr = ::CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(factory.GetAddressOf()));
    if (FAILED(hr)) {
        return false;
    }

    ComPtr<IWICStream> stream;
    hr = factory->CreateStream(stream.GetAddressOf());
    if (SUCCEEDED(hr)) {
        hr = stream->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<void*>(data)),
                                          static_cast<DWORD>(bytes));
    }

    ComPtr<IWICBitmapDecoder> decoder;
    if (SUCCEEDED(hr)) {
        hr = factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad,
                                              decoder.GetAddressOf());
    }

    ComPtr<IWICBitmapFrameDecode> frame;
    if (SUCCEEDED(hr)) {
        hr = decoder->GetFrame(0, frame.GetAddressOf());
    }

    // PBGRA is premultiplied BGRA, exactly what AlphaBlend with AC_SRC_ALPHA
    // expects. The format converter also expands palettes and 24-bit PNGs.
    ComPtr<IWICFormatConverter> converter;
    if (SUCCEEDED(hr)) {
        hr = factory->CreateFormatConverter(converter.GetAddressOf());
    }
    if (SUCCEEDED(hr)) {
        hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA,
                                   WICBitmapDitherTypeNone, nullptr, 0.0,
                                   WICBitmapPaletteTypeCustom);
    }

    UINT width = 0;
    UINT height = 0;
    if (SUCCEEDED(hr)) {
        hr = converter->GetSize(&width, &height);
    }
    if (FAILED(hr) || width == 0 || height == 0 ||
        width > static_cast<UINT>(INT32_MAX) || height > static_cast<UINT>(INT32_MAX)) {
        return false;
    }

    const size_t stride = static_cast<size_t>(width) * 4u;
    const size_t bufferSize = stride * static_cast<size_t>(height);
    if (bufferSize > static_cast<size_t>(MAXDWORD)) {
        return false;
    }
    std::vector<std::byte> pixels(bufferSize);
    hr = converter->CopyPixels(nullptr, static_cast<UINT>(stride), static_cast<UINT>(bufferSize),
                               reinterpret_cast<BYTE*>(pixels.data()));
    if (FAILED(hr)) {
        return false;
    }
    return AssignBgra(static_cast<int32_t>(width), static_cast<int32_t>(height), std::move(pixels));
}

bool CDIB::AssignBgra(int32_t width, int32_t height, std::vector<std::byte> pixels) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    const size_t expected = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    if (pixels.size() != expected) {
        return false;
    }

    // Top-down so row y starts at pixel offset y * width; the PNG decoder and
    // every CPU-side slice use the same layout.
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap || !bits) {
        if (bitmap) {
            DeleteObject(bitmap);
        }
        return false;
    }
    std::memcpy(bits, pixels.data(), pixels.size());
    if (m_bitmap) {
        DeleteObject(m_bitmap);
    }
    m_bitmap = bitmap;
    m_pixels = std::move(pixels);
    m_width = width;
    m_height = height;
    m_bpp = 32;
    m_hasAlpha = true;
    return true;
}

bool CDIB::ExtractRegion(int32_t x, int32_t y, int32_t width, int32_t height) {
    if (!m_hasAlpha || width <= 0 || height <= 0 || x < 0 || y < 0 ||
        x + width > m_width || y + height > m_height) {
        return false;
    }
    const size_t sourceStride = static_cast<size_t>(m_width) * 4u;
    const size_t targetStride = static_cast<size_t>(width) * 4u;
    if (m_pixels.size() != sourceStride * static_cast<size_t>(m_height)) {
        return false;
    }
    std::vector<std::byte> pixels(targetStride * static_cast<size_t>(height));
    for (int32_t row = 0; row < height; ++row) {
        const std::byte* source = m_pixels.data() +
            static_cast<size_t>(y + row) * sourceStride + static_cast<size_t>(x) * 4u;
        std::byte* target = pixels.data() + static_cast<size_t>(row) * targetStride;
        std::memcpy(target, source, targetStride);
    }
    return AssignBgra(width, height, std::move(pixels));
}

bool CDIB::LoadFrameFromMemory(const void* data, size_t bytes, uint32_t frame, uint32_t frames) {
    if (frames == 0 || frame >= frames || !LoadFromMemory(data, bytes)) {
        return false;
    }
    const int32_t frameWidth = m_width / static_cast<int32_t>(frames);
    if (frameWidth <= 0) {
        return false;
    }
    if (m_hasAlpha) {
        return ExtractRegion(frameWidth * static_cast<int32_t>(frame), 0, frameWidth, m_height);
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
    if (m_hasAlpha) {
        return ExtractRegion(0, frameHeight * static_cast<int32_t>(frame), m_width, frameHeight);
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
    if (m_hasAlpha) {
        return ExtractRegion(x, y, width, height);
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
    return DrawPart(dc, x, y, width, height, 0, 0, m_width, m_height);
}

bool CDIB::DrawPart(HDC dc, int32_t x, int32_t y, int32_t width, int32_t height,
                    int32_t sourceX, int32_t sourceY, int32_t sourceWidth,
                    int32_t sourceHeight) const {
    if (!dc || !m_bitmap || width <= 0 || height <= 0 || sourceWidth <= 0 || sourceHeight <= 0) {
        return false;
    }
    HDC mem = CreateCompatibleDC(dc);
    if (!mem) {
        return false;
    }
    HGDIOBJ old = SelectObject(mem, m_bitmap);
    BOOL ok = FALSE;
    if (m_hasAlpha) {
        // Premultiplied PBGRA + AC_SRC_ALPHA is the one AlphaBlend form that
        // keeps soft edges instead of turning them into a colour fringe.
        const BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        ok = AlphaBlend(dc, x, y, width, height, mem, sourceX, sourceY, sourceWidth, sourceHeight,
                        blend);
    } else {
        // StretchBlt defaults to BLACKONWHITE, which averages *palette indices*
        // when it shrinks. Every launcher asset is 8bpp, so a scaled bitmap came
        // out as rainbow noise instead of a picture. HALFTONE maps through
        // colour space, which is also the right filter for photographs.
        const bool scaled = width != sourceWidth || height != sourceHeight;
        const bool paletted = m_bpp <= 8;
        int previousMode = 0;
        POINT previousOrigin{};
        if (paletted && scaled) {
            previousMode = SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, &previousOrigin);
        }
        ok = StretchBlt(dc, x, y, width, height, mem, sourceX, sourceY, sourceWidth, sourceHeight,
                        SRCCOPY);
        if (paletted && scaled) {
            SetBrushOrgEx(dc, previousOrigin.x, previousOrigin.y, nullptr);
            if (previousMode != 0) {
                SetStretchBltMode(dc, previousMode);
            }
        }
    }
    SelectObject(mem, old);
    DeleteDC(mem);
    return ok != FALSE;
}
