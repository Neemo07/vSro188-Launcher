using System.Windows;
using LauncherStudio.Interop;
using LauncherStudio.Views;

namespace LauncherStudio;

public partial class App : Application {
    protected override void OnStartup(StartupEventArgs e) {
        base.OnStartup(e);

        string? archive = null;
        bool check = false;
        for (int index = 0; index < e.Args.Length; index++) {
            if (e.Args[index] == "--check" && index + 1 < e.Args.Length) {
                check = true;
                archive = e.Args[++index];
            } else if (e.Args[index] == "--pk2" && index + 1 < e.Args.Length) {
                archive = e.Args[++index];
            }
        }

        if (check) {
            ConsoleHost.Attach();
            Shutdown(CheckCommand.Run(archive));
            return;
        }

        var window = new MainWindow(archive);
        MainWindow = window;
        window.Show();
    }
}
