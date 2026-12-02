using System.Windows;
using LauncherStudio.Interop;
using LauncherStudio.Views;

namespace LauncherStudio;

public partial class App : Application {
    protected override void OnStartup(StartupEventArgs e) {
        base.OnStartup(e);

        string? archive = null;
        string? output = null;
        string? page = null;
        string? variant = null;
        string? percent = null;
        bool check = false;
        bool selfCheck = false;
        bool render = false;
        for (int index = 0; index < e.Args.Length; index++) {
            if (e.Args[index] == "--check" && index + 1 < e.Args.Length) {
                check = true;
                archive = e.Args[++index];
            } else if (e.Args[index] == "--selfcheck" && index + 1 < e.Args.Length) {
                selfCheck = true;
                archive = e.Args[++index];
            } else if (e.Args[index] == "--render" && index + 4 < e.Args.Length) {
                render = true;
                archive = e.Args[++index];
                output = e.Args[++index];
                page = e.Args[++index];
                variant = e.Args[++index];
                percent = e.Args[++index];
            } else if (e.Args[index] == "--packselfcheck") {
                ConsoleHost.Attach();
                Shutdown(PackSelfCheckCommand.Run());
                return;
            } else if (e.Args[index] == "--apply" && index + 2 < e.Args.Length) {
                ConsoleHost.Attach();
                Shutdown(ApplyCommand.Run(e.Args[++index], e.Args[++index]));
                return;
            } else if (e.Args[index] == "--restore" && index + 1 < e.Args.Length) {
                ConsoleHost.Attach();
                Shutdown(ApplyCommand.RunRestore(e.Args[++index]));
                return;
            } else if (e.Args[index] == "--pk2" && index + 1 < e.Args.Length) {
                archive = e.Args[++index];
            }
        }

        if (check) {
            ConsoleHost.Attach();
            Shutdown(CheckCommand.Run(archive));
            return;
        }

        if (selfCheck) {
            ConsoleHost.Attach();
            Shutdown(SelfCheckCommand.Run(archive));
            return;
        }

        if (render) {
            ConsoleHost.Attach();
            Shutdown(RenderCommand.Run(archive, output, page, variant, percent));
            return;
        }

        var window = new MainWindow(archive);
        MainWindow = window;
        window.Show();
    }
}
