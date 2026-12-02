using System.IO;
using System.Text.RegularExpressions;

namespace LauncherStudio.Models;

public sealed record SpecRect(int Id, int X, int Y, int Width, int Height, string Name);

/// <summary>
/// The launcher's control geometry: launcher\refresources.txt rows in the
/// `{ id, x, y, w, h }, //name` format. The studio embeds a copy of the
/// committed fixture so it never depends on the checkout. Row 11 uses the
/// native `274-22` expression, which the parser evaluates.
/// </summary>
public static class SpecTable {
    private static readonly Regex Row = new(
        @"^\{\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*([-\d]+)\s*,\s*([-\d]+)\s*\}" +
        @"\s*,?\s*//\s*(.*)$",
        RegexOptions.Compiled);

    private static Dictionary<int, SpecRect>? _cached;

    public static IReadOnlyDictionary<int, SpecRect> Load() {
        if (_cached != null) {
            return _cached;
        }
        var assembly = typeof(SpecTable).Assembly;
        var resourceName = $"{assembly.GetName().Name}.Assets.Specs.refresources.txt";
        using var stream = assembly.GetManifestResourceStream(resourceName)
            ?? throw new InvalidOperationException($"embedded spec table {resourceName} missing");
        using var reader = new StreamReader(stream);
        _cached = Parse(reader.ReadToEnd());
        return _cached;
    }

    public static Dictionary<int, SpecRect> Parse(string text) {
        var table = new Dictionary<int, SpecRect>();
        foreach (var line in text.Split('\n')) {
            var match = Row.Match(line.TrimStart());
            if (!match.Success) {
                continue;
            }
            var id = int.Parse(match.Groups[1].Value);
            table[id] = new SpecRect(id,
                int.Parse(match.Groups[2].Value),
                int.Parse(match.Groups[3].Value),
                Evaluate(match.Groups[4].Value),
                Evaluate(match.Groups[5].Value),
                CleanName(match.Groups[6].Value.Trim()));
        }
        return table;
    }

    /// <summary>Misspellings and awkward names in the shipped fixture, fixed
    /// for display while the file itself is left untouched.</summary>
    private static readonly (string From, string To)[] NameFixes = [
        ("Hompage", "Home"),
        ("DIvision", "Division"),
        ("MainDlgExit Button", "Exit Button"),
        ("tool bar buttons", "Tool Bar Buttons"),
    ];

    public static string CleanName(string name) {
        foreach (var (from, to) in NameFixes) {
            name = name.Replace(from, to, StringComparison.OrdinalIgnoreCase);
        }
        return name;
    }

    private static int Evaluate(string expression) {
        int dash = expression.IndexOf('-');
        if (dash <= 0) {
            return int.Parse(expression);
        }
        return int.Parse(expression[..dash]) - int.Parse(expression[(dash + 1)..]);
    }
}
