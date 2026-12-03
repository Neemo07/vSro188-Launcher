using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Media;
using LauncherStudio.Interop;
using LauncherStudio.ViewModels;

namespace LauncherStudio.Views;

public partial class MainWindow : Window {
    public BrowserViewModel ViewModel { get; } = new();
    private double _zoom = 1.0;
    private LayoutObjectViewModel? _dragObject;
    private Point _lastDragPoint;

    public MainWindow(string? archivePath) {
        InitializeComponent();
        DataContext = ViewModel;
        SourceInitialized += (_, _) => WindowTheme.ApplyDarkTitleBar(this);
        Loaded += (_, _) => {
            if (!string.IsNullOrWhiteSpace(archivePath)) {
                ViewModel.LoadArchive(archivePath);
            }
        };
    }

    private void OnDragOver(object sender, DragEventArgs e) {
        e.Effects = e.Data.GetDataPresent(DataFormats.FileDrop)
            ? DragDropEffects.Copy
            : DragDropEffects.None;
        e.Handled = true;
    }

    private void OnDrop(object sender, DragEventArgs e) {
        if (e.Data.GetData(DataFormats.FileDrop) is not string[] paths || paths.Length == 0) {
            return;
        }
        if (ViewModel.Selected == null) {
            ViewModel.ShowStatus("Select an asset slot, then drop the image on it.");
            return;
        }
        ViewModel.ApplyImageFile(ViewModel.Selected.Name, paths[0],
                                  ViewModel.Selected.Entry.Fit);
    }

    private void OnZoomChanged(object sender, SelectionChangedEventArgs e) {
        if (sender is ComboBox { SelectedItem: ComboBoxItem item } &&
            item.Tag is string tag && double.TryParse(tag, out var zoom)) {
            _zoom = zoom;
            LayoutCanvas.LayoutTransform = new ScaleTransform(_zoom, _zoom);
        }
    }

    private void OnCanvasMouseDown(object sender, MouseButtonEventArgs e) {
        ViewModel.SelectedObject = null;
    }

    private void OnObjectMouseDown(object sender, MouseButtonEventArgs e) {
        if (sender is FrameworkElement { DataContext: LayoutObjectViewModel obj }) {
            ViewModel.SelectedObject = obj;
            ViewModel.BeginGesture();
            _dragObject = obj;
            _lastDragPoint = e.GetPosition(LayoutCanvas);
            ((UIElement)sender).CaptureMouse();
            e.Handled = true;
        }
    }

    private void OnObjectMouseMove(object sender, MouseEventArgs e) {
        if (_dragObject == null) {
            return;
        }
        if (e.LeftButton != MouseButtonState.Pressed) {
            _dragObject = null;
            ViewModel.EndGesture();
            return;
        }
        var position = e.GetPosition(LayoutCanvas);
        ViewModel.MoveObject(_dragObject,
                             (position.X - _lastDragPoint.X) / _zoom,
                             (position.Y - _lastDragPoint.Y) / _zoom);
        _lastDragPoint = position;
        e.Handled = true;
    }

    private void OnObjectMouseUp(object sender, MouseButtonEventArgs e) {
        ViewModel.EndGesture();
        if (_dragObject != null && sender is UIElement element) {
            _dragObject = null;
            element.ReleaseMouseCapture();
            e.Handled = true;
        }
    }

    private void OnResizeStarted(object sender, DragStartedEventArgs e) {
        if (sender is Thumb { DataContext: LayoutObjectViewModel obj }) {
            ViewModel.SelectedObject = obj;
            ViewModel.BeginGesture();
            ViewModel.BeginResize(obj);
            e.Handled = true;
        }
    }

    private void OnResizeDrag(object sender, DragDeltaEventArgs e) {
        if (sender is Thumb { DataContext: LayoutObjectViewModel obj, Tag: string tag }) {
            ViewModel.ResizeObject(obj, tag,
                                   e.HorizontalChange / _zoom,
                                   e.VerticalChange / _zoom);
            e.Handled = true;
        }
    }

    private void OnResizeCompleted(object sender, DragCompletedEventArgs e) {
        ViewModel.EndGesture();
        e.Handled = true;
    }
}
