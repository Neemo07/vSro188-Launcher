using System.Text;

namespace LauncherStudio.Models;

/// <summary>
/// The launcher assets the studio edits: the 24 names the C++ launcher
/// preloads (kLauncherAssets in BSClientDlg.cpp), the division-window set, and
/// the scrollbar assets from Dialogs.cpp. Every entry lives under Launcher\ in
/// Media.pk2 and is a BMP payload.
/// </summary>
public sealed record AssetInfo(string Name, string Role, int Frames,
                               StripDirection Direction);

public static class AssetTable {
    public static readonly AssetInfo[] Known = {
        new("bg_1.dat", "main background variant 1", 1, StripDirection.Single),
        new("bg_2.dat", "main background variant 2", 1, StripDirection.Single),
        new("bg_3.dat", "main background variant 3", 1, StripDirection.Single),
        new("homepage_1.dat", "HOME button frames, variant 1", 3, StripDirection.Horizontal),
        new("homepage_2.dat", "HOME button frames, variant 2", 3, StripDirection.Horizontal),
        new("homepage_3.dat", "HOME button frames, variant 3", 3, StripDirection.Horizontal),
        new("start.dat", "START button frames", 3, StripDirection.Horizontal),
        new("option.dat", "OPTION button frames", 3, StripDirection.Horizontal),
        new("exit.dat", "EXIT button frames", 3, StripDirection.Horizontal),
        new("guide.dat", "GUIDE button frames", 3, StripDirection.Horizontal),
        new("movie.dat", "MOVIE button frames", 3, StripDirection.Horizontal),
        new("patch.dat", "patch plate", 1, StripDirection.Single),
        new("window_update.dat", "update window caption", 1, StripDirection.Single),
        new("window_option.dat", "option window caption", 1, StripDirection.Single),
        new("window_close.dat", "window close button", 1, StripDirection.Single),
        new("soundbox.dat", "sound checkbox frames", 2, StripDirection.Horizontal),
        new("config_box.dat", "config combo box", 1, StripDirection.Single),
        new("config_graphic.dat", "config graphic caption", 1, StripDirection.Single),
        new("config_resolution.dat", "config resolution caption", 1, StripDirection.Single),
        new("config_bright.dat", "config brightness caption", 1, StripDirection.Single),
        new("gauge.dat", "download gauge fill (stretched)", 1, StripDirection.Single),
        new("bitmap_g.dat", "download gauge strip", 1, StripDirection.Single),
        new("update_focus.dat", "article row hover plate", 1, StripDirection.Single),
        new("update_select.dat", "article row selection plate", 1, StripDirection.Single),
        new("scroll_up.dat", "scrollbar up arrow frames", 3, StripDirection.Horizontal),
        new("scroll_down.dat", "scrollbar down arrow frames", 3, StripDirection.Horizontal),
        new("scroll_move.dat", "scrollbar thumb", 1, StripDirection.Single),
        new("scroll_back.dat", "scrollbar track", 1, StripDirection.Single),
        new("new_scroll_down.dat", "config scrollbar arrow frames", 3, StripDirection.Vertical),
        new("bg_division_1.dat", "division background variant 1", 1, StripDirection.Single),
        new("bg_division_2.dat", "division background variant 2", 1, StripDirection.Single),
        new("bg_division_3.dat", "division background variant 3", 1, StripDirection.Single),
        new("division_select.dat", "division row selection", 1, StripDirection.Single),
        new("division_1.dat", "division row variant 1", 1, StripDirection.Single),
        new("division_2.dat", "division row variant 2", 1, StripDirection.Single),
        new("division_3.dat", "division row variant 3", 1, StripDirection.Single),
    };

    /// <summary>The launcher prefix every studio write must stay inside.</summary>
    public const string Folder = "Launcher\\";

    public static AssetInfo? Find(string name) {
        foreach (var info in Known) {
            if (info.Name.Equals(name, StringComparison.OrdinalIgnoreCase)) {
                return info;
            }
        }
        return null;
    }

    public static string EntryPath(string name) => Folder + name;
}

/// <summary>One asset slot as loaded from an archive.</summary>
public sealed class AssetEntry {
    public required AssetInfo Info { get; init; }
    public bool Present { get; set; }
    public byte[]? Bytes { get; set; }
    public int Width { get; set; }
    public int Height { get; set; }
    public int Bpp { get; set; }
    public bool Known { get; init; } = true;

