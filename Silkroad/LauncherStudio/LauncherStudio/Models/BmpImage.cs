using System.Buffers.Binary;

namespace LauncherStudio.Models;

/// <summary>Thrown for malformed or unsupported BMP payloads.</summary>
public sealed class BmpFormatException : FormatException {
    public BmpFormatException(string message) : base(message) {
    }
}

/// <summary>
/// Codec for the launcher's `.dat` assets: plain BMP files (BITMAPFILEHEADER +
/// BITMAPINFOHEADER plus an optional palette). The shipped assets are 8bpp
/// palettised or 24bpp, bottom-up, BI_RGB, and carry a small trailer the
/// original packer appended behind the pixels; the launcher ignores the
/// trailer but byte-exact round-trips must keep it.
/// </summary>
public sealed class BmpImage {
    private const int FileHeaderBytes = 14;
    private const int InfoHeaderBytes = 40;
    private const ushort BmSignature = 0x4D42;

    public int Width { get; }
    public int Height { get; }
    public int Bpp { get; }
    public int PaletteEntries { get; }
    public byte[] HeaderBytes { get; }
    public byte[] RawPixels { get; }
    public byte[] Trailer { get; }

    public int PixelOffset => HeaderBytes.Length;
    public int Stride => (Width * Bpp + 31) / 32 * 4;
    public bool IsBottomUp { get; }

    private BmpImage(int width, int height, int bpp, int paletteEntries,
                     bool bottomUp, byte[] header, byte[] pixels, byte[] trailer) {
        Width = width;
        Height = height;
        Bpp = bpp;
        PaletteEntries = paletteEntries;
        IsBottomUp = bottomUp;
        HeaderBytes = header;
        RawPixels = pixels;
        Trailer = trailer;
    }

    public static BmpImage Decode(byte[] data) {
        if (data.Length < FileHeaderBytes + InfoHeaderBytes) {
            throw new BmpFormatException("shorter than one file and info header");
        }
        if (BinaryPrimitives.ReadUInt16LittleEndian(data) != BmSignature) {
            throw new BmpFormatException("missing the BM signature");
        }
        int pixelOffset = (int)BinaryPrimitives.ReadUInt32LittleEndian(data.AsSpan(10));
        int infoSize = (int)BinaryPrimitives.ReadUInt32LittleEndian(data.AsSpan(14));
        if (infoSize < InfoHeaderBytes) {
            throw new BmpFormatException($"info header holds {infoSize} bytes");
        }
        int width = BinaryPrimitives.ReadInt32LittleEndian(data.AsSpan(18));
        int storedHeight = BinaryPrimitives.ReadInt32LittleEndian(data.AsSpan(22));
        ushort planes = BinaryPrimitives.ReadUInt16LittleEndian(data.AsSpan(26));
        ushort bpp = BinaryPrimitives.ReadUInt16LittleEndian(data.AsSpan(28));
        uint compression = BinaryPrimitives.ReadUInt32LittleEndian(data.AsSpan(30));
        if (width <= 0 || storedHeight == 0) {
            throw new BmpFormatException($"empty image {width}x{storedHeight}");
        }
        if (bpp is not (1 or 4 or 8 or 24 or 32)) {
            throw new BmpFormatException($"{bpp} bpp is not supported");
        }
        if (compression != 0) {
            throw new BmpFormatException($"compression {compression} is not BI_RGB");
        }
        if (planes != 1) {
            throw new BmpFormatException($"planes is {planes}, expected 1");
        }
        bool bottomUp = storedHeight > 0;
        int height = Math.Abs(storedHeight);
        int paletteEntries = 0;
        if (bpp <= 8) {
            uint clrUsed = BinaryPrimitives.ReadUInt32LittleEndian(data.AsSpan(46));
            paletteEntries = clrUsed != 0 ? (int)clrUsed : 1 << bpp;
        }
        int paletteBytes = paletteEntries * 4;
        if (pixelOffset != FileHeaderBytes + infoSize + paletteBytes) {
            throw new BmpFormatException(
                $"pixel offset {pixelOffset} does not match a {infoSize}-byte header " +
                $"and {paletteEntries} palette entries");
        }
        int stride = (width * bpp + 31) / 32 * 4;
        long needed = (long)stride * height;
        if (pixelOffset + needed > data.Length) {
            throw new BmpFormatException(
                $"pixels need {needed} bytes but only " +
                $"{data.Length - pixelOffset} follow the header");
        }
        var header = new byte[pixelOffset];
        Array.Copy(data, header, pixelOffset);
        var pixels = new byte[needed];
        Array.Copy(data, pixelOffset, pixels, 0, needed);
        var trailer = new byte[data.Length - pixelOffset - needed];
        Array.Copy(data, pixelOffset + needed, trailer, 0, trailer.Length);
        return new BmpImage(width, height, bpp, paletteEntries, bottomUp,
                            header, pixels, trailer);
    }

