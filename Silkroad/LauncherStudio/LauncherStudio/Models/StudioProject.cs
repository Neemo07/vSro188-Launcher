using System.IO;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace LauncherStudio.Models;

/// <summary>
/// A saved skin project: `<name>.lstudio.json` beside an `<name>.assets`
/// folder holding the imported images. Text on purpose, so projects diff.
/// </summary>
public sealed class StudioProject {
    private static readonly JsonSerializerOptions Options = new() {
        WriteIndented = true,
        DefaultIgnoreCondition = JsonIgnoreCondition.Never,
    };

    [JsonPropertyName("version")]
    public int Version { get; set; } = 1;

    [JsonPropertyName("archive")]
    public string Archive { get; set; } = string.Empty;

    /// <summary>1..3: the bg_N / homepage_N variant the preview and pack use.</summary>
    [JsonPropertyName("variant")]
    public int Variant { get; set; } = 1;

    [JsonPropertyName("assets")]
    public Dictionary<string, AssetEditRecord> Assets { get; set; } = [];

    public sealed record AssetEditRecord(
        [property: JsonPropertyName("source")] string Source,
        [property: JsonPropertyName("fit")] string Fit);

    public static StudioProject Load(string path) {
        var project = JsonSerializer.Deserialize<StudioProject>(File.ReadAllText(path),
                                                               Options)
            ?? throw new InvalidDataException($"{path} holds no project");
        if (project.Version != 1) {
            throw new InvalidDataException($"project version {project.Version} is not 1");
        }
        return project;
    }

    public void Save(string path) {
        File.WriteAllText(path, JsonSerializer.Serialize(this, Options));
    }

    public static string FolderFor(string projectPath) =>
        Path.ChangeExtension(projectPath, null) + ".assets";

    /// <summary>Copies the imported image into the project's asset folder and
    /// records it by its relative path.</summary>
    public string AdoptImage(string projectPath, string sourcePath, string assetName) {
        var folder = FolderFor(projectPath);
        Directory.CreateDirectory(folder);
        var target = Path.Combine(folder, assetName + Path.GetExtension(sourcePath));
        File.Copy(sourcePath, target, overwrite: true);
        return Path.GetRelativePath(Path.GetDirectoryName(Path.GetFullPath(projectPath))!,
                                    target);
    }

    public string ResolveImage(string projectPath, string relativeSource) {
        var baseDirectory = Path.GetDirectoryName(Path.GetFullPath(projectPath))!;
        return Path.GetFullPath(Path.Combine(baseDirectory, relativeSource));
    }
}
