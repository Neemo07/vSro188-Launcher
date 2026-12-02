using System.IO;
using LauncherStudio.Interop;

namespace LauncherStudio.Models;

/// <summary>
/// One open archive through the shipped file manager. Writes are restricted to
/// the launcher asset folder: the studio must never touch SV.T, GATEPORT.TXT,
/// DIVISIONINFO.TXT or anything else.
/// </summary>
public sealed class Pk2Archive : IDisposable {
    private GfxFileManager? _files;
    private string _archivePath = string.Empty;

    public string ArchivePath => _archivePath;

    public void Open(string archivePath, bool writable) {
        Close();
        if (!File.Exists(archivePath)) {
            throw new FileNotFoundException("archive not found", archivePath);
        }
        _files = GfxFileManager.Load(ResolveDll(archivePath));
        if (!_files.OpenContainer(archivePath, writable)) {
            _files.Dispose();
            _files = null;
            throw new IOException(writable
                ? "the archive is locked (close the launcher and retry), or read-only"
                : "OpenContainer failed");
        }
        _archivePath = archivePath;
    }

    /// <summary>Beside the archive, then beside this executable.</summary>
    public static string ResolveDll(string archivePath) {
        var besideArchive = Path.Combine(
            Path.GetDirectoryName(Path.GetFullPath(archivePath)) ?? ".",
            "GFXFileManager.dll");
        if (File.Exists(besideArchive)) {
            return besideArchive;
        }
        var exeDirectory = AppContext.BaseDirectory;
        var besideExe = Path.Combine(exeDirectory, "GFXFileManager.dll");
        if (File.Exists(besideExe)) {
            return besideExe;
        }
        return besideArchive;
    }

    /// <summary>Creates an empty encrypted container (test fixture).</summary>
    public static void CreateThrowaway(string archivePath, string dllPath) {
        using var files = GfxFileManager.Load(dllPath);
        if (!files.CreateContainer(archivePath)) {
            throw new IOException($"CreateContainer failed: {archivePath}");
        }
    }

    /// <summary>Reads an entry; null when the archive does not hold it.</summary>
    public byte[]? Read(string entryPath) {
        EnsureOpen();
        return _files!.Read(entryPath);
    }

    public void Write(string entryPath, byte[] data) {
        EnsureOpen();
        if (!entryPath.StartsWith(AssetTable.Folder, StringComparison.OrdinalIgnoreCase) ||
            !entryPath.EndsWith(".dat", StringComparison.OrdinalIgnoreCase)) {
            throw new InvalidOperationException(
                $"the studio only writes {AssetTable.Folder}*.dat entries, not {entryPath}");
        }
        _files!.Write(entryPath, data);
    }

    public List<(string Name, uint Size)> Enumerate(string pattern) {
        EnsureOpen();
        return _files!.Enumerate(pattern);
    }

    /// <summary>Enumerates a folder inside the archive (the DLL glob is
    /// relative to the current container directory).</summary>
    public List<(string Name, uint Size)> EnumerateFolder(string folder, string pattern) {
        EnsureOpen();
        return _files!.EnumerateFolder(folder, pattern);
    }

    private void EnsureOpen() {
        if (_files == null) {
            throw new InvalidOperationException("no archive is open");
        }
    }

    public void Close() {
        _files?.Dispose();
        _files = null;
        _archivePath = string.Empty;
    }

    public void Dispose() => Close();
}
