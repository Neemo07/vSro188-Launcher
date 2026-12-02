namespace LauncherStudio.Models;

public enum PreviewPage {
    Main,
    Download,
    Division,
}

/// <summary>
/// Pixel-true mock of the launcher window: a pure function from the asset
/// bytes to a 700x419 BGRA canvas, painted in the same order and at the same
/// rectangles as the reconstructed C++ launcher (background, button frames at
/// the ButtonRect rects, the download strip with its two gauge cells and the
/// patch plate, and the division window with its borrowed row slices).
/// Captions are native text draws and are not part of the v1 render.
/// </summary>
public static class LauncherRenderer {
    public const int CanvasWidth = 700;
    public const int CanvasHeight = 419;

    // CBSClientDlg::ButtonRect (BSClientDlg.cpp).
    private static readonly (string Asset, int X, int Y)[] MainButtons = [
        ("homepage", 540, 13),
        ("option.dat", 35, 348),
        ("guide.dat", 155, 348),
        ("movie.dat", 284, 348),
        ("exit.dat", 425, 348),
        ("start.dat", 526, 345),
    ];

    // Dialogs.cpp: download window spec 2 with gauge cells spec 7/8 relative
    // to it, and the patch plate at spec 3003 over the start button.
    private const int DownloadY = 376;
    private static readonly (int X, int Y, int Width, int Height)[] GaugeCells = [
        (6, 6, 688, 13),
        (6, 24, 688, 13),
    ];
    private const int PatchOverlayX = 526;
    private const int PatchOverlayY = 345;

    // CDivisionWindow: spec 9 window at (384,99); rows borrow bg slices
    // (list x 3, y 50, stride 24; source step 21); select plate at (15,5).
    private const int DivisionX = 384;
    private const int DivisionY = 99;
    private const int DivisionRows = 3;

    public static byte[] Render(IReadOnlyDictionary<string, byte[]> assets,
                                int variant, PreviewPage page, int percent) {
        var canvas = new byte[CanvasWidth * CanvasHeight * 4];
        Blit(canvas, Required(assets, $"bg_{variant}.dat"), 0, 0);

        foreach (var (asset, x, y) in MainButtons) {
            var name = asset == "homepage" ? $"homepage_{variant}.dat" : asset;
            if (page == PreviewPage.Download && asset == "start.dat") {
                continue; // sub_4351D0 hides START while patching
            }
            BlitFrame(canvas, Required(assets, name), name, x, y);
        }

        if (page == PreviewPage.Download) {
            Blit(canvas, Required(assets, "bitmap_g.dat"), 0, DownloadY);
            var gauge = Required(assets, "gauge.dat");
            foreach (var (x, y, width, height) in GaugeCells) {
                FillRect(canvas, x, DownloadY + y, width, height, 0, 0, 0);
                int filled = width * Math.Clamp(percent, 0, 100) / 100;
                if (filled > 0) {
                    StretchBlit(canvas, gauge, x, DownloadY + y, filled, height);
                }
            }
            Blit(canvas, Required(assets, "patch.dat"), PatchOverlayX, PatchOverlayY);
        }

        if (page == PreviewPage.Division) {
            var background = Required(assets, $"bg_division_{variant}.dat");
            Blit(canvas, background, DivisionX, DivisionY);
            for (int row = 0; row < DivisionRows; row++) {
                CopyRegion(canvas, background, DivisionX, DivisionY,
                           3, 50 + 21 * row, 252, 24, 3, 50 + 24 * row);
            }
            Blit(canvas, Required(assets, "division_select.dat"),
                 DivisionX + 15, DivisionY + 5);
        }

        return canvas;
    }

    private static byte[] Required(IReadOnlyDictionary<string, byte[]> assets,
                                   string name) {
        if (assets.TryGetValue(name, out var bytes) && bytes != null) {
            return bytes;
        }
        throw new InvalidOperationException($"the render needs {name}");
    }

    /// <summary>Draws frame 0 of an asset at its native rect position.</summary>
    private static void BlitFrame(byte[] canvas, byte[] assetBytes, string name,
                                  int x, int y) {
        var image = BmpImage.Decode(assetBytes);
        var (frames, direction) = FrameStrip.LayoutFor(name);
        var frame = FrameStrip.Slice(image, 0, Math.Max(1, frames), direction);
        BlitBgra(canvas, frame.DecodeToBgra(), frame.Width, frame.Height, x, y);
    }

    private static void Blit(byte[] canvas, byte[] assetBytes, int x, int y) {
        var image = BmpImage.Decode(assetBytes);
        BlitBgra(canvas, image.DecodeToBgra(), image.Width, image.Height, x, y);
    }

    private static void StretchBlit(byte[] canvas, byte[] assetBytes,
                                    int x, int y, int width, int height) {
        var image = BmpImage.Decode(assetBytes);
        var pixels = image.DecodeToBgra();
        var target = new byte[width * height * 4];
        for (int row = 0; row < height; row++) {
            int sourceY = Math.Min(image.Height - 1, row * image.Height / height);
            for (int column = 0; column < width; column++) {
                int sourceX = Math.Min(image.Width - 1, column * image.Width / width);
                int source = (sourceY * image.Width + sourceX) * 4;
                int targetPixel = (row * width + column) * 4;
                target[targetPixel] = pixels[source];
                target[targetPixel + 1] = pixels[source + 1];
                target[targetPixel + 2] = pixels[source + 2];
                target[targetPixel + 3] = pixels[source + 3];
            }
        }
        BlitBgra(canvas, target, width, height, x, y);
    }

    /// <summary>Copies a region the asset already painted elsewhere in the canvas
    /// back onto itself (the division rows borrow background slices).</summary>
    private static void CopyRegion(byte[] canvas, byte[] assetBytes,
                                   int assetX, int assetY,
                                   int sourceX, int sourceY, int width, int height,
                                   int targetX, int targetY) {
        var image = BmpImage.Decode(assetBytes);
        var pixels = image.DecodeToBgra();
        for (int row = 0; row < height; row++) {
            int source = (sourceY + row) * image.Width + sourceX;
            int target = ((assetY + targetY + row) * CanvasWidth +
                          (assetX + targetX)) * 4;
            for (int column = 0; column < width; column++) {
                int sourcePixel = (source + column) * 4;
                canvas[target + column * 4] = pixels[sourcePixel];
                canvas[target + column * 4 + 1] = pixels[sourcePixel + 1];
                canvas[target + column * 4 + 2] = pixels[sourcePixel + 2];
                canvas[target + column * 4 + 3] = 255;
            }
        }
    }

    private static void BlitBgra(byte[] canvas, byte[] pixels, int width, int height,
                                 int x, int y) {
        for (int row = 0; row < height; row++) {
            int canvasY = y + row;
            if (canvasY < 0 || canvasY >= CanvasHeight) {
                continue;
            }
            int target = (canvasY * CanvasWidth + x) * 4;
            int source = row * width * 4;
            int copy = Math.Min(width * 4, canvas.Length - target);
            if (copy > 0) {
                Array.Copy(pixels, source, canvas, target, copy);
            }
        }
    }

    private static void FillRect(byte[] canvas, int x, int y, int width, int height,
                                 byte blue, byte green, byte red) {
        for (int row = 0; row < height; row++) {
            int target = ((y + row) * CanvasWidth + x) * 4;
            for (int column = 0; column < width; column++) {
                canvas[target] = blue;
                canvas[target + 1] = green;
                canvas[target + 2] = red;
                canvas[target + 3] = 255;
                target += 4;
            }
        }
    }
}
