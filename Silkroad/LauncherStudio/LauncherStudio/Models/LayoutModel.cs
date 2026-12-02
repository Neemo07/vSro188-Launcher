namespace LauncherStudio.Models;

/// <summary>What a placed object is, deciding how the renderer paints it.</summary>
public enum ObjectKind {
    /// <summary>Stretches its asset over the whole canvas (the launcher background).</summary>
    Background,
    /// <summary>A button strip; frame 0 is drawn (native rest state).</summary>
    Button,
    /// <summary>A plain image, blitted or stretched into the rect.</summary>
    Image,
    /// <summary>A progress cell: black fill, gauge asset stretched to the percent.</summary>
    Gauge,
}

/// <summary>
/// One placed control on a layout page. The rect mirrors a refresources.txt
/// row; `Asset` may carry a `{v}` placeholder resolved to the bg/homepage
/// variant. The optional source rect crops the asset (the division rows
/// borrow background slices that way).
/// </summary>
public sealed class LayoutObject {
    public int Id { get; set; }
    public string Name { get; set; } = "";
    public string Asset { get; set; } = "";
    public int X { get; set; }
    public int Y { get; set; }
    public int Width { get; set; }
    public int Height { get; set; }
    public ObjectKind Kind { get; set; } = ObjectKind.Image;
    public int Frames { get; set; } = 1;
    public StripDirection Direction { get; set; } = StripDirection.Horizontal;
    public bool Visible { get; set; } = true;
    public int? SourceX { get; set; }
    public int? SourceY { get; set; }
    public int? SourceWidth { get; set; }
    public int? SourceHeight { get; set; }

    public bool HasSource => SourceWidth is > 0 && SourceHeight is > 0;

    public LayoutObject Clone() => new() {
        Id = Id, Name = Name, Asset = Asset, X = X, Y = Y,
        Width = Width, Height = Height, Kind = Kind, Frames = Frames,
        Direction = Direction, Visible = Visible, SourceX = SourceX,
        SourceY = SourceY, SourceWidth = SourceWidth, SourceHeight = SourceHeight,
    };
}

/// <summary>
/// An editable layout: the canvas size plus named pages of placed objects.
/// The native Main/Download/Division arrangements are templates; everything
/// on them can be moved, resized, added or deleted.
/// </summary>
public sealed class LayoutDocument {
    public const string MainPage = "Main";
    public const string DownloadPage = "Download";
    public const string DivisionPage = "Division";

    public int CanvasWidth { get; set; } = 700;
    public int CanvasHeight { get; set; } = 419;
    public Dictionary<string, List<LayoutObject>> Pages { get; set; } = [];

    public List<LayoutObject> Page(string name) {
        if (!Pages.TryGetValue(name, out var page)) {
            page = [];
            Pages[name] = page;
        }
        return page;
    }

    public LayoutDocument Clone() {
        var copy = new LayoutDocument {
            CanvasWidth = CanvasWidth,
            CanvasHeight = CanvasHeight,
        };
        foreach (var (name, objects) in Pages) {
            copy.Pages[name] = objects.Select(o => o.Clone()).ToList();
        }
        return copy;
    }

    /// <summary>The native launcher arrangement, from the ButtonRect rects and
    /// the spec rows the reconstructed C++ launcher paints.</summary>
    public static LayoutDocument Native() {
        var document = new LayoutDocument();
        document.Page(MainPage).AddRange(MainObjects(visibleStart: true));
        document.Page(DownloadPage).AddRange(MainObjects(visibleStart: false));
        document.Page(DownloadPage).AddRange([
            new LayoutObject {
                Id = 2, Name = "Download Strip", Asset = "bitmap_g.dat",
                X = 0, Y = 376, Width = 700, Height = 43, Kind = ObjectKind.Image,
            },
            new LayoutObject {
                Id = 7, Name = "Gauge Percent", Asset = "gauge.dat",
                X = 6, Y = 382, Width = 688, Height = 13, Kind = ObjectKind.Gauge,
            },
            new LayoutObject {
                Id = 8, Name = "Gauge File", Asset = "gauge.dat",
                X = 6, Y = 400, Width = 688, Height = 13, Kind = ObjectKind.Gauge,
            },
            new LayoutObject {
                Id = 3003, Name = "Patch Plate", Asset = "patch.dat",
                X = 526, Y = 345, Width = 168, Height = 31, Kind = ObjectKind.Image,
            },
        ]);
        document.Page(DivisionPage).AddRange(DivisionObjects());
        return document;
    }

    private static List<LayoutObject> MainObjects(bool visibleStart) {
        var objects = new List<LayoutObject> {
            new() {
                Id = 1, Name = "MainWindow", Asset = "bg_{v}.dat",
                X = 0, Y = 0, Width = 700, Height = 419, Kind = ObjectKind.Background,
            },
            new() {
                Id = 1000, Name = "Hompage Button", Asset = "homepage_{v}.dat",
                X = 540, Y = 13, Width = 148, Height = 33, Kind = ObjectKind.Button,
                Frames = 3,
            },
            new() {
                Id = 1001, Name = "Option Button", Asset = "option.dat",
                X = 35, Y = 348, Width = 103, Height = 23, Kind = ObjectKind.Button,
                Frames = 3,
            },
            new() {
                Id = 1002, Name = "Guide Button", Asset = "guide.dat",
                X = 155, Y = 348, Width = 115, Height = 23, Kind = ObjectKind.Button,
                Frames = 3,
            },
            new() {
                Id = 1003, Name = "Movie Button", Asset = "movie.dat",
                X = 284, Y = 348, Width = 115, Height = 23, Kind = ObjectKind.Button,
                Frames = 3,
            },
            new() {
                Id = 1004, Name = "Exit Button", Asset = "exit.dat",
                X = 425, Y = 348, Width = 91, Height = 23, Kind = ObjectKind.Button,
                Frames = 3,
            },
            new() {
                Id = 1005, Name = "Start Button", Asset = "start.dat",
                X = 526, Y = 345, Width = 168, Height = 30, Kind = ObjectKind.Button,
                Frames = 3, Visible = visibleStart,
            },
        };
        return objects;
    }

    private static List<LayoutObject> DivisionObjects() {
        var objects = new List<LayoutObject> {
            new() {
                Id = 9, Name = "Division Window", Asset = "bg_division_{v}.dat",
                X = 384, Y = 99, Width = 274, Height = 121, Kind = ObjectKind.Image,
            },
        };
        for (int row = 0; row < 3; row++) {
            objects.Add(new LayoutObject {
                Id = 2000 + row, Name = $"Division Row {row + 1}",
                Asset = "bg_division_{v}.dat",
                X = 384 + 3, Y = 99 + 50 + 24 * row, Width = 252, Height = 24,
                Kind = ObjectKind.Image,
                SourceX = 3, SourceY = 50 + 21 * row, SourceWidth = 252,
                SourceHeight = 24,
            });
        }
        objects.Add(new LayoutObject {
            Id = 3000, Name = "Division Select", Asset = "division_select.dat",
            X = 384 + 15, Y = 99 + 5, Width = 15, Height = 15, Kind = ObjectKind.Image,
        });
        return objects;
    }
}
