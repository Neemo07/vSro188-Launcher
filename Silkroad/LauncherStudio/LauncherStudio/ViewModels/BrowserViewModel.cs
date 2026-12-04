using System.Collections.ObjectModel;
using System.ComponentModel;
using System.IO;
using System.Windows;
using System.Windows.Data;
using System.Windows.Input;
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
    public AssetEntry Entry => _entry;

    private bool _present;
    private int _sizeBytes;
    private string _dimensions = "?";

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

    public ImageSource? Thumbnail {
        get => _thumbnail;
        private set => Set(ref _thumbnail, value);
    }

    public bool IsMissing => !Present;
    public bool IsEdited => _entry.HasEdit;
    public bool IsMultiFrame => _entry.Info.Frames > 1;
    public string FrameBadge => IsMultiFrame ? $"{_entry.Info.Frames} frames" : "";
    public string SizeShort => FormatSize(SizeBytes);

    /// <summary>Re-reads the entry after an edit or a fresh import.</summary>
    public void Refresh() {
        var bytes = _entry.CurrentBytes;
        Present = _entry.Present || _entry.HasEdit;
        SizeBytes = bytes?.Length ?? 0;
        Dimensions = _entry.Width > 0 ? $"{_entry.Width} × {_entry.Height}" : "?";
        OnPropertyChanged(nameof(IsMissing));
        OnPropertyChanged(nameof(IsEdited));
        OnPropertyChanged(nameof(SizeShort));
        Thumbnail = MakeThumbnail(AssetEditor.FrameBytes(_entry, 0));
    }

    private static string FormatSize(int bytes) => bytes switch {
        <= 0 => "-",
        < 1024 => $"{bytes} B",
        < 1024 * 1024 => $"{bytes / 1024.0:0.#} KB",
        _ => $"{bytes / (1024.0 * 1024.0):0.##} MB",
    };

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

/// <summary>One frame in the selected asset's strip.</summary>
public sealed class FrameTileViewModel {
    public FrameTileViewModel(int index, ImageSource? thumbnail) {
        Index = index;
        Thumbnail = thumbnail;
    }

    public int Index { get; }
    public string Label => $"Frame {Index}";
    public ImageSource? Thumbnail { get; }
}

/// <summary>Drives the asset browser and editor window.</summary>
public sealed class BrowserViewModel : ObservableObject {
    private readonly Dictionary<string, AssetEntry> _entries = [];
    private string _archivePath = string.Empty;
    private string _status = "Open a Media.pk2 to begin.";
    private string _search = string.Empty;
    private string _projectPath = string.Empty;
    private AssetTileViewModel? _selected;
    private FrameTileViewModel? _selectedFrame;
    private int _frameIndex;
    private ImageSource? _preview;
    private string _editWarning = string.Empty;
    private bool _layoutVisible;
    private double _sidePaneWidth = 380;
    private string _selectedPage = LayoutDocument.MainPage;
    private int _previewVariant;
    private int _previewPercent = 60;
    private ImageSource? _canvasImage;
    private LayoutObjectViewModel? _selectedObject;
    private int _addTemplateIndex;
    private readonly LayoutHistory _history = new();
    private LayoutDocument? _pendingGesture;
    private bool _gestureActive;
    private (int Width, int Height)? _resizeStart;

    /// <summary>The editable layout; replaced on archive open, project load
    /// and spec import, mutated by the canvas interactions.</summary>
    public LayoutDocument Layout { get; private set; } = LayoutDocument.Native();

    public IReadOnlyList<string> PageNames { get; } = [
        LayoutDocument.MainPage,
        LayoutDocument.DownloadPage,
        LayoutDocument.DivisionPage,
    ];

    /// <summary>Named add-object templates: the launcher's own controls.</summary>
    public sealed record ObjectTemplate(string Name, string Asset, ObjectKind Kind,
        int Frames, StripDirection Direction, int Width, int Height, int X, int Y,
        int? SourceX = null, int? SourceY = null);

