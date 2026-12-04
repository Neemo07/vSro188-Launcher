// Studio self-test: BMP codec golden vectors, frame slicing, conversion, the
// import/project/editor pipeline, and a throwaway-archive round-trip through
// the shipped GFXFileManager.dll.

using System.IO;
using System.Text;
using LauncherStudio.Imaging;
using LauncherStudio.Interop;
using LauncherStudio.Models;
using LauncherStudio.ViewModels;

namespace StudioSelftest;

internal static class Program {
    private static int _failures;

    private static void Check(bool condition, string what) {
        if (condition) {
            return;
        }
        _failures++;
        Console.WriteLine($"FAIL {what}");
    }

    private static byte[] FromHex(string hex) {
        var bytes = new byte[hex.Length / 2];
        for (int index = 0; index < bytes.Length; index++) {
            bytes[index] = Convert.ToByte(hex.Substring(index * 2, 2), 16);
        }
        return bytes;
    }

    [STAThread]
    private static void Main() {
        Console.WriteLine("studio selftest");
        Console.WriteLine(" golden round-trip");
        TestGoldenRoundTrip();
        Console.WriteLine(" malformed input");
        TestMalformed();
        Console.WriteLine(" frame slicing");
        TestSlicing();
        Console.WriteLine(" conversion");
        TestConversion();
        Console.WriteLine(" import conversion matrix");
        TestConversionMatrix();
        Console.WriteLine(" image files");
        TestImageFiles();
        Console.WriteLine(" project files");
        TestProject();
        Console.WriteLine(" editor pipeline");
        TestEditorPipeline();
        Console.WriteLine(" render mock");
        TestRender();
        Console.WriteLine(" layout editing");
        TestLayout();
        Console.WriteLine(" pack and restore");
        TestPack();
        Console.WriteLine(" archive round-trip");
        TestArchive();
        if (_failures != 0) {
            Console.WriteLine($"failures={_failures}");
            Environment.Exit(1);
        }
        Console.WriteLine("all ok");
    }

    private static void TestGoldenRoundTrip() {
        foreach (var (name, hex) in new (string, string)[] {
            ("division_select.dat", GoldenAssets.division_select_dat),
            ("scroll_move.dat", GoldenAssets.scroll_move_dat),
            ("soundbox.dat", GoldenAssets.soundbox_dat),
            ("window_close.dat", GoldenAssets.window_close_dat),
        }) {
            var golden = FromHex(hex);
            var image = BmpImage.Decode(golden);
            Check(image.Encode().SequenceEqual(golden), $"{name} encode is not byte-exact");
            Check(image.Trailer.Length == 2, $"{name} trailer is {image.Trailer.Length} bytes");
            Check(image.DecodeToBgra().Length == image.Width * image.Height * 4,
                  $"{name} BGRA size");
        }

        var select = BmpImage.Decode(FromHex(GoldenAssets.division_select_dat));
        Check(select.Width == 15 && select.Height == 15 && select.Bpp == 8,
              $"division_select is {select.Width}x{select.Height} {select.Bpp}bpp");
        Check(select.PaletteEntries == 190,
              $"division_select palette holds {select.PaletteEntries} entries");
        var close = BmpImage.Decode(FromHex(GoldenAssets.window_close_dat));
        Check(close.Width == 54 && close.Height == 21 && close.Bpp == 24,
              $"window_close is {close.Width}x{close.Height} {close.Bpp}bpp");
    }

    private static void TestMalformed() {
        var golden = FromHex(GoldenAssets.soundbox_dat);
        Rejects("not a BMP", [0x00, 0x00, 0x00, 0x00]);
        Rejects("truncated pixels", golden.Take(golden.Length - 8).ToArray());
        Rejects("impossible pixel offset", Patch(golden, 10, 0xFFFFFFu));
        Rejects("compressed", Patch(golden, 30, 1u));
        Rejects("bad planes", Patch(golden, 26, 0u));
        Rejects("bad bpp", Patch(golden, 28, 3u));
    }

    private static void Rejects(string what, byte[] payload) {
        try {
            BmpImage.Decode(payload);
            Check(false, $"decode accepted {what}");
        } catch (BmpFormatException) {
            // expected
        }
    }

    private static byte[] Patch(byte[] data, int offset, uint value) {
        var copy = (byte[])data.Clone();
        copy[offset] = (byte)value;
        copy[offset + 1] = (byte)(value >> 8);
        copy[offset + 2] = (byte)(value >> 16);
        copy[offset + 3] = (byte)(value >> 24);
        return copy;
    }

    private static void CheckEqual(byte[] actual, byte[] expected, string what) {
        if (actual.AsSpan().SequenceEqual(expected.AsSpan())) {
            return;
        }
        for (int index = 0; index < Math.Min(actual.Length, expected.Length); index++) {
            if (actual[index] != expected[index]) {
                Console.WriteLine(
                    $"     first difference at {index}: actual {actual[index]}, " +
                    $"expected {expected[index]}");
                break;
            }
        }
        Check(false, what);
    }

