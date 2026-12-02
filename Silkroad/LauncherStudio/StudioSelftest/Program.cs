// Studio self-test: BMP codec golden vectors, frame slicing, conversion, and a
// throwaway-archive round-trip through the shipped GFXFileManager.dll.

using System.IO;
using System.Text;
using LauncherStudio.Interop;
using LauncherStudio.Models;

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
