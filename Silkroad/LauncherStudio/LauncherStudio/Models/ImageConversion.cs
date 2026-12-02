namespace LauncherStudio.Models;

/// <summary>How an imported image lands on the asset's native size.</summary>
public enum FitMode {
    /// <summary>Nearest-neighbor resample to the native size (crisp pixel art).</summary>
    Scale,
    /// <summary>Center-crop to the native aspect ratio, then scale to fill.</summary>
    Crop,
    /// <summary>Scale to fit inside the native size, pad the rest with black.</summary>
    Letterbox,
}

/// <summary>
/// Pure pixel conversion from an imported image to an asset's native size.
/// Inputs and outputs are top-down BGRA buffers. Scaling is nearest-neighbor
/// on purpose: launcher assets are pixel art and smoothing would blur them.
/// </summary>
public static class ImageConversion {
    public sealed record Result(byte[] Bgra, string? Warning);

    public static Result Convert(byte[] source, int sourceWidth, int sourceHeight,
                                  int targetWidth, int targetHeight, FitMode mode,
                                  bool sourceHasAlpha) {
        if (source.Length != sourceWidth * sourceHeight * 4) {
            throw new ArgumentException(
                $"pixel buffer holds {source.Length} bytes, expected " +
                $"{sourceWidth * sourceHeight * 4}");
        }
        string? warning = sourceHasAlpha
            ? "the image has an alpha channel; BMP assets have none, so it was dropped"
            : null;
        var converted = mode switch {
            FitMode.Scale => Scale(source, sourceWidth, sourceHeight,
                                   targetWidth, targetHeight),
            FitMode.Crop => Crop(source, sourceWidth, sourceHeight,
                                 targetWidth, targetHeight),
            FitMode.Letterbox => Letterbox(source, sourceWidth, sourceHeight,
                                           targetWidth, targetHeight),
            _ => throw new ArgumentOutOfRangeException(nameof(mode)),
        };
        return new Result(converted, warning);
    }

    private static byte[] Scale(byte[] source, int sourceWidth, int sourceHeight,
                                int targetWidth, int targetHeight) {
        var target = new byte[targetWidth * targetHeight * 4];
        for (int y = 0; y < targetHeight; y++) {
            int sourceY = Math.Min(sourceHeight - 1, y * sourceHeight / targetHeight);
            int sourceRow = sourceY * sourceWidth * 4;
            int targetRow = y * targetWidth * 4;
            for (int x = 0; x < targetWidth; x++) {
                int sourceX = Math.Min(sourceWidth - 1, x * sourceWidth / targetWidth);
                int sourcePixel = sourceRow + sourceX * 4;
                int targetPixel = targetRow + x * 4;
                target[targetPixel] = source[sourcePixel];
                target[targetPixel + 1] = source[sourcePixel + 1];
                target[targetPixel + 2] = source[sourcePixel + 2];
                target[targetPixel + 3] = source[sourcePixel + 3];
            }
        }
        return target;
    }

    private static byte[] Crop(byte[] source, int sourceWidth, int sourceHeight,
                               int targetWidth, int targetHeight) {
        // Largest centered region with the target aspect ratio.
        long sourceRatio = (long)sourceWidth * targetHeight;
        long targetRatio = (long)targetWidth * sourceHeight;
        int cropWidth = sourceRatio > targetRatio
            ? (int)((long)sourceHeight * targetWidth / targetHeight)
            : sourceWidth;
        int cropHeight = sourceRatio > targetRatio
            ? sourceHeight
            : (int)((long)sourceWidth * targetHeight / targetWidth);
        int offsetX = (sourceWidth - cropWidth) / 2;
        int offsetY = (sourceHeight - cropHeight) / 2;
        var region = new byte[cropWidth * cropHeight * 4];
        for (int y = 0; y < cropHeight; y++) {
            Array.Copy(source, ((y + offsetY) * sourceWidth + offsetX) * 4,
                       region, y * cropWidth * 4, cropWidth * 4);
        }
        return Scale(region, cropWidth, cropHeight, targetWidth, targetHeight);
    }

    private static byte[] Letterbox(byte[] source, int sourceWidth, int sourceHeight,
                                    int targetWidth, int targetHeight) {
        var target = new byte[targetWidth * targetHeight * 4];
        int scaledWidth = sourceWidth * targetHeight / sourceHeight;
        int scaledHeight = targetHeight;
        if (scaledWidth > targetWidth) {
            scaledWidth = targetWidth;
            scaledHeight = sourceHeight * targetWidth / sourceWidth;
        }
        int offsetX = (targetWidth - scaledWidth) / 2;
        int offsetY = (targetHeight - scaledHeight) / 2;
        var scaled = Scale(source, sourceWidth, sourceHeight, scaledWidth, scaledHeight);
        for (int y = 0; y < scaledHeight; y++) {
            Array.Copy(scaled, y * scaledWidth * 4,
                       target, ((y + offsetY) * targetWidth + offsetX) * 4,
                       scaledWidth * 4);
        }
        return target;
    }
}