    private static void TestSlicing() {
        var soundbox = BmpImage.Decode(FromHex(GoldenAssets.soundbox_dat));
        var frame0 = FrameStrip.Slice(soundbox, 0, 2, StripDirection.Horizontal);
        var frame1 = FrameStrip.Slice(soundbox, 1, 2, StripDirection.Horizontal);
        Check(frame0.Width == 20 && frame0.Height == 20, $"frame0 is {frame0.Width}x{frame0.Height}");
        Check(frame1.Width == 20 && frame1.Height == 20, $"frame1 is {frame1.Width}x{frame1.Height}");

        var source = soundbox.DecodeToBgra();
        var frame0Pixels = frame0.DecodeToBgra();
        var frame1Pixels = frame1.DecodeToBgra();
        CheckEqual(frame0Pixels.Take(20 * 4).ToArray(),
                   source.Take(20 * 4).ToArray(),
                   "frame 0 pixels differ from the source's left half");
        CheckEqual(frame1Pixels.Take(20 * 4).ToArray(),
                   source.Skip(20 * 4).Take(20 * 4).ToArray(),
                   "frame 1 pixels differ from the source's right half");

        // A synthesized vertical strip: three 8x4 frames stacked top to bottom.
        var bgra = new byte[8 * 12 * 4];
        for (int frame = 0; frame < 3; frame++) {
            for (int pixel = 0; pixel < 8 * 4; pixel++) {
                bgra[(frame * 8 * 4 + pixel) * 4] = (byte)(frame * 40);
                bgra[(frame * 8 * 4 + pixel) * 4 + 1] = (byte)(frame * 40);
                bgra[(frame * 8 * 4 + pixel) * 4 + 2] = (byte)(frame * 40);
                bgra[(frame * 8 * 4 + pixel) * 4 + 3] = 255;
            }
        }
        var strip = BmpImage.FromBgra(8, 12, 24, null, bgra);
        for (int frame = 0; frame < 3; frame++) {
            var slice = FrameStrip.Slice(strip, frame, 3, StripDirection.Vertical);
            Check(slice.Width == 8 && slice.Height == 4,
                  $"vertical frame {frame} is {slice.Width}x{slice.Height}");
            var pixels = slice.DecodeToBgra();
            Check(pixels[0] == frame * 40 && pixels[2] == frame * 40,
                  $"vertical frame {frame} holds the wrong shade");
        }

        try {
            FrameStrip.Slice(soundbox, 0, 3, StripDirection.Horizontal);
            Check(false, "slicing accepted an uneven frame count");
        } catch (BmpFormatException) {
            // expected
        }
    }

    private static void TestConversion() {
        // 24bpp: BGRA in, BMP out, decode back identical.
        var bgra = new byte[4 * 3 * 4];
        for (int index = 0; index < bgra.Length; index += 4) {
            bgra[index] = (byte)index;
            bgra[index + 1] = 0x40;
            bgra[index + 2] = 0x80;
            bgra[index + 3] = 255;
        }
        var image = BmpImage.FromBgra(4, 3, 24, null, bgra);
        var decoded = BmpImage.Decode(image.Encode()).DecodeToBgra();
        CheckEqual(decoded, bgra, "24bpp conversion does not round-trip");

        // 8bpp: every pixel must land on the exact palette entry it matches.
        var palette = new byte[4 * 4];
        palette[0] = 255; palette[1] = 0; palette[2] = 0; palette[3] = 0;
        palette[4] = 0; palette[5] = 255; palette[6] = 0; palette[7] = 0;
        palette[8] = 0; palette[9] = 0; palette[10] = 255; palette[11] = 0;
        palette[12] = 16; palette[13] = 16; palette[14] = 16; palette[15] = 0;
        var indexed = new byte[2 * 2 * 4];
        WritePixel(indexed, 0, 0, 255, 0, 0);
        WritePixel(indexed, 1, 0, 0, 255, 0);
        WritePixel(indexed, 0, 1, 0, 0, 255);
        WritePixel(indexed, 1, 1, 17, 17, 17);
        var palettised = BmpImage.FromBgra(2, 2, 8, palette, indexed);
        var raw = BmpImage.Decode(palettised.Encode());
        Check(raw.Bpp == 8 && raw.PaletteEntries == 4,
              $"8bpp image is {raw.Bpp}bpp with {raw.PaletteEntries} entries");
        var pixels = raw.DecodeToBgra();
        Check(pixels[0] == 255 && pixels[2] == 0, "indexed red is wrong");
        Check(pixels[4 + 1] == 255, "indexed green is wrong");
        Check(pixels[8 + 2] == 255, "indexed blue is wrong");
        Check(pixels[12] == 16 && pixels[13] == 16, "indexed grey is wrong");
    }

    private static void WritePixel(byte[] bgra, int x, int y, byte b, byte g, byte r) {
        int offset = (y * 2 + x) * 4;
        bgra[offset] = b;
        bgra[offset + 1] = g;
        bgra[offset + 2] = r;
        bgra[offset + 3] = 255;
    }

    private static void TestConversionMatrix() {
        // 2x2 source with distinct blue channels; 4x4 scale duplicates each
        // pixel into a 2x2 block (nearest neighbor).
        var source = new byte[2 * 2 * 4];
        SetPixel(source, 2, 0, 0, 10);
        SetPixel(source, 2, 1, 0, 20);
        SetPixel(source, 2, 0, 1, 30);
        SetPixel(source, 2, 1, 1, 40);
        var scaled = ImageConversion.Convert(source, 2, 2, 4, 4, FitMode.Scale, false);
        Check(scaled.Warning == null, "opaque scale reported a warning");
        Check(scaled.Bgra[0] == 10, "scale moved the top-left pixel");
        Check(scaled.Bgra[(3 * 4 + 3) * 4] == 40, "scale moved the bottom-right pixel");
        // (x=2, y=0) maps to source (1, 0): byte offset (0*4+2)*4 = 8.
        Check(scaled.Bgra[8] == 20, "scale is not nearest-neighbor");

        var alpha = ImageConversion.Convert(source, 2, 2, 2, 2, FitMode.Scale, true);
        Check(alpha.Warning != null, "alpha loss was not reported");
        Check(alpha.Bgra.AsSpan().SequenceEqual(source.AsSpan()),
              "identity conversion changed the pixels");

        // 4x2 into 2x2 crop: the centered 2-wide region is columns 1..2.
        var wide = new byte[4 * 2 * 4];
        SetPixel(wide, 4, 1, 0, 1);
        SetPixel(wide, 4, 2, 0, 2);
        var cropped = ImageConversion.Convert(wide, 4, 2, 2, 2, FitMode.Crop, false);
        Check(cropped.Bgra[0] == 1, "crop did not take the centered columns");

        // 2x4 into 4x4 letterbox: the image sits centered, sides stay black.
        var tall = new byte[2 * 4 * 4];
        SetPixel(tall, 2, 0, 0, 7);
        var boxed = ImageConversion.Convert(tall, 2, 4, 4, 4, FitMode.Letterbox, false);
        Check(boxed.Bgra[0] == 0 && boxed.Bgra[1] == 0,
              "letterbox left column is not black");
        Check(boxed.Bgra[4] == 7, "letterbox moved the image column");
    }