    /// <summary>The packed form of an imported image, or null when untouched.</summary>
    public byte[]? EditedBytes { get; set; }
    public string? SourcePath { get; set; }
    public FitMode Fit { get; set; } = FitMode.Scale;

    public bool HasEdit => EditedBytes != null;

    /// <summary>The bytes the pack would write: the edit, else the original.</summary>
    public byte[]? CurrentBytes => EditedBytes ?? Bytes;

    public static AssetEntry Extra(string name) {
        var layout = FrameStrip.LayoutFor(name);
        return new AssetEntry {
            Info = new AssetInfo(name, "extra asset in the archive",
                                 layout.Frames, layout.Direction),
            Present = false,
            Bytes = null,
            Known = false,
        };
    }
}

/// <summary>
/// Reads the Launcher\ assets of an archive and keeps them in memory. The
/// whole set is a few megabytes, so a single read at open is enough.
/// </summary>
public sealed class AssetCatalog {
    public string ArchivePath { get; private set; } = string.Empty;
    public List<AssetEntry> Entries { get; } = [];

    public static AssetCatalog Load(Pk2Archive archive, string archivePath) {
        var catalog = new AssetCatalog { ArchivePath = archivePath };
        var found = new Dictionary<string, uint>(
            StringComparer.OrdinalIgnoreCase);
        foreach (var (name, size) in archive.EnumerateFolder("Launcher", "*.dat")) {
            found[name] = size;
        }

        foreach (var info in AssetTable.Known) {
            var entry = new AssetEntry { Info = info };
            if (found.Remove(info.Name, out var size)) {
                Fill(entry, archive, size);
            }
            catalog.Entries.Add(entry);
        }
        foreach (var (name, _) in found.OrderBy(pair => pair.Key,
                                                StringComparer.OrdinalIgnoreCase)) {
            var entry = AssetEntry.Extra(name);
            entry.Present = true;
            entry.Bytes = archive.Read(AssetTable.EntryPath(name));
            catalog.Entries.Add(entry);
        }
        return catalog;
    }

    private static void Fill(AssetEntry entry, Pk2Archive archive, uint size) {
        var bytes = archive.Read(AssetTable.EntryPath(entry.Info.Name));
        if (bytes == null) {
            return;
        }
        entry.Present = true;
        entry.Bytes = bytes;
        try {
            var image = BmpImage.Decode(bytes);
            entry.Width = image.Width;
            entry.Height = image.Height;
            entry.Bpp = image.Bpp;
        } catch (BmpFormatException) {
            // Reported by the inventory as an undecodable payload, never fatal.
        }
    }

    public string ToInventoryJson() {
        var items = Entries.Select(entry => {
            var layout = entry.Known
                ? (entry.Info.Frames, entry.Info.Direction)
                : FrameStrip.LayoutFor(entry.Info.Name);
            var direction = layout.Direction switch {
                StripDirection.Horizontal => "horizontal",
                StripDirection.Vertical => "vertical",
                _ => "single",
            };
            return
                "    {\"name\": " + Json.String(entry.Info.Name) +
                ", \"known\": " + (entry.Known ? "true" : "false") +
                ", \"present\": " + (entry.Present ? "true" : "false") +
                ", \"bytes\": " + (entry.Bytes?.Length ?? 0) +
                ", \"width\": " + entry.Width +
                ", \"height\": " + entry.Height +
                ", \"bpp\": " + entry.Bpp +
                ", \"frames\": " + layout.Frames +
                ", \"direction\": \"" + direction + "\"}";
        });
        return "{\n  \"archive\": " + Json.String(ArchivePath) +
               ",\n  \"assets\": [\n" + string.Join(",\n", items) +
               "\n  ]\n}";
    }
}

/// <summary>Minimal JSON string escaping for the inventory report.</summary>
public static class Json {
    public static string String(string text) {
        var result = new StringBuilder(text.Length + 2);
        result.Append('"');
        foreach (var ch in text) {
            switch (ch) {
                case '\\': result.Append("\\\\"); break;
                case '"': result.Append("\\\""); break;
                case '\n': result.Append("\\n"); break;
                case '\r': result.Append("\\r"); break;
                case '\t': result.Append("\\t"); break;
                default:
                    if (ch < ' ') {
                        result.Append("\\u");
                        result.Append(((int)ch).ToString("x4"));
                    } else {
                        result.Append(ch);
                    }
                    break;
            }
        }
        result.Append('"');
        return result.ToString();
    }
}
