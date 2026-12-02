namespace LauncherStudio.Models;

public enum PreviewPage {
    Main,
    Download,
    Division,
}

/// <summary>
/// Pixel-true mock of the launcher window, painted from a
/// <see cref="LayoutDocument"/>: objects render in page order — backgrounds
/// and images stretch their asset (or a cropped source region) into the rect,
/// buttons draw frame 0 stretched into the rect, gauges paint a black cell
/// with the gauge asset stretched to the filled percentage. A rect equal to
/// the asset size makes every stretch an identity blit, which is what keeps
/// the native template pixel-exact. Captions are native text draws and are
/// not part of the render.
/// </summary>
public static class LauncherRenderer {

    /// <summary>Paints one page of the document onto a BGRA canvas.</summary>
    public static byte[] Render(IReadOnlyDictionary<string, byte[]> assets,
                                LayoutDocument document, string pageName,
                                int variant, int percent) {
        var canvas = new byte[document.CanvasWidth * document.CanvasHeight * 4];
        foreach (var obj in document.Page(pageName)) {
            if (obj.Visible && obj.Asset.Length > 0) {
                Paint(canvas, assets, obj, variant, percent,
                      document.CanvasWidth, document.CanvasHeight);
            }
        }
        return canvas;
    }

    /// <summary>Legacy page API: the native template arrangement.</summary>
    public static byte[] Render(IReadOnlyDictionary<string, byte[]> assets,
                                int variant, PreviewPage page, int percent) {
        var pageName = page switch {
            PreviewPage.Download => LayoutDocument.DownloadPage,
            PreviewPage.Division => LayoutDocument.DivisionPage,
            _ => LayoutDocument.MainPage,
        };
        return Render(assets, LayoutDocument.Native(), pageName, variant, percent);
    }

    private static void Paint(byte[] canvas, IReadOnlyDictionary<string, byte[]> assets,
                              LayoutObject obj, int variant, int percent,
                              int canvasWidth, int canvasHeight) {
        var name = obj.Asset.Replace("{v}", variant.ToString());
        if (!assets.TryGetValue(name, out var bytes) || bytes == null) {
            throw new InvalidOperationException($"the render needs {name}");
        }
        var image = BmpImage.Decode(bytes);
        switch (obj.Kind) {
            case ObjectKind.Button: {
                var frame = FrameStrip.Slice(image, 0, Math.Max(1, obj.Frames),
                                             obj.Direction);
                StretchBgra(canvas, frame.DecodeToBgra(), frame.Width, frame.Height,
                            obj.X, obj.Y, obj.Width, obj.Height,
                            canvasWidth, canvasHeight);
                break;
            }
            case ObjectKind.Gauge: {
                FillRect(canvas, obj.X, obj.Y, obj.Width, obj.Height, 0, 0, 0,
                         canvasWidth, canvasHeight);
                int filled = obj.Width * Math.Clamp(percent, 0, 100) / 100;
                if (filled > 0) {
                    StretchBgra(canvas, image.DecodeToBgra(), image.Width, image.Height,
                                obj.X, obj.Y, filled, obj.Height,
                                canvasWidth, canvasHeight);
                }
                break;
            }
            case ObjectKind.Image when obj.HasSource:
                StretchRegion(canvas, image, obj, canvasWidth, canvasHeight);
                break;
            default:
                StretchBgra(canvas, image.DecodeToBgra(), image.Width, image.Height,
                            obj.X, obj.Y, obj.Width, obj.Height,
                            canvasWidth, canvasHeight);
                break;
        }
    }

    /// <summary>Nearest-neighbour stretch into the rect; identity when the
    /// sizes match, which is the native-template case.</summary>
    private static void StretchBgra(byte[] canvas, byte[] pixels,
                                    int sourceWidth, int sourceHeight,
                                    int x, int y, int width, int height,
                                    int canvasWidth, int canvasHeight) {
        width = Math.Max(1, width);
        height = Math.Max(1, height);
        for (int row = 0; row < height; row++) {
            int canvasY = y + row;
            if (canvasY < 0 || canvasY >= canvasHeight) {
                continue;
            }
            int sourceY = Math.Min(sourceHeight - 1, row * sourceHeight / height);
            int target = (canvasY * canvasWidth + x) * 4;
            for (int column = 0; column < width; column++) {
                int canvasX = x + column;
                if (canvasX < 0 || canvasX >= canvasWidth) {
                    continue;
                }
                int sourceX = Math.Min(sourceWidth - 1, column * sourceWidth / width);
                int source = (sourceY * sourceWidth + sourceX) * 4;
                canvas[target + column * 4] = pixels[source];
                canvas[target + column * 4 + 1] = pixels[source + 1];
                canvas[target + column * 4 + 2] = pixels[source + 2];
                canvas[target + column * 4 + 3] = 255;
            }
        }
    }

    /// <summary>Crops the object's source rect out of the asset, then stretches
    /// it into the rect (the division rows borrow background slices).</summary>
    private static void StretchRegion(byte[] canvas, BmpImage image, LayoutObject obj,
                                      int canvasWidth, int canvasHeight) {
        int sx = Math.Max(0, obj.SourceX ?? 0);
        int sy = Math.Max(0, obj.SourceY ?? 0);
        int sw = Math.Min(obj.SourceWidth ?? 0, image.Width - sx);
        int sh = Math.Min(obj.SourceHeight ?? 0, image.Height - sy);
        if (sw <= 0 || sh <= 0) {
            return;
        }
        var pixels = image.DecodeToBgra();
        var crop = new byte[sw * sh * 4];
        for (int row = 0; row < sh; row++) {
            int source = ((sy + row) * image.Width + sx) * 4;
            Buffer.BlockCopy(pixels, source, crop, row * sw * 4, sw * 4);
        }
        StretchBgra(canvas, crop, sw, sh, obj.X, obj.Y, obj.Width, obj.Height,
                    canvasWidth, canvasHeight);
    }

    private static void FillRect(byte[] canvas, int x, int y, int width, int height,
                                 byte blue, byte green, byte red,
                                 int canvasWidth, int canvasHeight) {
        for (int row = 0; row < height; row++) {
            int canvasY = y + row;
            if (canvasY < 0 || canvasY >= canvasHeight) {
                continue;
            }
            int target = (canvasY * canvasWidth + x) * 4;
            for (int column = 0; column < width; column++) {
                int canvasX = x + column;
                if (canvasX < 0 || canvasX >= canvasWidth) {
                    continue;
                }
                canvas[target + column * 4] = blue;
                canvas[target + column * 4 + 1] = green;
                canvas[target + column * 4 + 2] = red;
                canvas[target + column * 4 + 3] = 255;
            }
        }
    }
}
