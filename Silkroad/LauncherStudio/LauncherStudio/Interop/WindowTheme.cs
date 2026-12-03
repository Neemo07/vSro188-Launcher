using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Interop;

namespace LauncherStudio.Interop;

/// <summary>Asks DWM for a dark title bar; ignored on builds without the attribute.</summary>
public static class WindowTheme {
    public static void ApplyDarkTitleBar(Window window) {
        var handle = new WindowInteropHelper(window).Handle;
        if (handle == IntPtr.Zero) {
            return;
        }
        int enabled = 1;
        _ = DwmSetWindowAttribute(handle, 20, ref enabled, sizeof(int));
    }

    [DllImport("dwmapi.dll")]
    private static extern int DwmSetWindowAttribute(IntPtr hwnd, int attribute,
                                                    ref int value, int size);
}
