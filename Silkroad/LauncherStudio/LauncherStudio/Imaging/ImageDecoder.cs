using System.IO;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace LauncherStudio.Imaging;

/// <summary>A decoded image file as top-down BGRA pixels.</summary>
public sealed record DecodedImage(int Width, int Height, byte[] Bgra, bool HasAlpha);

/// <summary>
/// File decoder for imported images (PNG/BMP/JPEG/TIFF through WIC). Lives
/// outside Models because it uses WPF types; everything it returns is plain
/// bytes the Models layer can consume.
/// </summary>
public static class ImageDecoder {
    private static readonly HashSet<PixelFormat> AlphaFormats = new() {
        PixelFormats.Bgra32, PixelFormats.Pbgra32, PixelFormats.Rgba64,
        PixelFormats.Prgba64, PixelFormats.Rgba128Float, PixelFormats.Prgba128Float,
    };

    public static DecodedImage Load(string path) {
        using var stream = new FileStream(path, FileMode.Open, FileAccess.Read,
                                          FileShare.Read);
        var frame = BitmapFrame.Create(stream, BitmapCreateOptions.None,
                                       BitmapCacheOption.OnLoad);
        bool hasAlpha = AlphaFormats.Contains(frame.Format);
        BitmapSource source = hasAlpha && frame.Format == PixelFormats.Bgra32
            ? frame
            : new FormatConvertedBitmap(frame, PixelFormats.Bgra32, null, 0);
        int width = source.PixelWidth;
        int height = source.PixelHeight;
        if (width <= 0 || height <= 0) {
            throw new InvalidDataException($"{Path.GetFileName(path)} holds no pixels");
        }
        var pixels = new byte[width * height * 4];
        source.CopyPixels(pixels, width * 4, 0);
        return new DecodedImage(width, height, pixels, hasAlpha);
    }

    /// <summary>Writes BGRA pixels to a PNG file (used by tests and export).</summary>
    public static void SavePng(string path, int width, int height, byte[] bgra) {
        var encoder = new PngBitmapEncoder();
        var bitmap = BitmapSource.Create(width, height, 96, 96, PixelFormats.Bgra32,
                                         null, bgra, width * 4);
        encoder.Frames.Add(BitmapFrame.Create(bitmap));
        using var stream = new FileStream(path, FileMode.Create, FileAccess.Write);
        encoder.Save(stream);
    }
}
