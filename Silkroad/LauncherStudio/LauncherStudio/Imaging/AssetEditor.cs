using LauncherStudio.Models;

namespace LauncherStudio.Imaging;

/// <summary>
/// Turns an imported image into the packed BMP form of an asset slot: convert
/// to the native strip size with the chosen fit, then encode with the asset's
/// own bpp and palette so the launcher reads it unchanged.
/// </summary>
public static class AssetEditor {
    public sealed record EditResult(byte[] Bytes, string? Warning);

    public static EditResult Apply(AssetEntry entry, DecodedImage image, FitMode fit) {
        if (entry.Width <= 0 || entry.Height <= 0) {
            throw new InvalidOperationException(
                $"{entry.Info.Name} has no native size (the archive does not hold it)");
        }
        if (entry.Bpp == 8 && entry.Bytes == null) {
            throw new InvalidOperationException(
                $"{entry.Info.Name} is 8bpp but the archive holds no original to " +
                "take the palette from");
        }
        var conversion = ImageConversion.Convert(image.Bgra, image.Width, image.Height,
                                                 entry.Width, entry.Height, fit,
                                                 image.HasAlpha);
        byte[]? palette = null;
        if (entry.Bpp == 8) {
            var original = BmpImage.Decode(entry.Bytes!);
            palette = PaletteBytes(original);
        }
        var packed = BmpImage.FromBgra(entry.Width, entry.Height, entry.Bpp,
                                       palette, conversion.Bgra);
        return new EditResult(packed.Encode(), conversion.Warning);
    }

    private static byte[] PaletteBytes(BmpImage image) {
        // Palette bytes live between the info header and the pixel offset.
        var palette = new byte[image.PixelOffset - 54];
        Array.Copy(image.HeaderBytes, 54, palette, 0, palette.Length);
        return palette;
    }

    /// <summary>Slices one frame of an asset's current bytes for display.</summary>
    public static byte[]? FrameBytes(AssetEntry entry, int frame) {
        var bytes = entry.CurrentBytes;
        if (bytes == null || entry.Info.Frames <= 1) {
            return bytes;
        }
        var image = BmpImage.Decode(bytes);
        return FrameStrip.Slice(image, frame, entry.Info.Frames,
                                entry.Info.Direction).Encode();
    }
}