    private static void SetPixel(byte[] bgra, int width, int x, int y, byte blue) {
        int offset = (y * width + x) * 4;
        bgra[offset] = blue;
        bgra[offset + 3] = 255;
    }

    private static void TestImageFiles() {
        var directory = Path.Combine(Path.GetTempPath(),
                                     "studio_selftest_" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(directory);
        try {
            var bgra = new byte[4 * 2 * 4];
            for (int pixel = 0; pixel < 8; pixel++) {
                bgra[pixel * 4] = (byte)(pixel * 10);
                bgra[pixel * 4 + 1] = 5;
                bgra[pixel * 4 + 2] = 6;
                bgra[pixel * 4 + 3] = 200;
            }
            var png = Path.Combine(directory, "test.png");
            ImageDecoder.SavePng(png, 4, 2, bgra);
            var loaded = ImageDecoder.Load(png);
            Check(loaded.Width == 4 && loaded.Height == 2, "png size is wrong");
            Check(loaded.HasAlpha, "png alpha was not detected");
            Check(loaded.Bgra[0] == 0 && loaded.Bgra[3] == 200, "png pixels changed");

            var bmp24 = BmpImage.FromBgra(4, 2, 24, null, bgra).Encode();
            var bmpPath = Path.Combine(directory, "test.bmp");
            File.WriteAllBytes(bmpPath, bmp24);
            var fromBmp = ImageDecoder.Load(bmpPath);
            Check(!fromBmp.HasAlpha, "24bpp bmp reported alpha");
        } finally {
            Directory.Delete(directory, recursive: true);
        }
    }

    private static void TestProject() {
        var directory = Path.Combine(Path.GetTempPath(),
                                     "studio_selftest_" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(directory);
        try {
            var projectPath = Path.Combine(directory, "MySkin.lstudio.json");
            var project = new StudioProject {
                Archive = Path.Combine(directory, "Media.pk2"),
                Variant = 2,
                CanvasWidth = 800,
                CanvasHeight = 500,
            };
            var imagePath = project.AdoptImage(projectPath, WriteFixturePng(directory),
                                               "start.dat");
            project.Assets["start.dat"] =
                new StudioProject.AssetEditRecord(imagePath, "Scale");
            project.Pages[LayoutDocument.MainPage] = [
                new LayoutObject {
                    Id = 1005, Name = "Start Button", Asset = "start.dat",
                    X = 10, Y = 20, Width = 168, Height = 30, Kind = ObjectKind.Button,
                    Frames = 3,
                },
            ];
            project.Save(projectPath);

            var loaded = StudioProject.Load(projectPath);
            Check(loaded.Variant == 2, "project variant did not survive");
            Check(loaded.Assets["start.dat"].Fit == "Scale", "project fit did not survive");
            var resolved = loaded.ResolveImage(projectPath, loaded.Assets["start.dat"].Source);
            Check(File.Exists(resolved), "the adopted image is not beside the project");
            Check(loaded.CanvasWidth == 800 && loaded.CanvasHeight == 500,
                  "the project canvas size did not survive");
            var savedObject = loaded.Pages[LayoutDocument.MainPage].Single();
            Check(savedObject.Id == 1005 && savedObject.X == 10 && savedObject.Y == 20 &&
                  savedObject.Kind == ObjectKind.Button && savedObject.Frames == 3,
                  "the saved layout object did not survive the project round-trip");

            // Version 1 projects still load; they carry no pages.
            var legacy = new StudioProject {
                Archive = Path.Combine(directory, "Media.pk2"),
                Version = 1,
            };
            legacy.Save(projectPath);
            var reloadedLegacy = StudioProject.Load(projectPath);
            Check(reloadedLegacy.Version == 1 && reloadedLegacy.Pages.Count == 0,
                  "a version 1 project did not load");
        } finally {
            Directory.Delete(directory, recursive: true);
        }
    }

    private static string WriteFixturePng(string directory) {
        var bgra = new byte[8 * 4 * 4];
        for (int pixel = 0; pixel < 32; pixel++) {
            bgra[pixel * 4] = (byte)pixel;
            bgra[pixel * 4 + 3] = 255;
        }
        var path = Path.Combine(directory, "fixture.png");
        ImageDecoder.SavePng(path, 8, 4, bgra);
        return path;
    }

    private static void TestEditorPipeline() {
        var dllPath = Path.Combine(AppContext.BaseDirectory, "GFXFileManager.dll");
        var directory = Path.Combine(Path.GetTempPath(),
                                     "studio_selftest_" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(directory);
        try {
            var archivePath = Path.Combine(directory, "Media.pk2");
            Pk2Archive.CreateThrowaway(archivePath, dllPath);
            var soundbox = FromHex(GoldenAssets.soundbox_dat);
            using (var writer = new Pk2Archive()) {
                writer.Open(archivePath, writable: true);
                writer.Write("Launcher\\soundbox.dat", soundbox);
            }

            using var reader = new Pk2Archive();
            reader.Open(archivePath, writable: false);
            var catalog = AssetCatalog.Load(reader, archivePath);
            var entry = catalog.Entries.Single(e => e.Info.Name == "soundbox.dat");
            Check(entry.Width == 40 && entry.Height == 20 && entry.Bpp == 8,
                  $"soundbox loaded as {entry.Width}x{entry.Height} {entry.Bpp}bpp");

            var original = BmpImage.Decode(entry.Bytes!);
            // Use a color the palette holds exactly, so the nearest-color
            // mapping must reproduce it bit for bit.
            var reference = original.DecodeToBgra();
            var image = new DecodedImage(40, 20,
                SolidBgra(40, 20, reference[0], reference[1], reference[2]), false);
            var result = AssetEditor.Apply(entry, image, FitMode.Scale);
            entry.EditedBytes = result.Bytes;

            var repacked = BmpImage.Decode(result.Bytes);
            Check(repacked.Width == 40 && repacked.Height == 20 && repacked.Bpp == 8,
                  "the edit changed the native layout");
            Check(repacked.PaletteEntries == original.PaletteEntries,
                  $"the edit changed the palette ({repacked.PaletteEntries} vs " +
                  $"{original.PaletteEntries} entries)");
            var pixels = repacked.DecodeToBgra();
            Check(pixels[0] == reference[0] && pixels[1] == reference[1] &&
                  pixels[2] == reference[2],
                  "the palette color did not survive the edit");

            var frame = AssetEditor.FrameBytes(entry, 1);
            var frameImage = BmpImage.Decode(frame!);
            Check(frameImage.Width == 20 && frameImage.Height == 20,
                  $"frame 1 is {frameImage.Width}x{frameImage.Height}");

            entry.EditedBytes = null;
            Check(!entry.HasEdit && entry.CurrentBytes!.SequenceEqual(soundbox),
                  "revert did not restore the archive bytes");
        } finally {
            Directory.Delete(directory, recursive: true);
        }
    }

    private static byte[] SolidBgra(int width, int height, byte blue, byte green, byte red) {
        var bgra = new byte[width * height * 4];
        for (int pixel = 0; pixel < width * height; pixel++) {
            bgra[pixel * 4] = blue;
            bgra[pixel * 4 + 1] = green;
            bgra[pixel * 4 + 2] = red;
            bgra[pixel * 4 + 3] = 255;
        }
        return bgra;
    }

    private static void TestRender() {
        var assets = LayoutAssets();

        var main = LauncherRenderer.Render(assets, 1, PreviewPage.Main, 0);
        Check(Pixel(main, 700, 5, 5) == (10, 20, 30), "main page lost the background");
        Check(Pixel(main, 700, 40, 350) == (0, 0, 110), "option button frame is wrong");
        Check(Pixel(main, 700, 530, 350) == (0, 0, 150), "start button frame is wrong");

        var download = LauncherRenderer.Render(assets, 1, PreviewPage.Download, 50);
        Check(Pixel(download, 700, 5, 380) == (1, 2, 3),
              "the download strip is not on the download page");
        Check(Pixel(download, 700, 16, 388) == (0, 255, 0),
              "the filled half of the gauge is missing");
        Check(Pixel(download, 700, 410, 388) == (0, 0, 0),
              "the empty half of the gauge is not black");
        Check(Pixel(download, 700, 531, 350) == (0, 0, 255),
              "the patch plate is not over the start button");

        var division = LauncherRenderer.Render(assets, 1, PreviewPage.Division, 0);
        Check(Pixel(division, 700, 389, 104) == (40, 40, 40),
              "division window background is missing");
        Check(Pixel(division, 700, 401, 106) == (200, 200, 0),
              "division select plate is missing");

        var withoutGauge = new Dictionary<string, byte[]>(assets, StringComparer.OrdinalIgnoreCase);
        withoutGauge.Remove("gauge.dat");
        try {
            LauncherRenderer.Render(withoutGauge, 1, PreviewPage.Download, 50);
            Check(false, "the render accepted a missing gauge");
        } catch (InvalidOperationException) {
            // expected
        }
    }

    private static void TestLayout() {
        var assets = LayoutAssets();

        // The data-driven path must paint the native template identically.
        var document = LayoutDocument.Native();
        foreach (var (page, pageName) in new (PreviewPage, string)[] {
            (PreviewPage.Main, LayoutDocument.MainPage),
            (PreviewPage.Download, LayoutDocument.DownloadPage),
            (PreviewPage.Division, LayoutDocument.DivisionPage),
        }) {
            var legacy = LauncherRenderer.Render(assets, 1, page, 50);
            var driven = LauncherRenderer.Render(assets, document, pageName, 1, 50);
            Check(legacy.SequenceEqual(driven), $"{pageName} render differs from the legacy path");
        }

        // A custom canvas paints its own background size.
        var custom = new LayoutDocument { CanvasWidth = 800, CanvasHeight = 500 };
        custom.Page(LayoutDocument.MainPage).Add(new LayoutObject {
            Id = 1, Name = "MainWindow", Asset = "bg_1.dat",
            X = 0, Y = 0, Width = 800, Height = 500, Kind = ObjectKind.Background,
        });
        var customCanvas = LauncherRenderer.Render(assets, custom,
                                                   LayoutDocument.MainPage, 1, 0);
        Check(Pixel(customCanvas, 800, 799, 499) == (10, 20, 30),
              "the custom canvas did not stretch the background");

        // Moving and resizing an object moves and resizes its pixels.
        var moved = LayoutDocument.Native();
        var start = moved.Page(LayoutDocument.MainPage)
            .Single(obj => obj.Name == "Start Button");
        start.X = 10;
        start.Y = 10;
        start.Width = 100;
        start.Height = 20;
        var movedCanvas = LauncherRenderer.Render(assets, moved,
                                                  LayoutDocument.MainPage, 1, 0);
        Check(Pixel(movedCanvas, 700, 15, 15) == (0, 0, 150),
              "the moved start button did not follow its rect");
        Check(Pixel(movedCanvas, 700, 530, 350) == (10, 20, 30),
              "the old start button position is still painted");

        // refresources.txt round-trip and import.
        var rows = SpecTable.Load().Values.ToList();
        var specPath = Path.Combine(Path.GetTempPath(),
                                    "studio_spec_" + Guid.NewGuid().ToString("N") + ".txt");
        try {
            SpecDocument.Save(specPath, rows);
            var reloaded = SpecDocument.Load(specPath);
            Check(reloaded.Count == rows.Count,
                  $"the spec round-trip kept {reloaded.Count} of {rows.Count} rows");
            Check(reloaded.Single(row => row.Id == 11).Width == 252,
                  "the spec round-trip lost the 274-22 expression");
            Check(reloaded.Single(row => row.Id == 1005).Name == "Start Button",
                  "the spec round-trip lost a control name");
            Check(reloaded.Single(row => row.Id == 1000).Name == "Home Button" &&
                  reloaded.Single(row => row.Id == 11).Name == "Division Select List" &&
                  reloaded.Single(row => row.Id == 1004).Name == "Exit Button",
                  "the spec import kept the native name typos");

            var imported = SpecDocument.ToLayout(reloaded);
            var importedStart = imported.Page(LayoutDocument.MainPage)
                .Single(obj => obj.Id == 1005);
            Check(importedStart.Asset == "start.dat" && importedStart.Kind == ObjectKind.Button &&
                  importedStart.X == 526 && importedStart.Y == 345 &&
                  importedStart.Width == 168 && importedStart.Height == 30,
                  "the start button did not import at its spec rect");
            var articlePage = imported.Page(LayoutDocument.MainPage)
                .Single(obj => obj.Id == 3);
            Check(articlePage.Asset == "bg_{v}.dat" && articlePage.HasSource &&
                  articlePage.X == 15 && articlePage.Y == 99 &&
                  articlePage.SourceX == 15 && articlePage.SourceY == 99 &&
                  articlePage.SourceWidth == 332 && articlePage.SourceHeight == 231,
                  "the article viewer did not import its background slice");
            var importedHeadline = imported.Page(LayoutDocument.MainPage)
                .Single(obj => obj.Id == 5);
            Check(importedHeadline.Asset == "update_focus.dat" &&
                  importedHeadline.X == 17 && importedHeadline.Y == 21,
                  "the article headline did not import");
            var gauge = imported.Page(LayoutDocument.DownloadPage)
                .Single(obj => obj.Id == 7);
            Check(gauge.Asset == "gauge.dat" && gauge.X == 6 && gauge.Y == 382,
                  "the download gauge did not offset by the download page");
            var divisionRow = imported.Page(LayoutDocument.DivisionPage)
                .Single(obj => obj.Id == 11);
            Check(divisionRow.X == 387 && divisionRow.Y == 149 && divisionRow.Width == 252,
                  "the division list did not offset by the division window");

            // Export -> import must reproduce the same geometry.
            var reimported = SpecDocument.ToLayout(SpecDocument.FromLayout(imported));
            var roundStart = reimported.Page(LayoutDocument.MainPage)
                .Single(obj => obj.Id == 1005);
            Check(roundStart.X == importedStart.X && roundStart.Y == importedStart.Y &&
                  roundStart.Width == importedStart.Width &&
                  roundStart.Height == importedStart.Height,
                  "the spec export/import round-trip moved the start button");
            var roundGauge = reimported.Page(LayoutDocument.DownloadPage)
                .Single(obj => obj.Id == 7);
            Check(roundGauge.X == gauge.X && roundGauge.Y == gauge.Y,
                  $"the spec round-trip moved the download gauge " +
                  $"({roundGauge.X},{roundGauge.Y} vs {gauge.X},{gauge.Y})");
            var roundRow = reimported.Page(LayoutDocument.DivisionPage)
                .Single(obj => obj.Id == 11);
            Check(roundRow.X == divisionRow.X && roundRow.Y == divisionRow.Y,
                  $"the spec round-trip moved the division row " +
                  $"({roundRow.X},{roundRow.Y} vs {divisionRow.X},{divisionRow.Y})");
            var roundArticle = reimported.Page(LayoutDocument.MainPage)
                .Single(obj => obj.Id == 3);
            Check(roundArticle.HasSource && roundArticle.SourceX == 15 &&
                  roundArticle.SourceY == 99 && roundArticle.SourceWidth == 332 &&
                  roundArticle.SourceHeight == 231,
                  "the spec round-trip lost the article viewer crop");
        } finally {
            File.Delete(specPath);
        }

        // Undo/redo history: gestures push one entry, property tags coalesce.
        var history = new LayoutHistory();
        var document2 = LayoutDocument.Native();
        var startButton = document2.Page(LayoutDocument.MainPage)
            .Single(obj => obj.Name == "Start Button");
        int nativeX = startButton.X;
        history.Checkpoint(document2, "move", coalesce: false);
        startButton.X = 123;
        history.Checkpoint(document2, "move", coalesce: false);
        startButton.X = 200;
        var once = history.Undo(document2);
        Check(once != null && once.Page(LayoutDocument.MainPage)
                  .Single(obj => obj.Name == "Start Button").X == 123,
              "undo did not restore the previous gesture");
        var twice = history.Undo(once!);
        Check(twice != null && twice.Page(LayoutDocument.MainPage)
                  .Single(obj => obj.Name == "Start Button").X == nativeX,
              "the second undo did not restore the native rect");
        var redone = history.Redo(twice!);
        Check(redone != null && redone.Page(LayoutDocument.MainPage)
                  .Single(obj => obj.Name == "Start Button").X == 123,
              "redo did not reapply the undone gesture");
        Check(history.CanUndo, "redo consumed the undo entry");

        var coalesced = new LayoutHistory();
        coalesced.Checkpoint(document2, "field", coalesce: true);
        coalesced.Checkpoint(document2, "field", coalesce: true);
        coalesced.Checkpoint(document2, "other", coalesce: true);
        var back = coalesced.Undo(document2);
        Check(back != null && back.Page(LayoutDocument.MainPage)
                  .Single(obj => obj.Name == "Start Button").X == 200,
              "the coalesced undo returned the wrong state");
        Check(coalesced.CanUndo, "coalescing did not keep the earlier entry");

        // View-model gesture scoping: a whole drag is one undo entry, and a
        // click that never moves adds nothing.
        var browser = new BrowserViewModel();
        browser.SelectedPage = LayoutDocument.DownloadPage;
        browser.SelectedPage = LayoutDocument.MainPage;
        var dragged = browser.Objects.Single(obj => obj.Name == "Start Button");
        int dragStartX = dragged.X;
        browser.BeginGesture();
        browser.MoveObject(dragged, 5, 0);
        browser.MoveObject(dragged, 5, 0);
        browser.MoveObject(dragged, 5, 0);
        browser.EndGesture();
        Check(dragged.X == dragStartX + 15, "the drag did not move the object");
        Check(browser.Undo.CanExecute(null), "the drag left no undo entry");
        browser.Undo.Execute(null);
        var afterUndo = browser.Objects.Single(obj => obj.Name == "Start Button");
        Check(afterUndo.X == dragStartX,
              "one Ctrl+Z did not undo the whole drag");
        browser.BeginGesture();
        browser.EndGesture();
        Check(!browser.Undo.CanExecute(null),
              "a click without movement polluted the undo stack");

        // Article templates: the viewer is the background slice at (15,99);
        // the headline is the update_focus row at (17,21). Both carry the
        // native placement and the crop they borrow from their asset.
        var viewerTemplate = BrowserViewModel.ObjectTemplates
            .Single(template => template.Name == "Article Viewer");
        Check(viewerTemplate.Asset == "bg_{v}.dat" &&
              viewerTemplate.X == 15 && viewerTemplate.Y == 99 &&
              viewerTemplate.Width == 332 && viewerTemplate.Height == 231 &&
              viewerTemplate.SourceX == 15 && viewerTemplate.SourceY == 99,
              "the article viewer template does not match the native page");
        var headlineTemplate = BrowserViewModel.ObjectTemplates
            .Single(template => template.Name == "Article Headline");
        Check(headlineTemplate.Asset == "update_focus.dat" &&
              headlineTemplate.X == 17 && headlineTemplate.Y == 21 &&
              headlineTemplate.Width == 332 && headlineTemplate.Height == 17,
              "the article headline template does not match the native rows");
        browser.AddTemplateIndex = Array.FindIndex(
            BrowserViewModel.ObjectTemplates,
            template => template.Name == "Article Viewer");
        browser.AddObject.Execute(null);
        var placedViewer = browser.Objects.Single(obj => obj.Name == "Article Viewer");
        Check(placedViewer.X == 15 && placedViewer.Y == 99 &&
              placedViewer.HasSource && placedViewer.SourceX == 15 &&
              placedViewer.SourceY == 99 && placedViewer.SourceWidth == 332 &&
              placedViewer.SourceHeight == 231,
              "the article viewer was not placed at its native crop");
        browser.AddTemplateIndex = Array.FindIndex(
            BrowserViewModel.ObjectTemplates,
            template => template.Name == "Article Headline");
        browser.AddObject.Execute(null);
        var placedHeadline = browser.Objects.Single(obj => obj.Name == "Article Headline");
        Check(placedHeadline.X == 17 && placedHeadline.Y == 21 &&
              placedHeadline.Width == 332 && placedHeadline.Height == 17,
              "the article headline was not placed at its native rect");

        // The frame strip: selecting an asset lists every frame, and the
        // picked frame drives the large preview.
        var frameEntry = new AssetEntry {
            Info = new AssetInfo("soundbox.dat", "sound checkbox frames",
                                 2, StripDirection.Horizontal),
            Present = true,
            Bytes = FromHex(GoldenAssets.soundbox_dat),
        };
        var frameBrowser = new BrowserViewModel();
        frameBrowser.Selected = new AssetTileViewModel(frameEntry);
        Check(frameBrowser.Frames.Count == 2 &&
              frameBrowser.SelectedFrame == frameBrowser.Frames[0] &&
              frameBrowser.Preview != null,
              "selecting an asset did not build the frame strip");
        var firstPreview = frameBrowser.Preview;
        frameBrowser.SelectedFrame = frameBrowser.Frames[1];
        Check(frameBrowser.SelectedFrame?.Index == 1 &&
              !ReferenceEquals(frameBrowser.Preview, firstPreview),
              "picking a frame did not refresh the preview");
        frameBrowser.Selected = null;
        Check(frameBrowser.Frames.Count == 0 && frameBrowser.Preview == null,
              "clearing the selection left stale frames");

        // The browser filter narrows the card grid and reports an empty state.
        var filterBrowser = new BrowserViewModel();
        var homeTile = new AssetTileViewModel(new AssetEntry {
            Info = new AssetInfo("homepage_1.dat", "HOME button frames, variant 1",
                                 3, StripDirection.Horizontal),
            Present = true,
            Width = 444,
            Height = 33,
            Bytes = Strip(444, 33, 3, 100),
        });
        filterBrowser.Assets.Add(homeTile);
        filterBrowser.Assets.Add(new AssetTileViewModel(new AssetEntry {
            Info = new AssetInfo("start.dat", "START button frames",
                                 3, StripDirection.Horizontal),
            Present = true,
        }));
        Check(filterBrowser.VisibleCount == 2 &&
              filterBrowser.VisibleSummary == "2 assets" &&
              filterBrowser.HasVisibleAssets,
              "the browser did not show every asset before filtering");
        Check(homeTile.IsMultiFrame && homeTile.FrameBadge == "3 frames" &&
              homeTile.Dimensions == "444 × 33",
              "the asset card metadata is wrong");
        filterBrowser.Search = "home";
        Check(filterBrowser.VisibleCount == 1 &&
              filterBrowser.VisibleSummary == "1 of 2 assets",
              "search did not narrow the browser to the HOME asset");
        filterBrowser.Search = "zzz";
        Check(filterBrowser.HasNoVisibleAssets &&
              filterBrowser.EmptyMessage.Contains("No assets match"),
              "an empty filter did not report the empty state");
        filterBrowser.Search = string.Empty;
        Check(filterBrowser.VisibleCount == 2 && filterBrowser.HasVisibleAssets,
              "clearing the search did not restore the grid");

        // The side pane collapses with no selection and returns at its width.
        Check(!filterBrowser.SidePaneVisible &&
              filterBrowser.SidePaneWidth.Value == 0,
              "the side pane reserved width with no selection");
        filterBrowser.Selected = homeTile;
        Check(filterBrowser.SidePaneVisible &&
              filterBrowser.SidePaneWidth.Value >= 320 &&
              filterBrowser.SidePaneMinWidth == 320,
              "selecting an asset did not open the side pane");
        filterBrowser.LayoutVisible = true;
        Check(filterBrowser.SidePaneVisible && !filterBrowser.BrowserVisible,
              "layout mode did not keep the side pane open");
        filterBrowser.LayoutVisible = false;
        filterBrowser.Selected = null;
        Check(!filterBrowser.SidePaneVisible &&
              filterBrowser.SidePaneWidth.Value == 0,
              "clearing the selection left the side pane open");
    }

    /// <summary>The synthetic asset set shared by the render and layout tests.</summary>
    private static Dictionary<string, byte[]> LayoutAssets() {
        return new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase) {
            ["bg_1.dat"] = Solid(700, 419, 24, 10, 20, 30),
            ["bg_2.dat"] = Solid(700, 419, 24, 11, 21, 31),
            ["homepage_1.dat"] = Strip(444, 33, 3, 100),
            ["option.dat"] = Strip(321, 23, 3, 110),
            ["guide.dat"] = Strip(345, 23, 3, 120),
            ["movie.dat"] = Strip(345, 23, 3, 130),
            ["exit.dat"] = Strip(273, 23, 3, 140),
            ["start.dat"] = Strip(501, 30, 3, 150),
            ["bitmap_g.dat"] = Solid(700, 43, 24, 1, 2, 3),
            ["gauge.dat"] = Solid(684, 9, 24, 0, 255, 0),
            ["patch.dat"] = Solid(167, 30, 24, 0, 0, 255),
            ["bg_division_1.dat"] = Solid(274, 121, 24, 40, 40, 40),
            ["division_select.dat"] = Solid(15, 15, 24, 200, 200, 0),
        };
    }

    private static (byte, byte, byte) Pixel(byte[] canvas, int width, int x, int y) {
        int offset = (y * width + x) * 4;
        return (canvas[offset], canvas[offset + 1], canvas[offset + 2]);
    }

    private static byte[] Solid(int width, int height, int bpp, byte blue, byte green,
                                byte red) {
        var bgra = new byte[width * height * 4];
        for (int pixel = 0; pixel < width * height; pixel++) {
            bgra[pixel * 4] = blue;
            bgra[pixel * 4 + 1] = green;
            bgra[pixel * 4 + 2] = red;
            bgra[pixel * 4 + 3] = 255;
        }
        return BmpImage.FromBgra(width, height, bpp, null, bgra).Encode();
    }

    /// <summary>A horizontal strip whose frames carry distinct red levels.</summary>
    private static byte[] Strip(int width, int height, int frames, byte firstRed) {
        var bgra = new byte[width * height * 4];
        int frameWidth = width / frames;
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                int offset = (y * width + x) * 4;
                bgra[offset] = 0;
                bgra[offset + 1] = 0;
                bgra[offset + 2] = (byte)(firstRed + x / frameWidth);
                bgra[offset + 3] = 255;
            }
        }
        return BmpImage.FromBgra(width, height, 24, null, bgra).Encode();
    }

