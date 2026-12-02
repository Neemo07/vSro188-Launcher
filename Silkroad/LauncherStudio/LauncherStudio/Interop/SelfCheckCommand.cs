using System.IO;
using LauncherStudio.Imaging;
using LauncherStudio.Interop;
using LauncherStudio.Models;

namespace LauncherStudio.Interop;

/// <summary>
/// The headless edit-pipeline proof behind `LauncherStudio --selfcheck
/// ARCHIVE`: loads the archive, applies a synthetic edit to one asset through
/// the same AssetEditor the window uses, decodes it back and prints JSON.
/// </summary>
internal static class SelfCheckCommand {
    public static int Run(string? archive) {
        if (string.IsNullOrWhiteSpace(archive)) {
            Console.Error.WriteLine("FAIL: --selfcheck needs an archive path");
            return 2;
        }
        try {
            using var pk2 = new Pk2Archive();
            pk2.Open(archive, writable: false);
            var catalog = AssetCatalog.Load(pk2, Path.GetFullPath(archive));
            var entry = catalog.Entries.Single(e => e.Info.Name == "start.dat");
            if (entry.Bytes == null) {
                Console.Error.WriteLine("FAIL: start.dat is missing");
                return 1;
            }

            var original = BmpImage.Decode(entry.Bytes);
            var image = SyntheticImage(original.Width, original.Height);
            var result = AssetEditor.Apply(entry, image, FitMode.Scale);
            entry.EditedBytes = result.Bytes;

            var repacked = BmpImage.Decode(result.Bytes);
            bool sizeKept = repacked.Width == original.Width &&
                            repacked.Height == original.Height &&
                            repacked.Bpp == original.Bpp &&
                            repacked.PaletteEntries == original.PaletteEntries;
            bool frameSlices = FrameStrip.Slice(repacked, 1, 3,
                StripDirection.Horizontal).Width == original.Width / 3;

            Console.Out.WriteLine(
                "{\n" +
                "  \"asset\": " + Json.String(entry.Info.Name) + ",\n" +
                "  \"native\": \"" + $"{original.Width}x{original.Height} {original.Bpp}bpp" +
                "\",\n" +
                "  \"edited_bytes\": " + result.Bytes.Length + ",\n" +
                "  \"size_bpp_palette_kept\": " + (sizeKept ? "true" : "false") + ",\n" +
                "  \"frames_slice\": " + (frameSlices ? "true" : "false") + ",\n" +
                "  \"warning\": " + Json.String(result.Warning ?? "") + "\n}");
            return sizeKept && frameSlices ? 0 : 1;
        } catch (Exception exception) {
            Console.Error.WriteLine("FAIL: " + exception.Message);
            return 1;
        }
    }

    private static DecodedImage SyntheticImage(int width, int height) {
        var bgra = new byte[width * height * 4];
        for (int pixel = 0; pixel < width * height; pixel++) {
            bgra[pixel * 4] = (byte)(pixel % 251);
            bgra[pixel * 4 + 1] = (byte)(pixel / 7 % 251);
            bgra[pixel * 4 + 2] = (byte)(pixel / 13 % 251);
            bgra[pixel * 4 + 3] = 255;
        }
        return new DecodedImage(width, height, bgra, false);
    }
}
