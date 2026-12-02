using System.IO;
using LauncherStudio.Models;

namespace LauncherStudio.Interop;

/// <summary>
/// The headless render proof behind `LauncherStudio --render ARCHIVE OUT.bmp
/// [main|download|division] [variant] [percent]`: paints the mock from the
/// archive's own assets over the native template layout and writes a BMP the
/// verifiers can check pixel against pixel.
/// </summary>
internal static class RenderCommand {
    public static int Run(string? archive, string? output, string? pageName,
                          string? variantText, string? percentText) {
        if (string.IsNullOrWhiteSpace(archive) || string.IsNullOrWhiteSpace(output)) {
            Console.Error.WriteLine("FAIL: --render needs an archive and an output path");
            return 2;
        }
        try {
            var page = pageName?.ToLowerInvariant() switch {
                "download" => PreviewPage.Download,
                "division" => PreviewPage.Division,
                _ => PreviewPage.Main,
            };
            var variant = Math.Clamp(int.TryParse(variantText, out var parsedVariant)
                ? parsedVariant : 1, 1, 3);
            var percent = Math.Clamp(int.TryParse(percentText, out var parsedPercent)
                ? parsedPercent : 100, 0, 100);

            using var pk2 = new Pk2Archive();
            pk2.Open(archive, writable: false);
            var catalog = AssetCatalog.Load(pk2, Path.GetFullPath(archive));
            var assets = catalog.Entries
                .Where(entry => entry.Bytes != null)
                .ToDictionary(entry => entry.Info.Name, entry => entry.Bytes!);

            var canvas = LauncherRenderer.Render(assets, variant, page, percent);
            var document = LayoutDocument.Native();
            File.WriteAllBytes(output,
                BmpImage.FromBgra(document.CanvasWidth, document.CanvasHeight,
                                  24, null, canvas).Encode());
            Console.Out.WriteLine(
                $"rendered {page} variant {variant} percent {percent} -> {output}");
            return 0;
        } catch (Exception exception) {
            Console.Error.WriteLine("FAIL: " + exception.Message);
            return 1;
        }
    }
}
