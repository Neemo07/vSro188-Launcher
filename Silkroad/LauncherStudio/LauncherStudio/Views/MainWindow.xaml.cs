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
}
