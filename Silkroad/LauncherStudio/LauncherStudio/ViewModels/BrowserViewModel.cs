using System.Collections.ObjectModel;
using System.IO;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using LauncherStudio.Imaging;
using LauncherStudio.Interop;
using LauncherStudio.Models;

namespace LauncherStudio.ViewModels;

/// <summary>One card in the asset browser.</summary>
public sealed class AssetTileViewModel : ObservableObject {
    private readonly AssetEntry _entry;
    private ImageSource? _thumbnail;

    public AssetTileViewModel(AssetEntry entry) {
        _entry = entry;
        Refresh();
    }

    public string Name => _entry.Info.Name;
    public string Role => _entry.Info.Role;
    public bool Known => _entry.Known;
    public AssetEntry Entry => _entry;

    private bool _present;
    private int _sizeBytes;
    private string _dimensions = "?";
    private string _summary = "";
    private string _missingText = "";

    public bool Present {
        get => _present;
        private set => Set(ref _present, value);
    }

    public int SizeBytes {
        get => _sizeBytes;
        private set => Set(ref _sizeBytes, value);
    }

    public string Dimensions {
        get => _dimensions;
        private set => Set(ref _dimensions, value);
    }

    public string Summary {
        get => _summary;
        private set => Set(ref _summary, value);
    }

    public string MissingText {
        get => _missingText;
        private set => Set(ref _missingText, value);
    }

    public ImageSource? Thumbnail {
        get => _thumbnail;
        private set => Set(ref _thumbnail, value);
    }

    public string SizeText => $"{SizeBytes:N0} bytes";

    /// <summary>Re-reads the entry after an edit or a fresh import.</summary>
    public void Refresh() {
        var bytes = _entry.CurrentBytes;
        Present = _entry.Present || _entry.HasEdit;
        SizeBytes = bytes?.Length ?? 0;
        Dimensions = _entry.Width > 0 ? $"{_entry.Width} x {_entry.Height}" : "?";
        var frames = _entry.Info.Frames == 1
            ? "single"
            : $"{_entry.Info.Frames} x {_entry.Info.Direction.ToString().ToLowerInvariant()}";
        var edited = _entry.HasEdit ? " - edited" : "";
        Summary = $"{Dimensions} - {frames}{edited}";
        MissingText = Present ? "" : "missing";
        Thumbnail = MakeThumbnail(bytes);
    }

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

/// <summary>Drives the asset browser and editor window.</summary>
public sealed class BrowserViewModel : ObservableObject {
    private readonly Dictionary<string, AssetEntry> _entries = [];
    private string _archivePath = string.Empty;
    private string _status = "Open a Media.pk2 to begin.";
    private string _projectPath = string.Empty;
    private AssetTileViewModel? _selected;
    private int _frameIndex;
    private ImageSource? _preview;
    private string _editWarning = string.Empty;
    private bool _previewVisible;
    private int _previewPage;
    private int _previewVariant;
    private int _previewPercent = 60;
    private ImageSource? _windowPreview;

    public BrowserViewModel() {
        OpenArchive = new RelayCommand(_ => BrowseArchive());
        ReplaceImage = new RelayCommand(
            _ => ReplaceSelectedImage(), _ => Selected != null && Selected.Present);
        RevertEdit = new RelayCommand(
            _ => RevertSelected(), _ => Selected != null && Selected.Entry.HasEdit);
        SaveProject = new RelayCommand(_ => SaveProjectFile(), _ => Assets.Count > 0);
        OpenProject = new RelayCommand(_ => OpenProjectFile());
        PreviousFrame = new RelayCommand(
            _ => MoveFrame(-1), _ => Selected != null && Selected.Entry.Info.Frames > 1);
        NextFrame = new RelayCommand(
            _ => MoveFrame(1), _ => Selected != null && Selected.Entry.Info.Frames > 1);
        TogglePreview = new RelayCommand(_ => PreviewVisible = !PreviewVisible);
        Pack = new RelayCommand(_ => PackArchive(), _ => Assets.Count > 0);
        RestoreBackup = new RelayCommand(_ => RestoreArchive(), _ => Assets.Count > 0);
        ExportFolder = new RelayCommand(_ => ExportAssets(), _ => Assets.Count > 0);
    }

