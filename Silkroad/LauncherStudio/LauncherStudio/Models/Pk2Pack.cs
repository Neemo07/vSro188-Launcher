using System.IO;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace LauncherStudio.Models;

public sealed class PackReport {
    public string BackupPath { get; init; } = "";
    public List<string> Written { get; init; } = [];
    public bool Verified { get; init; }
    public string? Error { get; init; }
}

/// <summary>
/// The write path: back the previous bytes up to
/// `<archive>.launcher_assets.json`, write only the edited entries through the
/// shipped DLL, then read everything back through a fresh handle and compare
/// before reporting success. Only `Launcher\*.dat` entries are ever written.
/// </summary>
public static class Pk2Pack {
    public const string BackupSuffix = ".launcher_assets.json";

    private static readonly JsonSerializerOptions Options = new() {
        WriteIndented = true,
    };

    public static string BackupPathFor(string archive) => archive + BackupSuffix;

    public static PackReport Pack(string archive, AssetCatalog catalog) {
        var edited = catalog.Entries
            .Where(entry => entry.HasEdit && entry.CurrentBytes != null)
            .ToList();
        if (edited.Count == 0) {
            return new PackReport { Error = "no asset has been edited" };
        }
        try {
            var backup = WriteBackup(archive, edited);
            using var writer = new Pk2Archive();
            writer.Open(archive, writable: true);
            foreach (var entry in edited) {
                writer.Write(AssetTable.EntryPath(entry.Info.Name), entry.CurrentBytes!);
            }
        } catch (Exception exception) {
            return new PackReport { Error = exception.Message };
        }

        // Read back through a fresh handle: the bytes the launcher will see.
        var written = new List<string>();
        try {
            using var reader = new Pk2Archive();
            reader.Open(archive, writable: false);
            foreach (var entry in edited) {
                var back = reader.Read(AssetTable.EntryPath(entry.Info.Name));
                if (back == null || !back.SequenceEqual(entry.CurrentBytes!)) {
                    return new PackReport {
                        BackupPath = BackupPathFor(archive),
                        Written = written,
                        Error = $"the archive did not keep {entry.Info.Name}; " +
                                "restore the backup",
                    };
                }
                written.Add(entry.Info.Name);
            }
        } catch (Exception exception) {
            return new PackReport {
                BackupPath = BackupPathFor(archive),
                Written = written,
                Error = exception.Message,
            };
        }
        return new PackReport { BackupPath = BackupPathFor(archive), Written = written,
                                Verified = true };
    }

    private static string WriteBackup(string archive, List<AssetEntry> edited) {
        var document = new BackupDocument { Archive = archive };
        using var reader = new Pk2Archive();
        reader.Open(archive, writable: false);
        foreach (var entry in edited) {
            var current = reader.Read(AssetTable.EntryPath(entry.Info.Name));
            document.Entries[AssetTable.EntryPath(entry.Info.Name)] =
                current == null ? null : Convert.ToBase64String(current);
        }
        File.WriteAllText(BackupPathFor(archive),
                          JsonSerializer.Serialize(document, Options));
        return BackupPathFor(archive);
    }

    public sealed record RestoreReport(List<string> Restored, List<string> Skipped);

    public static RestoreReport Restore(string archive) {
        var backupPath = BackupPathFor(archive);
        if (!File.Exists(backupPath)) {
            throw new FileNotFoundException("no backup beside the archive", backupPath);
        }
        var document = JsonSerializer.Deserialize<BackupDocument>(
            File.ReadAllText(backupPath), Options)
            ?? throw new InvalidDataException($"{backupPath} holds no backup");
        if (!string.Equals(document.Archive, archive, StringComparison.OrdinalIgnoreCase)) {
            throw new InvalidDataException(
                "the backup was made for a different archive: " + document.Archive);
        }

        var restored = new List<string>();
        var skipped = new List<string>();
        // Validate every name before the archive is opened for writing, so a
        // malformed backup cannot half-apply.
        foreach (var entryPath in document.Entries.Keys) {
            if (!entryPath.StartsWith(AssetTable.Folder, StringComparison.OrdinalIgnoreCase) ||
                !entryPath.EndsWith(".dat", StringComparison.OrdinalIgnoreCase)) {
                throw new InvalidDataException(
                    $"the backup names an entry the studio never writes: {entryPath}");
            }
        }
        using var writer = new Pk2Archive();
        writer.Open(archive, writable: true);
        foreach (var (entryPath, encoded) in document.Entries) {
            if (encoded == null) {
                skipped.Add(entryPath);
                continue;
            }
            writer.Write(entryPath, Convert.FromBase64String(encoded));
            restored.Add(entryPath);
        }
        return new RestoreReport(restored, skipped);
    }

    /// <summary>Writes the current bytes of every loaded asset as plain files.</summary>
    public static int ExportFolder(string directory, AssetCatalog catalog) {
        Directory.CreateDirectory(directory);
        int count = 0;
        foreach (var entry in catalog.Entries) {
            var bytes = entry.CurrentBytes;
            if (bytes == null) {
                continue;
            }
            File.WriteAllBytes(Path.Combine(directory, entry.Info.Name), bytes);
            count++;
        }
        return count;
    }

    private sealed class BackupDocument {
        [JsonPropertyName("archive")]
        public string Archive { get; set; } = "";

        [JsonPropertyName("entries")]
        public Dictionary<string, string?> Entries { get; set; } = [];
    }
}