    /// <summary>Re-emit: header block, raw pixel rows, then the trailer.</summary>
    public byte[] Encode() {
        var outBytes = new byte[HeaderBytes.Length + RawPixels.Length + Trailer.Length];
        Array.Copy(HeaderBytes, outBytes, HeaderBytes.Length);
        Array.Copy(RawPixels, 0, outBytes, HeaderBytes.Length, RawPixels.Length);
        Array.Copy(Trailer, 0, outBytes, HeaderBytes.Length + RawPixels.Length,
                   Trailer.Length);
        return outBytes;
    }

    /// <summary>Decodes the pixels to top-down BGRA (one byte per channel).</summary>
    public byte[] DecodeToBgra() {
        var pixels = new byte[Width * Height * 4];
        var palette = PaletteEntries != 0 ? PaletteBytes() : null;
        int stride = Stride;
        for (int row = 0; row < Height; row++) {
            int sourceRow = IsBottomUp ? Height - 1 - row : row;
            int source = sourceRow * stride;
            int target = row * Width * 4;
            for (int column = 0; column < Width; column++) {
                switch (Bpp) {
                    case 8:
                        var index = RawPixels[source + column] * 4;
                        pixels[target] = palette![index];
                        pixels[target + 1] = palette[index + 1];
                        pixels[target + 2] = palette[index + 2];
                        pixels[target + 3] = 255;
                        break;
                    case 24:
                        pixels[target] = RawPixels[source + column * 3];
                        pixels[target + 1] = RawPixels[source + column * 3 + 1];
                        pixels[target + 2] = RawPixels[source + column * 3 + 2];
                        pixels[target + 3] = 255;
                        break;
                    case 32:
                        pixels[target] = RawPixels[source + column * 4];
                        pixels[target + 1] = RawPixels[source + column * 4 + 1];
                        pixels[target + 2] = RawPixels[source + column * 4 + 2];
                        pixels[target + 3] = RawPixels[source + column * 4 + 3];
                        break;
                    default:
                        throw new BmpFormatException(
                            $"{Bpp} bpp cannot be decoded to pixels in v1");
                }
                target += 4;
            }
        }
        return pixels;
    }

    private byte[] PaletteBytes() {
        var palette = new byte[PaletteEntries * 4];
        Array.Copy(HeaderBytes, FileHeaderBytes + InfoHeaderBytes, palette, 0,
                   palette.Length);
        return palette;
    }

    /// <summary>
    /// Builds an image from top-down BGRA pixels, writing the native layout
    /// (bottom-up, BI_RGB, palette indexed for 8 bpp). The 2-byte trailer the
    /// shipped packer appends is emitted as zeros.
    /// </summary>
    public static BmpImage FromBgra(int width, int height, int bpp,
                                    byte[]? palette, byte[] bgra) {
        if (bpp != 8 && bpp != 24 && bpp != 32) {
            throw new BmpFormatException($"{bpp} bpp cannot be written in v1");
        }
        if (bpp == 8 && (palette == null || palette.Length % 4 != 0)) {
            throw new BmpFormatException("8 bpp needs a palette of RGBQUAD entries");
        }
        int paletteEntries = bpp == 8 ? palette!.Length / 4 : 0;
        int stride = (width * bpp + 31) / 32 * 4;
        var pixels = new byte[stride * height];
        for (int row = 0; row < height; row++) {
            int sourceRow = height - 1 - row; // bottom-up on disk
            int source = sourceRow * width * 4;
            int target = row * stride;
            for (int column = 0; column < width; column++) {
                byte blue = bgra[source];
                byte green = bgra[source + 1];
                byte red = bgra[source + 2];
                switch (bpp) {
                    case 8:
                        pixels[target + column] = NearestPalette(palette!, blue, green, red);
                        break;
                    case 24:
                        pixels[target + column * 3] = blue;
                        pixels[target + column * 3 + 1] = green;
                        pixels[target + column * 3 + 2] = red;
                        break;
                    default:
                        pixels[target + column * 4] = blue;
                        pixels[target + column * 4 + 1] = green;
                        pixels[target + column * 4 + 2] = red;
                        pixels[target + column * 4 + 3] = bgra[source + 3];
                        break;
                }
                source += 4;
            }
        }
        return Build(width, height, bpp, palette, pixels, [0, 0]);
    }

