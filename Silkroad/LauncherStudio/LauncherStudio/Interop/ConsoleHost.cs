using System.Runtime.InteropServices;
using System.IO;

namespace LauncherStudio.Interop;

/// <summary>
/// Console plumbing for a GUI-subsystem executable. Scripts and shells that
/// redirect stdout hand the process a valid handle, so <see cref="Console"/>
/// works as is; an interactive shell does not, so the process attaches to the
/// parent console and reopens CONOUT$ (the same trade-off PK2ipinput makes).
/// </summary>
internal static class ConsoleHost {
    private const uint AttachParentProcess = 0xFFFFFFFF;

    public static void Attach() {
        if (Console.IsOutputRedirected) {
            return;
        }
        if (!AttachConsole(AttachParentProcess)) {
            return;
        }
        var stream = new FileStream("CONOUT$", FileMode.Open, FileAccess.Write,
                                    FileShare.Write);
        Console.SetOut(new StreamWriter(stream) { AutoFlush = true });
    }

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool AttachConsole(uint processId);
}