    private static void TestPack() {
        var dllPath = Path.Combine(AppContext.BaseDirectory, "GFXFileManager.dll");
        var directory = Path.Combine(Path.GetTempPath(),
                                     "studio_selftest_" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(directory);
        try {
            var archivePath = Path.Combine(directory, "Media.pk2");
            Pk2Archive.CreateThrowaway(archivePath, dllPath);
            var original = FromHex(GoldenAssets.soundbox_dat);
            using (var writer = new Pk2Archive()) {
                writer.Open(archivePath, writable: true);
                writer.Write("Launcher\\soundbox.dat", original);
            }

            AssetCatalog catalog;
            AssetEntry entry;
            using (var session = new Pk2Archive()) {
                session.Open(archivePath, writable: false);
                catalog = AssetCatalog.Load(session, archivePath);
                entry = catalog.Entries.Single(e => e.Info.Name == "soundbox.dat");
            }
            Check(entry.Width == 40 && entry.Height == 20 && entry.Bpp == 8,
                  $"soundbox loaded as {entry.Width}x{entry.Height} {entry.Bpp}bpp");

            Check(Pk2Pack.Pack(archivePath, catalog).Error == "no asset has been edited",
                  "pack ran without edits");

            var reference = BmpImage.Decode(original).DecodeToBgra();
            entry.EditedBytes = AssetEditor.Apply(entry,
                new DecodedImage(40, 20, SolidBgra(40, 20, reference[0], reference[1],
                                                  reference[2]), false),
                FitMode.Scale).Bytes;
            var firstEdit = (byte[])entry.EditedBytes!.Clone();

            var report = Pk2Pack.Pack(archivePath, catalog);
            Check(report.Verified, "pack did not verify: " + report.Error);
            Check(File.Exists(Pk2Pack.BackupPathFor(archivePath)),
                  "the pack left no backup");

            // A second pack overwrites the backup with the first edit; restore
            // must then return that edit, not the seeded original.
            entry.EditedBytes = AssetEditor.Apply(entry,
                new DecodedImage(40, 20, SolidBgra(40, 20, 10, 10, 10), false),
                FitMode.Scale).Bytes;
            _ = Pk2Pack.Pack(archivePath, catalog);

            var restore = Pk2Pack.Restore(archivePath);
            Check(restore.Restored.Count == 1, $"restore touched {restore.Restored.Count}");

            using var verifier = new Pk2Archive();
            verifier.Open(archivePath, writable: false);
            var back = verifier.Read("Launcher\\soundbox.dat");
            Check(back != null && back.SequenceEqual(firstEdit),
                  "restore did not return the backed-up edit");

            var export = Path.Combine(directory, "export");
            var exported = Pk2Pack.ExportFolder(export, catalog);
            Check(exported >= 1 && File.Exists(Path.Combine(export, "soundbox.dat")),
                  "export wrote nothing");

            var badBackup = Pk2Pack.BackupPathFor(archivePath);
            File.WriteAllText(badBackup,
                "{\"archive\": \"" + archivePath.Replace("\\", "\\\\") +
                "\", \"entries\": {\"SV.T\": null}}");
            try {
                Pk2Pack.Restore(archivePath);
                Check(false, "restore accepted a foreign entry name");
            } catch (InvalidDataException) {
                // expected
            }
        } finally {
            Directory.Delete(directory, recursive: true);
        }
    }

    private static void TestArchive() {
        Console.WriteLine("  locate dll");
        var dllPath = Path.Combine(AppContext.BaseDirectory, "GFXFileManager.dll");
        Check(File.Exists(dllPath), "GFXFileManager.dll is not beside the selftest");
        var directory = Path.Combine(Path.GetTempPath(), "studio_selftest_" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(directory);
        try {
            var archivePath = Path.Combine(directory, "Media.pk2");
            Console.WriteLine("  create container");
            Pk2Archive.CreateThrowaway(archivePath, dllPath);

            var select = FromHex(GoldenAssets.division_select_dat);
            var close = FromHex(GoldenAssets.window_close_dat);
            Console.WriteLine("  write entries");
            using (var writer = new Pk2Archive()) {
                writer.Open(archivePath, writable: true);
                writer.Write("Launcher\\division_select.dat", select);
                writer.Write("Launcher\\window_close.dat", close);
                try {
                    writer.Write("SV.T", Encoding.ASCII.GetBytes("2"));
                    Check(false, "the archive write guard accepted SV.T");
                } catch (InvalidOperationException) {
                    // expected
                }
                try {
                    writer.Write("Launcher\\evil.exe", select);
                    Check(false, "the archive write guard accepted a non-.dat entry");
                } catch (InvalidOperationException) {
                    // expected
                }
            }

            using var reader = new Pk2Archive();
            reader.Open(archivePath, writable: false);
            Console.WriteLine("  import catalog");
            var catalog = AssetCatalog.Load(reader, archivePath);
            Console.WriteLine("  compare entries");
            var selectEntry = catalog.Entries.Single(e => e.Info.Name == "division_select.dat");
            var closeEntry = catalog.Entries.Single(e => e.Info.Name == "window_close.dat");
            Check(selectEntry.Present && selectEntry.Bytes!.SequenceEqual(select),
                  "division_select did not survive the write");
            Check(closeEntry.Present && closeEntry.Bytes!.SequenceEqual(close),
                  "window_close did not survive the write");
            var startEntry = catalog.Entries.Single(e => e.Info.Name == "start.dat");
            Check(!startEntry.Present && startEntry.Bytes == null,
                  "start.dat should be reported missing");
            Check(catalog.Entries.Count(e => !e.Known) == 0,
                  "a throwaway archive should hold no extra assets");

            var json = catalog.ToInventoryJson();
            Check(json.Contains("\"division_select.dat\"") &&
                  json.Contains("\"present\": true"),
                  "the inventory JSON does not describe the seeded asset");
        } finally {
            Directory.Delete(directory, recursive: true);
        }
    }
}
