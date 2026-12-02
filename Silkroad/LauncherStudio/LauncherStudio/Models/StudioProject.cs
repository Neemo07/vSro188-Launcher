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
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
    };

    [JsonPropertyName("version")]
    public int Version { get; set; } = 2;

    [JsonPropertyName("archive")]
    public string Archive { get; set; } = string.Empty;

    /// <summary>1..3: the bg_N / homepage_N variant the preview and pack use.</summary>
    [JsonPropertyName("variant")]
    public int Variant { get; set; } = 1;

    [JsonPropertyName("assets")]
    public Dictionary<string, AssetEditRecord> Assets { get; set; } = [];

    /// <summary>The layout canvas the preview paints (version 2 projects).</summary>
    [JsonPropertyName("canvasWidth")]
    public int CanvasWidth { get; set; } = 700;

    [JsonPropertyName("canvasHeight")]
    public int CanvasHeight { get; set; } = 419;

    /// <summary>Named pages of placed objects; empty in version 1 projects,
    /// which fall back to the native template arrangement.</summary>
    [JsonPropertyName("pages")]
    public Dictionary<string, List<LayoutObject>> Pages { get; set; } = [];

    public sealed record AssetEditRecord(
        [property: JsonPropertyName("source")] string Source,
        [property: JsonPropertyName("fit")] string Fit);

    public static StudioProject Load(string path) {
        var project = JsonSerializer.Deserialize<StudioProject>(File.ReadAllText(path),
                                                               Options)
            ?? throw new InvalidDataException($"{path} holds no project");
        if (project.Version is not (1 or 2)) {
            throw new InvalidDataException($"project version {project.Version} is not 1 or 2");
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