    public static readonly ObjectTemplate[] ObjectTemplates = [
        new("Start Button", "start.dat", ObjectKind.Button, 3, StripDirection.Horizontal, 168, 30, 526, 345),
        new("Exit Button", "exit.dat", ObjectKind.Button, 3, StripDirection.Horizontal, 91, 23, 425, 348),
        new("Movie Button", "movie.dat", ObjectKind.Button, 3, StripDirection.Horizontal, 115, 23, 284, 348),
        new("Guide Button", "guide.dat", ObjectKind.Button, 3, StripDirection.Horizontal, 115, 23, 155, 348),
        new("Option Button", "option.dat", ObjectKind.Button, 3, StripDirection.Horizontal, 103, 23, 35, 348),
        new("Home Button", "homepage_{v}.dat", ObjectKind.Button, 3, StripDirection.Horizontal, 148, 33, 540, 13),
        new("Background", "bg_{v}.dat", ObjectKind.Background, 1, StripDirection.Single, 700, 419, 0, 0),
        new("Gauge", "gauge.dat", ObjectKind.Gauge, 1, StripDirection.Single, 688, 13, 6, 382),
        new("Patch Plate", "patch.dat", ObjectKind.Image, 1, StripDirection.Single, 168, 31, 526, 345),
        new("Division Window", "bg_division_{v}.dat", ObjectKind.Image, 1, StripDirection.Single, 274, 121, 384, 99),
        new("Article Viewer", "bg_{v}.dat", ObjectKind.Image, 1, StripDirection.Single, 332, 231, 15, 99, 15, 99),
        new("Article Headline", "update_focus.dat", ObjectKind.Image, 1, StripDirection.Single, 332, 17, 17, 21),
        new("Scroll", "new_scroll_down.dat", ObjectKind.Image, 3, StripDirection.Vertical, 18, 60, 12, 12),
        new("Image", "", ObjectKind.Image, 1, StripDirection.Single, 100, 40, 12, 12),
    ];