    public string ArchivePath {
        get => _archivePath;
        private set => Set(ref _archivePath, value);
    }

    public string Status {
        get => _status;
        private set => Set(ref _status, value);
    }

    public string ProjectPath {
        get => _projectPath;
        private set => Set(ref _projectPath, value);
    }

    public ObservableCollection<AssetTileViewModel> Assets { get; } = [];

    public AssetTileViewModel? Selected {
        get => _selected;
        set {
            if (Set(ref _selected, value)) {
                _frameIndex = 0;
                OnPropertyChanged(nameof(HasSelection));
                OnPropertyChanged(nameof(FitIndex));
                RefreshPreview();
            }
        }
    }

    public bool HasSelection => Selected != null;

    /// <summary>ComboBox index over the three fit modes of the selection.</summary>
    public int FitIndex {
        get => Selected == null ? 0 : (int)Selected.Entry.Fit;
        set {
            if (Selected == null) {
                return;
            }
            Selected.Entry.Fit = (FitMode)value;
            ReapplySelected();
            OnPropertyChanged(nameof(FitIndex));
        }
    }

    public string EditWarning {
        get => _editWarning;
        private set => Set(ref _editWarning, value);
    }

    public int FrameIndex {
        get => _frameIndex;
        set {
            if (Selected == null || value < 0 || value >= Selected.Entry.Info.Frames) {
                return;
            }
            if (Set(ref _frameIndex, value)) {
                RefreshPreview();
            }
        }
    }

    public ImageSource? Preview {
        get => _preview;
        private set => Set(ref _preview, value);
    }

    public RelayCommand OpenArchive { get; }
    public RelayCommand ReplaceImage { get; }
    public RelayCommand RevertEdit { get; }
    public RelayCommand SaveProject { get; }
    public RelayCommand OpenProject { get; }
    public RelayCommand PreviousFrame { get; }
    public RelayCommand NextFrame { get; }
    public RelayCommand TogglePreview { get; }
    public RelayCommand Pack { get; }
    public RelayCommand RestoreBackup { get; }
    public RelayCommand ExportFolder { get; }

    public bool PreviewVisible {
        get => _previewVisible;
        set {
            if (Set(ref _previewVisible, value)) {
                OnPropertyChanged(nameof(EditorVisible));
                RefreshWindowPreview();
            }
        }
    }

    public bool EditorVisible => !PreviewVisible;

    /// <summary>0 main, 1 download, 2 division.</summary>
    public int PreviewPage {
        get => _previewPage;
        set {
            if (Set(ref _previewPage, value)) {
                RefreshWindowPreview();
            }
        }
    }

    /// <summary>0-based combo index; the renderer uses the 1-based variant.</summary>
    public int PreviewVariant {
        get => _previewVariant;
        set {
            if (Set(ref _previewVariant, Math.Clamp(value, 0, 2))) {
                RefreshWindowPreview();
            }
        }
    }

    public int PreviewPercent {
        get => _previewPercent;
        set {
            if (Set(ref _previewPercent, Math.Clamp(value, 0, 100))) {
                RefreshWindowPreview();
            }
        }
    }

    public ImageSource? WindowPreview {
        get => _windowPreview;
        private set => Set(ref _windowPreview, value);
    }

    /// <summary>Renders the mock from the current asset set (edits included).</summary>
    public void RefreshWindowPreview() {
        if (!PreviewVisible) {
            return;
        }
        var assets = _entries.Values
            .Where(entry => entry.CurrentBytes != null)
            .ToDictionary(entry => entry.Info.Name, entry => entry.CurrentBytes!);
        try {
            var canvas = LauncherRenderer.Render(assets, _previewVariant + 1,
                                                 (PreviewPage)_previewPage,
                                                 _previewPercent);
            WindowPreview = MakeImage(
                BmpImage.FromBgra(LauncherRenderer.CanvasWidth,
                                  LauncherRenderer.CanvasHeight, 24, null, canvas)
                    .Encode());
        } catch (Exception exception) {
            Status = "Cannot render the preview: " + exception.Message;
        }
    }