    /// <summary>Crops a rectangle given in top-down coordinates.</summary>
    public BmpImage Crop(int x, int y, int width, int height) {
        if (x < 0 || y < 0 || width <= 0 || height <= 0 ||
            x + width > Width || y + height > Height) {
            throw new ArgumentOutOfRangeException(nameof(y),
                $"crop {x},{y} {width}x{height} leaves {Width}x{Height}");
        }
        int sourceStride = Stride;
        int targetStride = (width * Bpp + 31) / 32 * 4;
        var pixels = new byte[targetStride * height];
        for (int row = 0; row < height; row++) {
            // The crop must land in the new image's own memory order. A
            // bottom-up source stores top-down row t at Height-1-t, and the
            // new bottom-up image stores top-down row y+t at height-1-row,
            // which lands on source memory row Height-y-height+row.
            int sourceRow = IsBottomUp ? Height - y - height + row
                                       : y + height - 1 - row;
            Array.Copy(RawPixels, sourceRow * sourceStride + RowByteOffset(x),
                       pixels, row * targetStride, RowBytes(width));
        }
        return Build(width, height, Bpp, PaletteBytes(), pixels, (byte[])Trailer.Clone());
    }

    private int RowBytes(int columns) => (columns * Bpp + 7) / 8;
    private int RowByteOffset(int column) => column * Bpp / 8;

    private static byte NearestPalette(byte[] palette, byte blue, byte green, byte red) {
        int best = 0;
        int bestDistance = int.MaxValue;
        for (int entry = 0; entry < palette.Length; entry += 4) {
            int blueDistance = palette[entry] - blue;
            int greenDistance = palette[entry + 1] - green;
            int redDistance = palette[entry + 2] - red;
            int distance = blueDistance * blueDistance + greenDistance * greenDistance +
                           redDistance * redDistance;
            if (distance < bestDistance) {
                bestDistance = distance;
                best = entry / 4;
            }
        }
        return (byte)best;
    }

    private static BmpImage Build(int width, int height, int bpp, byte[]? palette,
                                  byte[] pixels, byte[] trailer) {
        int paletteBytes = palette?.Length ?? 0;
        int paletteEntries = paletteBytes / 4;
        int pixelOffset = FileHeaderBytes + InfoHeaderBytes + paletteBytes;
        int stride = (width * bpp + 31) / 32 * 4;
        var header = new byte[pixelOffset];
        BinaryPrimitives.WriteUInt16LittleEndian(header.AsSpan(0), BmSignature);
        BinaryPrimitives.WriteUInt32LittleEndian(header.AsSpan(2),
            (uint)(pixelOffset + pixels.Length + trailer.Length));
        BinaryPrimitives.WriteUInt32LittleEndian(header.AsSpan(10), (uint)pixelOffset);
        BinaryPrimitives.WriteUInt32LittleEndian(header.AsSpan(14), InfoHeaderBytes);
        BinaryPrimitives.WriteInt32LittleEndian(header.AsSpan(18), width);
        BinaryPrimitives.WriteInt32LittleEndian(header.AsSpan(22), height);
        BinaryPrimitives.WriteUInt16LittleEndian(header.AsSpan(26), 1);
        BinaryPrimitives.WriteUInt16LittleEndian(header.AsSpan(28), (ushort)bpp);
        BinaryPrimitives.WriteUInt32LittleEndian(header.AsSpan(30), 0);
        BinaryPrimitives.WriteUInt32LittleEndian(header.AsSpan(34),
            (uint)pixels.Length);
        BinaryPrimitives.WriteUInt32LittleEndian(header.AsSpan(46), (uint)paletteEntries);
        palette?.CopyTo(header, FileHeaderBytes + InfoHeaderBytes);
        return new BmpImage(width, height, bpp, paletteEntries, bottomUp: true,
                            header, pixels, trailer);
    }
}
