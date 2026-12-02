using System.IO;
using LauncherStudio.Imaging;
using LauncherStudio.Interop;
using LauncherStudio.Models;

namespace LauncherStudio.Interop;

/// <summary>
/// Headless project application: `--apply PROJECT ARCHIVE` loads a saved skin
/// project, converts every recorded edit through the same pipeline the window
/// uses, and packs it into the given archive with the backup/verify path.
/// `--restore ARCHIVE` puts the backup back. Both print JSON reports.
/// </summary>
internal static class ApplyCommand {
    public static int Run(string? projectPath, string? archive) {
        if (string.IsNullOrWhiteSpace(projectPath) || string.IsNullOrWhiteSpace(archive)) {
            Console.Error.WriteLine("FAIL: --apply needs a project and an archive");
            return 2;
        }
        try {
            var project = StudioProject.Load(projectPath);
            if (!File.Exists(project.Archive) && !File.Exists(archive)) {
                throw new FileNotFoundException("archive not found", archive);
            }
            AssetCatalog catalog;
            using (var pk2 = new Pk2Archive()) {
                pk2.Open(archive, writable: false);
                catalog = AssetCatalog.Load(pk2, Path.GetFullPath(archive));
            }

            var applied = new List<string>();
            foreach (var (name, record) in project.Assets) {
                var entry = catalog.Entries.FirstOrDefault(e =>
                    e.Info.Name.Equals(name, StringComparison.OrdinalIgnoreCase))
                    ?? throw new InvalidDataException($"the project names an unknown asset: {name}");
                if (!Enum.TryParse<FitMode>(record.Fit, out var fit)) {
                    fit = FitMode.Scale;
                }
                var image = ImageDecoder.Load(project.ResolveImage(projectPath,
                                                                    record.Source));
                entry.EditedBytes = AssetEditor.Apply(entry, image, fit).Bytes;
                applied.Add(name);
            }

            var pack = Pk2Pack.Pack(archive, catalog);
            Console.Out.WriteLine(
                "{\n" +
                "  \"applied\": " + Json.String(string.Join(", ", applied)) + ",\n" +
                "  \"written\": " + Json.String(string.Join(", ", pack.Written)) + ",\n" +
                "  \"verified\": " + (pack.Verified ? "true" : "false") + ",\n" +
                "  \"backup\": " + Json.String(
                    pack.BackupPath == "" ? "" : Path.GetFileName(pack.BackupPath)) +
                ",\n" +
                "  \"error\": " + Json.String(pack.Error ?? "") + "\n}");
            return pack.Verified ? 0 : 1;
        } catch (Exception exception) {
            Console.Error.WriteLine("FAIL: " + exception.Message);
            return 1;
        }
    }

    public static int RunRestore(string? archive) {
        if (string.IsNullOrWhiteSpace(archive)) {
            Console.Error.WriteLine("FAIL: --restore needs an archive path");
            return 2;
        }
        try {
            var report = Pk2Pack.Restore(archive);
            Console.Out.WriteLine(
                "{\n" +
                "  \"restored\": " + Json.String(string.Join(", ", report.Restored)) +
                ",\n" +
                "  \"skipped\": " + report.Skipped.Count + "\n}");
            return 0;
        } catch (Exception exception) {
            Console.Error.WriteLine("FAIL: " + exception.Message);
            return 1;
        }
    }
}