    public void LoadArchive(string path) {
        try {
            using var pk2 = new Pk2Archive();
            pk2.Open(path, writable: false);
            var catalog = AssetCatalog.Load(pk2, Path.GetFullPath(path));
            _entries.Clear();
            Assets.Clear();
            foreach (var entry in catalog.Entries) {
                _entries[entry.Info.Name] = entry;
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

    public void ApplyImageFile(string assetName, string imagePath, FitMode fit) {
        if (!_entries.TryGetValue(assetName, out var entry)) {
            Status = $"Unknown asset: {assetName}";
            return;
        }
        try {
            var image = ImageDecoder.Load(imagePath);
            var result = AssetEditor.Apply(entry, image, fit);
            entry.EditedBytes = result.Bytes;
            entry.SourcePath = imagePath;
            entry.Fit = fit;
            EditWarning = result.Warning ?? string.Empty;
            RefreshTile(assetName);
            Status = $"{assetName}: imported {Path.GetFileName(imagePath)}" +
                     (result.Warning == null ? "" : $" ({result.Warning})");
        } catch (Exception exception) {
            Status = $"Cannot import {Path.GetFileName(imagePath)}: {exception.Message}";
        }
    }

    public void SaveProjectFile(string path) {
        try {
            var project = new StudioProject { Archive = ArchivePath };
            foreach (var tile in Assets.Where(tile => tile.Entry.HasEdit)) {
                var relative = project.AdoptImage(path, tile.Entry.SourcePath!,
                                                  tile.Name);
                project.Assets[tile.Name] =
                    new StudioProject.AssetEditRecord(relative, tile.Entry.Fit.ToString());
            }
            project.Save(path);
            ProjectPath = path;
            Status = $"Project saved: {Path.GetFileName(path)} " +
                     $"({project.Assets.Count} edited asset(s))";
        } catch (Exception exception) {
            Status = "Cannot save the project: " + exception.Message;
        }
    }

    public void LoadProjectFile(string path) {
        try {
            var project = StudioProject.Load(path);
            if (!File.Exists(project.Archive)) {
                Status = $"The project's archive is missing: {project.Archive}";
                return;
            }
            LoadArchive(project.Archive);
            ProjectPath = path;
            foreach (var (name, record) in project.Assets) {
                var source = project.ResolveImage(path, record.Source);
                if (!Enum.TryParse<FitMode>(record.Fit, out var fit)) {
                    fit = FitMode.Scale;
                }
                ApplyImageFile(name, source, fit);
            }
            Status = $"Project loaded: {Path.GetFileName(path)} " +
                     $"({project.Assets.Count} edited asset(s))";
        } catch (Exception exception) {
            Status = "Cannot open the project: " + exception.Message;
        }
    }

    private void RefreshTile(string assetName) {
        var tile = Assets.FirstOrDefault(item => item.Name == assetName);
        if (tile == null) {
            return;
        }
        tile.Refresh();
        if (tile == Selected) {
            _frameIndex = 0;
            RefreshPreview();
        }
        RefreshWindowPreview();
    }

    private void ReapplySelected() {
        var entry = Selected?.Entry;
        if (entry?.SourcePath == null || !File.Exists(entry.SourcePath)) {
            return;
        }
        ApplyImageFile(entry.Info.Name, entry.SourcePath, entry.Fit);
    }

    private void RefreshPreview() {
        if (Selected == null) {
            Preview = null;
            return;
        }
        var bytes = AssetEditor.FrameBytes(Selected.Entry, _frameIndex);
        Preview = MakeImage(bytes);
    }

    private void ReplaceSelectedImage() {
        if (Selected == null) {
            return;
        }
        var dialog = new Microsoft.Win32.OpenFileDialog {
            Title = $"Import an image for {Selected.Name}",
            Filter = "Images (*.png;*.bmp;*.jpg;*.jpeg;*.tif;*.tiff)|" +
                     "*.png;*.bmp;*.jpg;*.jpeg;*.tif;*.tiff|All files (*.*)|*.*",
        };
        if (dialog.ShowDialog() != true) {
            return;
        }
        ApplyImageFile(Selected.Name, dialog.FileName, Selected.Entry.Fit);
    }

    private void RevertSelected() {
        var entry = Selected?.Entry;
        if (entry == null) {
            return;
        }
        entry.EditedBytes = null;
        entry.SourcePath = null;
        EditWarning = string.Empty;
        RefreshTile(entry.Info.Name);
        Status = $"{entry.Info.Name}: reverted to the archive bytes.";
    }

    private void MoveFrame(int delta) {
        FrameIndex += delta;
    }

    private void PackArchive() {
        var edited = Assets.Count(tile => tile.Entry.HasEdit);
        if (edited == 0) {
            ShowStatus("No asset has been edited yet.");
            return;
        }
        var confirm = System.Windows.MessageBox.Show(
            $"Write {edited} edited asset(s) into the archive?\n\n" +
            "The previous bytes are backed up beside the archive and the write " +
            "is verified by reading them back.",
            "Silkroad Launcher Studio", MessageBoxButton.YesNo, MessageBoxImage.Question);
        if (confirm != MessageBoxResult.Yes) {
            return;
        }
        var catalog = BuildCatalogSnapshot();
        var report = Pk2Pack.Pack(ArchivePath, catalog);
        if (report.Error != null) {
            ShowStatus("Pack failed: " + report.Error);
            System.Windows.MessageBox.Show(
                "Pack failed: " + report.Error + "\n\nRestore the backup with " +
                Path.GetFileName(report.BackupPath) + " if the archive changed.",
                "Silkroad Launcher Studio", MessageBoxButton.OK, MessageBoxImage.Warning);
            return;
        }
        ShowStatus($"Packed {report.Written.Count} asset(s), verified: " +
                   string.Join(", ", report.Written));
    }

    private void RestoreArchive() {
        var confirm = System.Windows.MessageBox.Show(
            "Restore the last backup beside the archive?",
            "Silkroad Launcher Studio", MessageBoxButton.YesNo, MessageBoxImage.Question);
        if (confirm != MessageBoxResult.Yes) {
            return;
        }
        try {
            var report = Pk2Pack.Restore(ArchivePath);
            ShowStatus($"Restored {report.Restored.Count} asset(s) " +
                       $"({report.Skipped.Count} skipped).");
        } catch (Exception exception) {
            ShowStatus("Restore failed: " + exception.Message);
        }
    }

    private void ExportAssets() {
        var dialog = new Microsoft.Win32.OpenFolderDialog {
            Title = "Choose an export folder",
        };
        if (dialog.ShowDialog() != true) {
            return;
        }
        try {
            var count = Pk2Pack.ExportFolder(dialog.FolderName, BuildCatalogSnapshot());
            ShowStatus($"Exported {count} asset(s) to {dialog.FolderName}");
        } catch (Exception exception) {
            ShowStatus("Export failed: " + exception.Message);
        }
    }

    /// <summary>The pack operates on the entries as they are right now.</summary>
    private AssetCatalog BuildCatalogSnapshot() {
        var catalog = new AssetCatalog { ArchivePath = ArchivePath };
        catalog.Entries.AddRange(Assets.Select(tile => tile.Entry));
        return catalog;
    }

    public void ShowStatus(string text) => Status = text;

    private void BrowseArchive() {
        var dialog = new Microsoft.Win32.OpenFileDialog {
            Title = "Select Media.pk2",
            Filter = "PK2 archive (*.pk2)|*.pk2|All files (*.*)|*.*",
        };
        if (dialog.ShowDialog() != true) {
            return;
        }
        LoadArchive(dialog.FileName);
    }

    private void SaveProjectFile() {
        var dialog = new Microsoft.Win32.SaveFileDialog {
            Title = "Save the skin project",
            Filter = "Launcher Studio project (*.lstudio.json)|*.lstudio.json",
            FileName = "MySkin.lstudio.json",
        };
        if (dialog.ShowDialog() != true) {
            return;
        }
        SaveProjectFile(dialog.FileName);
    }

    private void OpenProjectFile() {
        var dialog = new Microsoft.Win32.OpenFileDialog {
            Title = "Open a skin project",
            Filter = "Launcher Studio project (*.lstudio.json)|*.lstudio.json",
        };
        if (dialog.ShowDialog() != true) {
            return;
        }
        LoadProjectFile(dialog.FileName);
    }

    private static ImageSource? MakeImage(byte[]? bytes) {
        if (bytes == null) {
            return null;
        }
        try {
            var frame = BitmapFrame.Create(new MemoryStream(bytes),
                                           BitmapCreateOptions.None,
                                           BitmapCacheOption.OnLoad);
            frame.Freeze();
            return frame;
        } catch (Exception) {
            return null;
        }
    }
}