    public BrowserViewModel() {
        AssetsView = CollectionViewSource.GetDefaultView(Assets);
        AssetsView.Filter = MatchesSearch;
        OpenArchive = new RelayCommand(_ => BrowseArchive());
        ReplaceImage = new RelayCommand(
            _ => ReplaceSelectedImage(), _ => Selected != null && Selected.Present);
        RevertEdit = new RelayCommand(
            _ => RevertSelected(), _ => Selected != null && Selected.Entry.HasEdit);
        SaveProject = new RelayCommand(_ => SaveProjectFile(), _ => Assets.Count > 0);
        OpenProject = new RelayCommand(_ => OpenProjectFile());
        ClearSelection = new RelayCommand(_ => Selected = null);
        ToggleLayout = new RelayCommand(
            _ => LayoutVisible = !LayoutVisible, _ => Assets.Count > 0);
        AddObject = new RelayCommand(_ => AddTemplateObject());
        AddSelectedAsset = new RelayCommand(
            _ => AddAssetObject(), _ => Selected != null);
        DeleteObject = new RelayCommand(
            _ => DeleteSelectedObject(), _ => SelectedObject != null);
        ImportSpecs = new RelayCommand(_ => ImportSpecFile());
        ExportSpecs = new RelayCommand(_ => ExportSpecFile(), _ => Assets.Count > 0);
        ResetLayout = new RelayCommand(_ => ResetToNativeLayout());
        Undo = new RelayCommand(_ => UndoLast(), _ => _history.CanUndo);
        Redo = new RelayCommand(_ => RedoLast(), _ => _history.CanRedo);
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

    /// <summary>The browser's filtered view over <see cref="Assets"/>.</summary>
    public ICollectionView AssetsView { get; }

    public string Search {
        get => _search;
        set {
            if (Set(ref _search, value)) {
                AssetsView.Refresh();
                NotifyAssetViewChanged();
            }
        }
    }

    public bool SearchEmpty => string.IsNullOrWhiteSpace(_search);

    public int VisibleCount => AssetsView.Cast<object>().Count();

    public string VisibleSummary => Assets.Count == 0
        ? "No archive"
        : SearchEmpty
            ? $"{Assets.Count} assets"
            : $"{VisibleCount} of {Assets.Count} assets";

    public bool HasVisibleAssets => VisibleCount > 0;

    public bool HasNoVisibleAssets => !HasVisibleAssets;

    public string EmptyMessage => Assets.Count == 0
        ? "Open a Media.pk2 to browse launcher assets."
        : SearchEmpty
            ? "This archive has no launcher assets."
            : "No assets match this filter.";

    public AssetTileViewModel? Selected {
        get => _selected;
        set {
            if (Set(ref _selected, value)) {
                _frameIndex = 0;
                RebuildFrames();
                OnPropertyChanged(nameof(HasSelection));
                OnPropertyChanged(nameof(FitIndex));
                OnPropertyChanged(nameof(EditorVisible));
                OnPropertyChanged(nameof(SidePaneVisible));
                OnPropertyChanged(nameof(SidePaneWidth));
                OnPropertyChanged(nameof(SidePaneMinWidth));
            }
        }
    }

    /// <summary>Every frame of the selection, stacked for direct picking.</summary>
    public ObservableCollection<FrameTileViewModel> Frames { get; } = [];

    public FrameTileViewModel? SelectedFrame {
        get => _selectedFrame;
        set {
            if (Set(ref _selectedFrame, value) && value != null) {
                _frameIndex = value.Index;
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

    public ImageSource? Preview {
        get => _preview;
        private set => Set(ref _preview, value);
    }

    public RelayCommand OpenArchive { get; }
    public RelayCommand ReplaceImage { get; }
    public RelayCommand RevertEdit { get; }
    public RelayCommand SaveProject { get; }
    public RelayCommand OpenProject { get; }
    public RelayCommand ClearSelection { get; }
    public RelayCommand ToggleLayout { get; }
    public RelayCommand AddObject { get; }
    public RelayCommand AddSelectedAsset { get; }
    public RelayCommand DeleteObject { get; }
    public RelayCommand ImportSpecs { get; }
    public RelayCommand ExportSpecs { get; }
    public RelayCommand ResetLayout { get; }
    public RelayCommand Undo { get; }
    public RelayCommand Redo { get; }
    public RelayCommand Pack { get; }
    public RelayCommand RestoreBackup { get; }
    public RelayCommand ExportFolder { get; }

    public ObservableCollection<LayoutObjectViewModel> Objects { get; } = [];
    public ObservableCollection<string> AssetNames { get; } = [];

    /// <summary>Add-object template display names for the combo.</summary>
    public string[] TemplateNames { get; } =
        ObjectTemplates.Select(template => template.Name).ToArray();

    public bool LayoutVisible {
        get => _layoutVisible;
        set {
            if (Set(ref _layoutVisible, value)) {
                OnPropertyChanged(nameof(BrowserVisible));
                OnPropertyChanged(nameof(EditorVisible));
                OnPropertyChanged(nameof(SidePaneVisible));
                OnPropertyChanged(nameof(SidePaneWidth));
                OnPropertyChanged(nameof(SidePaneMinWidth));
                RenderPage();
            }
        }
    }

    public bool BrowserVisible => !LayoutVisible;

    public bool EditorVisible => !LayoutVisible && Selected != null;

    public bool SidePaneVisible => EditorVisible || LayoutVisible;

    /// <summary>Side-pane width; zero while both editor panes are hidden.</summary>
    public GridLength SidePaneWidth {
        get => new(SidePaneVisible ? _sidePaneWidth : 0);
        set {
            if (value.GridUnitType == GridUnitType.Pixel && value.Value > 0) {
                _sidePaneWidth = value.Value;
            }
        }
    }

    public double SidePaneMinWidth => SidePaneVisible ? 320 : 0;

    public string SelectedPage {
        get => _selectedPage;
        set {
            if (Set(ref _selectedPage, value)) {
                RebuildObjects();
                RenderPage();
            }
        }
    }

    /// <summary>0-based combo index over the add-object templates.</summary>
    public int AddTemplateIndex {
        get => _addTemplateIndex;
        set => Set(ref _addTemplateIndex, value);
    }

    public LayoutObjectViewModel? SelectedObject {
        get => _selectedObject;
        set {
            if (_selectedObject == value) {
                return;
            }
            if (_selectedObject != null) {
                _selectedObject.IsSelected = false;
            }
            _selectedObject = value;
            if (_selectedObject != null) {
                _selectedObject.IsSelected = true;
            }
            OnPropertyChanged(nameof(SelectedObject));
        }
    }

    /// <summary>0-based combo index; the renderer uses the 1-based variant.</summary>
    public int PreviewVariant {
        get => _previewVariant;
        set {
            if (Set(ref _previewVariant, Math.Clamp(value, 0, 2))) {
                RenderPage();
            }
        }
    }

    public int PreviewPercent {
        get => _previewPercent;
        set {
            if (Set(ref _previewPercent, Math.Clamp(value, 0, 100))) {
                RenderPage();
            }
        }
    }

    public int CanvasWidth {
        get => Layout.CanvasWidth;
        set {
            BeginUndo("canvasWidth");
            Layout.CanvasWidth = Math.Clamp(value, 64, 4096);
            OnPropertyChanged();
            RenderPage();
        }
    }

    public int CanvasHeight {
        get => Layout.CanvasHeight;
        set {
            BeginUndo("canvasHeight");
            Layout.CanvasHeight = Math.Clamp(value, 64, 4096);
            OnPropertyChanged();
            RenderPage();
        }
    }

    public ImageSource? CanvasImage {
        get => _canvasImage;
        private set => Set(ref _canvasImage, value);
    }

    /// <summary>Renders the edited page from the current asset set.</summary>
    public void RenderPage() {
        if (!LayoutVisible) {
            return;
        }
        var assets = _entries.Values
            .Where(entry => entry.CurrentBytes != null)
            .ToDictionary(entry => entry.Info.Name, entry => entry.CurrentBytes!);
        try {
            var canvas = LauncherRenderer.Render(assets, Layout, _selectedPage,
                                                 _previewVariant + 1, _previewPercent);
            CanvasImage = MakeImage(
                BmpImage.FromBgra(Layout.CanvasWidth, Layout.CanvasHeight,
                                  24, null, canvas).Encode());
        } catch (Exception exception) {
            Status = "Cannot render the layout: " + exception.Message;
        }
    }

    /// <summary>Rebuilds the object list for the selected page.</summary>
    private void RebuildObjects() {
        Objects.Clear();
        foreach (var model in Layout.Page(_selectedPage)) {
            Objects.Add(new LayoutObjectViewModel(model, RenderPage, BeginUndo));
        }
    }

    /// <summary>Opens a drag gesture: the first pixel that actually moves
    /// commits this snapshot as one undo entry.</summary>
    public void BeginGesture() {
        _gestureActive = true;
        _resizeStart = null;
        _pendingGesture = Layout.Clone();
    }

    /// <summary>Closes a drag gesture, dropping an untouched pending snapshot
    /// so a plain click leaves no undo entry behind.</summary>
    public void EndGesture() {
        _gestureActive = false;
        _resizeStart = null;
        _pendingGesture = null;
    }

    /// <summary>Records an undo checkpoint (property edits coalesce by tag).
    /// Suppressed during a drag so the whole movement stays one entry.</summary>
    public void BeginUndo(string tag) {
        if (_gestureActive) {
            return;
        }
        _history.Checkpoint(Layout, tag, coalesce: true);
        CommandManager.InvalidateRequerySuggested();
    }

    /// <summary>Records the rect a corner resize scales from.</summary>
    public void BeginResize(LayoutObjectViewModel obj) {
        _resizeStart = (obj.Width, obj.Height);
    }

    private void CommitPendingGesture() {
        if (_pendingGesture != null) {
            _history.Commit(_pendingGesture);
            _pendingGesture = null;
            CommandManager.InvalidateRequerySuggested();
        }
    }

    private void UndoLast() {
        if (_gestureActive) {
            return;
        }
        var state = _history.Undo(Layout);
        if (state != null) {
            RestoreLayout(state);
        }
    }

    private void RedoLast() {
        if (_gestureActive) {
            return;
        }
        var state = _history.Redo(Layout);
        if (state != null) {
            RestoreLayout(state);
        }
    }

    /// <summary>Drops the undo stacks after a document is swapped wholesale.</summary>
    private void ResetHistory() {
        _gestureActive = false;
        _pendingGesture = null;
        _resizeStart = null;
        _history.Clear();
        CommandManager.InvalidateRequerySuggested();
    }

    /// <summary>Swaps in a historical document, keeping the page and the
    /// selected object when they still exist.</summary>
    private void RestoreLayout(LayoutDocument document) {
        int? selectedId = SelectedObject?.Id;
        Layout = document;
        Layout.CanvasWidth = document.CanvasWidth;
        Layout.CanvasHeight = document.CanvasHeight;
        OnPropertyChanged(nameof(CanvasWidth));
        OnPropertyChanged(nameof(CanvasHeight));
        if (!PageNames.Contains(_selectedPage)) {
            _selectedPage = LayoutDocument.MainPage;
            OnPropertyChanged(nameof(SelectedPage));
        }
        RebuildObjects();
        SelectedObject = selectedId == null
            ? null
            : Objects.FirstOrDefault(obj => obj.Id == selectedId);
        RenderPage();
        CommandManager.InvalidateRequerySuggested();
    }

    /// <summary>Live canvas drag: moves the object by whole canvas pixels.</summary>
    public void MoveObject(LayoutObjectViewModel obj, double dx, double dy) {
        int oldX = obj.X, oldY = obj.Y;
        obj.X = Math.Clamp(obj.X + (int)Math.Round(dx),
                           -obj.Width + 8, Layout.CanvasWidth - 8);
        obj.Y = Math.Clamp(obj.Y + (int)Math.Round(dy),
                           -obj.Height + 8, Layout.CanvasHeight - 8);
        if (obj.X != oldX || obj.Y != oldY) {
            CommitPendingGesture();
        }
        RenderPage();
    }

    /// <summary>Live canvas drag: grows/shrinks the rect from the dragged
    /// edge; corner handles keep the aspect ratio the drag started with.</summary>
    public void ResizeObject(LayoutObjectViewModel obj, string handle,
                             double dx, double dy) {
        int ix = (int)Math.Round(dx);
        int iy = (int)Math.Round(dy);
        if (handle.Length == 2 && _resizeStart is (int startW, int startH) &&
            startW > 0 && startH > 0) {
            double scaleW = (startW + (handle.Contains('E') ? ix : -ix)) / (double)startW;
            double scaleH = (startH + (handle.Contains('S') ? iy : -iy)) / (double)startH;
            double scale = Math.Max(0.05, Math.Max(scaleW, scaleH));
            int newWidth = Math.Max(8, (int)Math.Round(startW * scale));
            int newHeight = Math.Max(8, (int)Math.Round(startH * scale));
            if (handle.Contains('W')) {
                obj.X += obj.Width - newWidth;
            }
            if (handle.Contains('N')) {
                obj.Y += obj.Height - newHeight;
            }
            obj.Width = newWidth;
            obj.Height = newHeight;
            CommitPendingGesture();
            RenderPage();
            return;
        }
        if (handle.Contains('W')) {
            int left = Math.Min(obj.X + ix, obj.X + obj.Width - 8);
            obj.Width += obj.X - left;
            obj.X = left;
        }
        if (handle.Contains('E')) {
            obj.Width = Math.Max(8, obj.Width + ix);
        }
        if (handle.Contains('N')) {
            int top = Math.Min(obj.Y + iy, obj.Y + obj.Height - 8);
            obj.Height += obj.Y - top;
            obj.Y = top;
        }
        if (handle.Contains('S')) {
            obj.Height = Math.Max(8, obj.Height + iy);
        }
        CommitPendingGesture();
        RenderPage();
    }

    private void AddTemplateObject() {
        if (AddTemplateIndex < 0 || AddTemplateIndex >= ObjectTemplates.Length) {
            return;
        }
        var template = ObjectTemplates[AddTemplateIndex];
        bool cropped = template.SourceX != null;
        AddObjectModel(new LayoutObject {
            Name = template.Name,
            Asset = template.Asset,
            Kind = template.Kind,
            Frames = template.Frames,
            Direction = template.Direction,
            Width = template.Width,
            Height = template.Height,
            X = template.X,
            Y = template.Y,
            SourceX = template.SourceX,
            SourceY = template.SourceY,
            SourceWidth = cropped ? template.Width : null,
            SourceHeight = cropped ? template.Height : null,
        });
    }

    private void AddAssetObject() {
        var entry = Selected?.Entry;
        if (entry == null) {
            return;
        }
        AddObjectModel(new LayoutObject {
            Name = Path.GetFileNameWithoutExtension(entry.Info.Name),
            Asset = entry.Info.Name,
            Kind = ObjectKind.Image,
            Frames = entry.Info.Frames,
            Direction = entry.Info.Direction,
            Width = entry.Width > 0 ? entry.Width : 100,
            Height = entry.Height > 0 ? entry.Height : 40,
            X = 12,
            Y = 12,
        });
    }

    private void AddObjectModel(LayoutObject model) {
        BeginUndo("addObject");
        model.Id = NextId();
        var page = Layout.Page(_selectedPage);
        page.Add(model);
        RebuildObjects();
        SelectedObject = Objects.Last();
        RenderPage();
        Status = $"Added {model.Name} to the {_selectedPage} page.";
    }

    private int NextId() {
        int id = 5000;
        foreach (var objects in Layout.Pages.Values) {
            foreach (var obj in objects) {
                id = Math.Max(id, obj.Id + 1);
            }
        }
        return id;
    }

    private void DeleteSelectedObject() {
        var obj = SelectedObject?.Model;
        if (obj == null) {
            return;
        }
        BeginUndo("deleteObject");
        Layout.Page(_selectedPage).Remove(obj);
        SelectedObject = null;
        RebuildObjects();
        RenderPage();
        Status = $"Deleted {obj.Name}.";
    }

    private void ResetToNativeLayout() {
        BeginUndo("resetLayout");
        Layout = LayoutDocument.Native();
        OnPropertyChanged(nameof(CanvasWidth));
        OnPropertyChanged(nameof(CanvasHeight));
        RebuildObjects();
        RenderPage();
    }

    private void ImportSpecFile() {
        var dialog = new Microsoft.Win32.OpenFileDialog {
            Title = "Import a refresources.txt",
            Filter = "Text files (*.txt)|*.txt|All files (*.*)|*.*",
        };
        if (dialog.ShowDialog() != true) {
            return;
        }
        try {
            BeginUndo("importSpecs");
            var imported = SpecDocument.ToLayout(SpecDocument.Load(dialog.FileName));
            Layout = imported;
            SelectedPage = LayoutDocument.MainPage;
            OnPropertyChanged(nameof(CanvasWidth));
            OnPropertyChanged(nameof(CanvasHeight));
            RebuildObjects();
            RenderPage();
            Status = $"Imported {imported.Pages.Values.Sum(page => page.Count)} spec row(s).";
        } catch (Exception exception) {
            Status = "Cannot import the spec file: " + exception.Message;
        }
    }

    private void ExportSpecFile() {
        var dialog = new Microsoft.Win32.SaveFileDialog {
            Title = "Save a refresources.txt",
            Filter = "Text files (*.txt)|*.txt",
            FileName = "refresources.txt",
        };
        if (dialog.ShowDialog() != true) {
            return;
        }
        try {
            SpecDocument.Save(dialog.FileName, SpecDocument.FromLayout(Layout));
            Status = $"Saved {Path.GetFileName(dialog.FileName)}.";
        } catch (Exception exception) {
            Status = "Cannot save the spec file: " + exception.Message;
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
            AssetNames.Clear();
            foreach (var name in _entries.Keys.OrderBy(name => name, StringComparer.OrdinalIgnoreCase)) {
                AssetNames.Add(name);
            }
            var missing = catalog.Entries.Count(entry => entry.Known && !entry.Present);
            var extra = catalog.Entries.Count(entry => !entry.Known);
            ResetToNativeLayout();
            ResetHistory();
            Status = $"{Path.GetFileName(catalog.ArchivePath)}: " +
                     $"{Assets.Count} asset(s), {missing} known missing, {extra} extra";
            AssetsView.Refresh();
            NotifyAssetViewChanged();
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
            var project = new StudioProject {
                Archive = ArchivePath,
                CanvasWidth = Layout.CanvasWidth,
                CanvasHeight = Layout.CanvasHeight,
            };
            foreach (var tile in Assets.Where(tile => tile.Entry.HasEdit)) {
                var relative = project.AdoptImage(path, tile.Entry.SourcePath!,
                                                  tile.Name);
                project.Assets[tile.Name] =
                    new StudioProject.AssetEditRecord(relative, tile.Entry.Fit.ToString());
            }
            foreach (var (pageName, objects) in Layout.Pages) {
                project.Pages[pageName] = objects.Select(obj => obj.Clone()).ToList();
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
            if (project.Pages.Count > 0) {
                Layout = new LayoutDocument {
                    CanvasWidth = project.CanvasWidth,
                    CanvasHeight = project.CanvasHeight,
                    Pages = project.Pages.ToDictionary(
                        pair => pair.Key,
                        pair => pair.Value.Select(obj => obj.Clone()).ToList()),
                };
                CanvasWidth = Layout.CanvasWidth;
                CanvasHeight = Layout.CanvasHeight;
                SelectedPage = LayoutDocument.MainPage;
                RebuildObjects();
                RenderPage();
            }
            ResetHistory();
            Status = $"Project loaded: {Path.GetFileName(path)} " +
                     $"({project.Assets.Count} edited asset(s))";
        } catch (Exception exception) {
            Status = "Cannot open the project: " + exception.Message;
        }
    }

    private bool MatchesSearch(object item) {
        if (item is not AssetTileViewModel tile) {
            return false;
        }
        var query = _search.Trim();
        return query.Length == 0 ||
               tile.Name.Contains(query, StringComparison.OrdinalIgnoreCase) ||
               tile.Role.Contains(query, StringComparison.OrdinalIgnoreCase);
    }

    private void NotifyAssetViewChanged() {
        OnPropertyChanged(nameof(SearchEmpty));
        OnPropertyChanged(nameof(VisibleCount));
        OnPropertyChanged(nameof(VisibleSummary));
        OnPropertyChanged(nameof(HasVisibleAssets));
        OnPropertyChanged(nameof(HasNoVisibleAssets));
        OnPropertyChanged(nameof(EmptyMessage));
    }

    private void RefreshTile(string assetName) {
        var tile = Assets.FirstOrDefault(item => item.Name == assetName);
        if (tile == null) {
            return;
        }
        tile.Refresh();
        if (tile == Selected) {
            _frameIndex = 0;
            RebuildFrames();
        }
        RenderPage();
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

    /// <summary>Rebuilds the frame strip and previews the first frame.</summary>
    private void RebuildFrames() {
        Frames.Clear();
        if (Selected == null) {
            SelectedFrame = null;
            Preview = null;
            return;
        }
        for (int index = 0; index < Selected.Entry.Info.Frames; index++) {
            Frames.Add(new FrameTileViewModel(
                index, MakeImage(AssetEditor.FrameBytes(Selected.Entry, index))));
        }
        if (Frames.Count == 0) {
            SelectedFrame = null;
            Preview = null;
        } else {
            SelectedFrame = Frames[0];
        }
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
