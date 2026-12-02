using System.IO;
using LauncherStudio.Imaging;
using LauncherStudio.Interop;
using LauncherStudio.Models;

namespace LauncherStudio.Interop;

/// <summary>
/// The headless pack proof behind `LauncherStudio --packselfcheck`: builds a
/// throwaway archive, seeds an asset, applies an edit through AssetEditor,
/// packs with backup, verifies through a fresh handle, restores the backup and
/// compares byte-for-byte. Prints a JSON report.
/// </summary>
internal static class PackSelfCheckCommand {
    public static int Run() {
        var directory = Path.Combine(Path.GetTempPath(),
                                     "studio_packselfcheck_" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(directory);
        try {
            return Run(directory);
        } catch (Exception exception) {
            Console.Error.WriteLine("FAIL: " + exception.Message);
            return 1;
        } finally {
            try {
                Directory.Delete(directory, recursive: true);
            } catch (IOException) {
                // best effort cleanup
            }
        }
    }

    private static int Run(string directory) {
        var dllPath = Path.Combine(AppContext.BaseDirectory, "GFXFileManager.dll");
        if (!File.Exists(dllPath)) {
            Console.Error.WriteLine("FAIL: GFXFileManager.dll is not beside the app");
            return 1;
        }
        var archive = Path.Combine(directory, "Media.pk2");
        Pk2Archive.CreateThrowaway(archive, dllPath);

        var original = SyntheticAsset(15, 15);
        using (var writer = new Pk2Archive()) {
            writer.Open(archive, writable: true);
            writer.Write("Launcher\\division_select.dat", original);
        }

        AssetCatalog catalog;
        AssetEntry entry;
        using (var session = new Pk2Archive()) {
            session.Open(archive, writable: false);
            catalog = AssetCatalog.Load(session, archive);
            entry = catalog.Entries.Single(e => e.Info.Name == "division_select.dat");
        }
        entry.EditedBytes = AssetEditor.Apply(entry,
            new DecodedImage(15, 15, SolidBgra(15, 15, 0), false), FitMode.Scale).Bytes;
        var firstEdit = (byte[])entry.EditedBytes!.Clone();

        var pack = Pk2Pack.Pack(archive, catalog);
        if (!pack.Verified) {
            Console.Error.WriteLine("FAIL: pack did not verify: " + pack.Error);
            return 1;
        }

        // A second pack overwrites the backup with the first edit's bytes;
        // restoring must then return that edit, not the seeded original.
        entry.EditedBytes = AssetEditor.Apply(entry,
            new DecodedImage(15, 15, SolidBgra(15, 15, 3), false), FitMode.Scale).Bytes;
        var secondPack = Pk2Pack.Pack(archive, catalog);
        if (!secondPack.Verified) {
            Console.Error.WriteLine("FAIL: second pack did not verify: " +
                                    secondPack.Error);
            return 1;
        }

        Pk2Pack.Restore(archive);
        using var verifier = new Pk2Archive();
        verifier.Open(archive, writable: false);
        var restored = verifier.Read("Launcher\\division_select.dat");
        bool restoredExact = restored != null && restored.SequenceEqual(firstEdit);

        Console.Out.WriteLine(
            "{\n" +
            "  \"written\": " + Json.String(string.Join(", ", pack.Written)) + ",\n" +
            "  \"verified\": " + (pack.Verified ? "true" : "false") + ",\n" +
            "  \"backup\": " + Json.String(Path.GetFileName(pack.BackupPath)) + ",\n" +
            "  \"restored_byte_exact\": " + (restoredExact ? "true" : "false") + "\n}");
        return restoredExact ? 0 : 1;
    }

    private static byte[] SyntheticAsset(int width, int height) {
        var palette = new byte[4 * 4];
        for (int entry = 0; entry < 4; entry++) {
            palette[entry * 4] = (byte)(entry * 60);
            palette[entry * 4 + 1] = (byte)(entry * 60);
            palette[entry * 4 + 2] = (byte)(entry * 60);
            palette[entry * 4 + 3] = 0;
        }
        var bgra = new byte[width * height * 4];
        for (int pixel = 0; pixel < width * height; pixel++) {
            bgra[pixel * 4] = (byte)(pixel % 4 * 60);
            bgra[pixel * 4 + 1] = (byte)(pixel % 4 * 60);
            bgra[pixel * 4 + 2] = (byte)(pixel % 4 * 60);
            bgra[pixel * 4 + 3] = 255;
        }
        return BmpImage.FromBgra(width, height, 8, palette, bgra).Encode();
    }

    /// <summary>A gray the seeded palette holds exactly (entries 1 and 3).</summary>
    private static byte[] SolidBgra(int width, int height, byte shade) {
        var level = (byte)(60 + shade * 40);
        var bgra = new byte[width * height * 4];
        for (int pixel = 0; pixel < width * height; pixel++) {
            bgra[pixel * 4] = level;
            bgra[pixel * 4 + 1] = level;
            bgra[pixel * 4 + 2] = level;
            bgra[pixel * 4 + 3] = 255;
        }
        return bgra;
    }
}
