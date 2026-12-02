using LauncherStudio.Models;
using System.IO;

namespace LauncherStudio.Interop;

/// <summary>
/// The machine-readable inventory behind `LauncherStudio --check ARCHIVE`:
/// every Launcher\*.dat entry with its size, decoded dimensions and the frame
/// layout the launcher uses.
/// </summary>
internal static class CheckCommand {
    public static int Run(string? archive) {
        if (string.IsNullOrWhiteSpace(archive)) {
            Console.Error.WriteLine("FAIL: --check needs an archive path");
            return 2;
        }
        try {
            using var pk2 = new Pk2Archive();
            pk2.Open(archive, writable: false);
            var catalog = AssetCatalog.Load(pk2, Path.GetFullPath(archive));
            Console.Out.WriteLine(catalog.ToInventoryJson());
            return 0;
        } catch (Exception exception) {
            Console.Error.WriteLine("FAIL: " + exception.Message);
            return 1;
        }
    }
}
