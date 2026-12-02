using System.IO;
using System.Text;

namespace LauncherStudio.Models;

/// <summary>
/// Reads and writes <c>launcher\refresources.txt</c> row files in the native
/// `{ id, x, y, w, h },\t\t//name` shape, and imports rows into a
/// <see cref="LayoutDocument"/> by matching the row comments against known
/// asset keywords (the same names the reconstructed launcher loads).
/// </summary>
public static class SpecDocument {
    public static List<SpecRect> Load(string path) => Parse(File.ReadAllText(path));

    public static List<SpecRect> Parse(string text) =>
        SpecTable.Parse(text).Values.OrderBy(row => row.Id).ToList();

    public static void Save(string path, IEnumerable<SpecRect> rows) {
        var builder = new StringBuilder();
        builder.AppendLine("//window");
        builder.AppendLine("////////////////////////////////////////////////");
        foreach (var row in rows.Where(row => row.Id < 1000)) {
            AppendRow(builder, row);
        }
        builder.AppendLine();
        builder.AppendLine("////////////////////////////////////////////////");
        builder.AppendLine("//Controls");
        foreach (var row in rows.Where(row => row.Id >= 1000)) {
            AppendRow(builder, row);
        }
        File.WriteAllText(path, builder.ToString());
    }

    /// <summary>
    /// Maps spec rows onto layout pages: division rows onto the Division page
    /// (offset by the Division Select Window row, the native child-rect rule),
    /// download gauges onto the Download page (offset by the Download Page
    /// row), everything else onto Main.
    /// </summary>
    public static LayoutDocument ToLayout(IEnumerable<SpecRect> rows) {
        var document = new LayoutDocument();
        var ordered = rows.OrderBy(row => row.Id).ToList();
        var download = Find(ordered, "download page");
        var division = Find(ordered, "division select window");
        foreach (var row in ordered) {
            var (asset, kind, frames, direction) = Classify(row.Name);
            var page = LayoutDocument.MainPage;
            int x = row.X, y = row.Y;
            if (row.Name.Contains("division", StringComparison.OrdinalIgnoreCase) &&
                division != null) {
                page = LayoutDocument.DivisionPage;
                if (row.Id != division.Id) {
                    x += division.X;
                    y += division.Y;
                }
            } else if (row.Name.Contains("download", StringComparison.OrdinalIgnoreCase) &&
                       download != null) {
                page = LayoutDocument.DownloadPage;
                if (row.Id != download.Id) {
                    x += download.X;
                    y += download.Y;
                }
            }
            bool articleViewer = IsArticleViewer(row);
            document.Page(page).Add(new LayoutObject {
                Id = row.Id,
                Name = row.Name,
                Asset = asset,
                X = x,
                Y = y,
                Width = row.Width,
                Height = row.Height,
                Kind = kind,
                Frames = frames,
                Direction = direction,
                SourceX = articleViewer ? row.X : null,
                SourceY = articleViewer ? row.Y : null,
                SourceWidth = articleViewer ? row.Width : null,
                SourceHeight = articleViewer ? row.Height : null,
            });
        }
        return document;
    }

    /// <summary>The article page is a 1:1 slice of the launcher background
    /// (Dialogs.cpp: SetBackground at 15,99), so its crop is its own rect.</summary>
    private static bool IsArticleViewer(SpecRect row) =>
        row.Name.Contains("article viewer", StringComparison.OrdinalIgnoreCase);

    /// <summary>
    /// Writes the layout back as spec rows. Division-page objects (except the
    /// bg_division window itself) and Download-page gauges are written
    /// relative to their anchor window, inverting <see cref="ToLayout"/>; the
    /// spec format has no page column, so page membership is recovered from
    /// the row names on import.
    /// </summary>
    public static List<SpecRect> FromLayout(LayoutDocument document) {
        var rows = new List<SpecRect>();
        foreach (var (pageName, objects) in document.Pages) {
            var anchor = AnchorFor(pageName, objects);
            foreach (var obj in objects.OrderBy(obj => obj.Id)) {
                int x = obj.X, y = obj.Y;
                if (anchor != null && !ReferenceEquals(obj, anchor)) {
                    x -= anchor.X;
                    y -= anchor.Y;
                }
                rows.Add(new SpecRect(obj.Id, x, y, obj.Width, obj.Height, obj.Name));
            }
        }
        return rows.OrderBy(row => row.Id).ToList();
    }

