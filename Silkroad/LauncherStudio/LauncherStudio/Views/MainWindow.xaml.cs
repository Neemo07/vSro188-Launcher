using System.Windows;
using LauncherStudio.ViewModels;

namespace LauncherStudio.Views;

public partial class MainWindow : Window {
    public BrowserViewModel ViewModel { get; } = new();

    public MainWindow(string? archivePath) {
        InitializeComponent();
        DataContext = ViewModel;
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
}
