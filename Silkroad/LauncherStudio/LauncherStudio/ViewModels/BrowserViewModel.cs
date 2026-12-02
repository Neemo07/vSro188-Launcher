using System.Collections.ObjectModel;
using System.IO;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using LauncherStudio.Interop;
using LauncherStudio.Models;

namespace LauncherStudio.ViewModels;

/// <summary>One card in the asset browser.</summary>
public sealed class AssetTileViewModel {
    public AssetTileViewModel(AssetEntry entry) {
        Name = entry.Info.Name;
        Role = entry.Info.Role;
        Present = entry.Present;
        SizeBytes = entry.Bytes?.Length ?? 0;
        Dimensions = entry.Width > 0 ? $"{entry.Width} x {entry.Height}" : "?";
        Frames = entry.Info.Frames == 1
            ? "single"
            : $"{entry.Info.Frames} x {entry.Info.Direction.ToString().ToLowerInvariant()}";
        Thumbnail = MakeThumbnail(entry.Bytes);
    }

    public string Name { get; }
    public string Role { get; }
    public bool Present { get; }
    public int SizeBytes { get; }
    public string Dimensions { get; }
    public string Frames { get; }
    public ImageSource? Thumbnail { get; }

    public string SizeText => $"{SizeBytes:N0} bytes";
    public string MissingText => Present ? "" : "missing";
    public string Summary => $"{Dimensions} - {Frames}";

    private static ImageSource? MakeThumbnail(byte[]? bytes) {
        if (bytes == null) {
            return null;
        }
        try {
            var stream = new MemoryStream(bytes);
            var frame = BitmapFrame.Create(stream, BitmapCreateOptions.None,
                                           BitmapCacheOption.OnLoad);
            frame.Freeze();
            return frame;
        } catch (Exception) {
            return null;
        }
    }
}

/// <summary>Drives the asset browser window.</summary>
public sealed class BrowserViewModel : ObservableObject {
    private string _archivePath = string.Empty;
    private string _status = "Open a Media.pk2 to begin.";

    public BrowserViewModel() {
        OpenArchive = new RelayCommand(_ => Browse());
    }

    public string ArchivePath {
        get => _archivePath;
        private set => Set(ref _archivePath, value);
    }

    public string Status {
        get => _status;
        private set => Set(ref _status, value);
    }

    public ObservableCollection<AssetTileViewModel> Assets { get; } = [];

    public RelayCommand OpenArchive { get; }

    public void LoadArchive(string path) {
        try {
            using var pk2 = new Pk2Archive();
            pk2.Open(path, writable: false);
            var catalog = AssetCatalog.Load(pk2, Path.GetFullPath(path));
            Assets.Clear();
            foreach (var entry in catalog.Entries) {
                Assets.Add(new AssetTileViewModel(entry));
            }
            ArchivePath = catalog.ArchivePath;
            var missing = catalog.Entries.Count(entry => entry.Known && !entry.Present);
            var extra = catalog.Entries.Count(entry => !entry.Known);
            Status = $"{Path.GetFileName(catalog.ArchivePath)}: " +
                     $"{Assets.Count} asset(s), {missing} known missing, {extra} extra";
        } catch (Exception exception) {
            Status = "Cannot read the archive: " + exception.Message;
        }
    }

    private void Browse() {
        var dialog = new Microsoft.Win32.OpenFileDialog {
            Title = "Select Media.pk2",
            Filter = "PK2 archive (*.pk2)|*.pk2|All files (*.*)|*.*",
        };
        if (dialog.ShowDialog() != true) {
            return;
        }
        LoadArchive(dialog.FileName);
    }
}