    /// <summary>The window other objects on the page are positioned against.</summary>
    private static LayoutObject? AnchorFor(string pageName, List<LayoutObject> objects) {
        if (pageName == LayoutDocument.DivisionPage) {
            return objects.FirstOrDefault(obj =>
                obj.Asset.Contains("bg_division", StringComparison.OrdinalIgnoreCase));
        }
        if (pageName == LayoutDocument.DownloadPage) {
            return objects.FirstOrDefault(obj =>
                obj.Asset.Contains("bitmap_g", StringComparison.OrdinalIgnoreCase));
        }
        return null;
    }

    /// <summary>Keyword rules over the row comments, in priority order.</summary>
    private static readonly (string Keyword, string Asset, ObjectKind Kind,
                             int Frames, StripDirection Direction)[] Rules = [
        ("mainwindow", "bg_{v}.dat", ObjectKind.Background, 1, StripDirection.Single),
        ("article viewer", "bg_{v}.dat", ObjectKind.Image, 1, StripDirection.Single),
        ("download progress", "gauge.dat", ObjectKind.Gauge, 1, StripDirection.Single),
        ("download page", "bitmap_g.dat", ObjectKind.Image, 1, StripDirection.Single),
        ("division select window", "bg_division_{v}.dat", ObjectKind.Image, 1, StripDirection.Single),
        ("division select scroll", "new_scroll_down.dat", ObjectKind.Image, 3, StripDirection.Vertical),
        ("home", "homepage_{v}.dat", ObjectKind.Button, 3, StripDirection.Horizontal),
        ("start", "start.dat", ObjectKind.Button, 3, StripDirection.Horizontal),
        ("option", "option.dat", ObjectKind.Button, 3, StripDirection.Horizontal),
        ("guide", "guide.dat", ObjectKind.Button, 3, StripDirection.Horizontal),
        ("movie", "movie.dat", ObjectKind.Button, 3, StripDirection.Horizontal),
        ("exit", "exit.dat", ObjectKind.Button, 3, StripDirection.Horizontal),
        ("headline", "update_focus.dat", ObjectKind.Image, 1, StripDirection.Single),
        ("scroll", "new_scroll_down.dat", ObjectKind.Image, 3, StripDirection.Vertical),
        ("patch", "patch.dat", ObjectKind.Image, 1, StripDirection.Single),
        ("window_close", "window_close.dat", ObjectKind.Image, 1, StripDirection.Single),
        ("window_update", "window_update.dat", ObjectKind.Image, 1, StripDirection.Single),
        ("window_option", "window_option.dat", ObjectKind.Image, 1, StripDirection.Single),
        ("soundbox", "soundbox.dat", ObjectKind.Image, 2, StripDirection.Horizontal),
        ("config", "config_box.dat", ObjectKind.Image, 1, StripDirection.Single),
    ];

    private static (string Asset, ObjectKind Kind, int Frames, StripDirection Direction)
        Classify(string name) {
        foreach (var (keyword, asset, kind, frames, direction) in Rules) {
            if (name.Contains(keyword, StringComparison.OrdinalIgnoreCase)) {
                return (asset, kind, frames, direction);
            }
        }
        return ("", ObjectKind.Image, 1, StripDirection.Single);
    }

    private static SpecRect? Find(IEnumerable<SpecRect> rows, string keyword) =>
        rows.FirstOrDefault(row => row.Name.Contains(keyword, StringComparison.OrdinalIgnoreCase));

    private static void AppendRow(StringBuilder builder, SpecRect row) {
        builder.Append("{ ").Append(row.Id).Append(", ")
            .Append(row.X).Append(", ").Append(row.Y).Append(", ")
            .Append(row.Width).Append(", ").Append(row.Height)
            .Append(" },\t\t//").AppendLine(row.Name);
    }
}
