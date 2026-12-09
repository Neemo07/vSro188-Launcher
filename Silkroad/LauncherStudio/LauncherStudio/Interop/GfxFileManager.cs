using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace LauncherStudio.Interop;

/// <summary>
/// Loader and vtable bridge for the shared-build GFXFileManager.dll
/// (interface 0x1007). The pk2 format is never re-implemented: every archive
/// operation goes through this DLL, loaded from beside this executable only.
/// The native exes link the same sources in statically instead.
///
/// The 56-slot interface is a C++ vtable, so every slot delegate carries the
/// object pointer as its explicit first argument (the same way pk2io.py calls
/// the slots from ctypes).
/// </summary>
public sealed class GfxFileManager : IDisposable {
    private const int DllVersion = 0x1007;
    private const int ModeFileManager = 1;
    private const string Password = "169841";
    private const uint GenericRead = 0x80000000;
    public const byte EntryTypeFile = 2;

    // Slot indices mirror GFXFileManager_x64/include/GFXFileManager/IFileManager.hpp.
    private const int SlotCreateContainer = 3;
    private const int SlotOpenContainer = 4;
    private const int SlotCloseContainer = 5;
    private const int SlotOpen = 11;
    private const int SlotCreate = 15;
    private const int SlotClose = 17;
    private const int SlotRead = 18;
    private const int SlotWrite = 19;
    private const int SlotResetDirectory = 26;
    private const int SlotSetDirectory = 27;
    private const int SlotFindFirstFile = 31;
    private const int SlotFindNextFile = 32;
    private const int SlotFindClose = 33;
    private const int SlotGetFileSize = 35;

    // Caller-allocated search-handle buffer and SFindFileData record size,
    // per kSearchHandleSize and the struct layout in the same header.
    private const int SearchHandleBytes = 0x390;
    private const int FindDataBytes = 448;
    private const int FindDataSizeOffset = 32;
    private const int FindDataTypeOffset = 36;
    private const int FindDataNameOffset = 37;

    private nint _module;
    private nint _object;
    private nint _vtable;

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int CreateObjectDelegate(int mode, out IntPtr obj, int version);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int ReleaseDelegate(IntPtr obj);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int StringStringIntDelegate(nint self, string name, string password,
                                                 int flags);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int NoArgDelegate(nint self);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int OpenDelegate(nint self, string name, uint access, uint flags);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int CreateDelegate(nint self, string name, uint size);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int CloseFileDelegate(nint self, int handle);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int ReadDelegate(nint self, int handle, byte[] buffer, uint bytes,
                                      out uint read);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int WriteDelegate(nint self, int handle, byte[] buffer, uint bytes,
                                       out uint written);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate uint GetFileSizeDelegate(nint self, int handle, IntPtr high);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate IntPtr FindFirstDelegate(nint self, IntPtr handle, string pattern,
                                              IntPtr data);

    // FindNextFile(self, handle, data) and FindClose(self, handle) share this shape.
    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int FindStepDelegate(nint self, IntPtr handle, IntPtr data);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int SetDirectoryDelegate(nint self, string name);

    public static GfxFileManager Load(string dllPath) {
        if (!File.Exists(dllPath)) {
            throw new FileNotFoundException("GFXFileManager.dll not found", dllPath);
        }
        var manager = new GfxFileManager();
        try {
            manager.LoadModule(dllPath);
        } catch {
            manager.Dispose();
            throw;
        }
        return manager;
    }

    private void LoadModule(string dllPath) {
        _module = NativeLibrary.Load(dllPath);
        var create = GetFunction<CreateObjectDelegate>("GFXDllCreateObject");
        if (create(ModeFileManager, out var obj, DllVersion) != 0 || obj == IntPtr.Zero) {
            throw new InvalidOperationException(
                "GFXDllCreateObject failed (mode 1, version 0x1007)");
        }
        _object = obj;
        _vtable = Marshal.ReadIntPtr(_object);
    }

    private T GetFunction<T>(string export) where T : Delegate {
        var address = NativeLibrary.GetExport(_module, export);
        return Marshal.GetDelegateForFunctionPointer<T>(address);
    }

    private T Slot<T>(int index) where T : Delegate {
        if (_object == IntPtr.Zero) {
            throw new InvalidOperationException("the file manager is not loaded");
        }
        var address = Marshal.ReadIntPtr(_vtable, index * 8);
        return Marshal.GetDelegateForFunctionPointer<T>(address);
    }

    public bool CreateContainer(string archive) {
        return Slot<StringStringIntDelegate>(SlotCreateContainer)(
            _object, archive, Password, 0) != 0;
    }

    public bool OpenContainer(string archive, bool writable) {
        return Slot<StringStringIntDelegate>(SlotOpenContainer)(
            _object, archive, Password, writable ? 1 : 0) != 0;
    }

    public void CloseContainer() {
        if (_object == IntPtr.Zero) {
            return;
        }
        Slot<NoArgDelegate>(SlotCloseContainer)(_object);
    }

    /// <summary>Reads an entry; null when the archive does not hold it.</summary>
    public byte[]? Read(string name) {
        var handle = Slot<OpenDelegate>(SlotOpen)(_object, name, GenericRead, 0);
        if (handle < 0) {
            return null;
        }
        try {
            var size = Slot<GetFileSizeDelegate>(SlotGetFileSize)(_object, handle, IntPtr.Zero);
            var buffer = new byte[size];
            uint read = 0;
            if (size != 0 &&
                Slot<ReadDelegate>(SlotRead)(_object, handle, buffer, size, out read) == 0) {
                throw new InvalidOperationException($"read failed: {name}");
            }
            Array.Resize(ref buffer, (int)read);
            return buffer;
        } finally {
            Slot<CloseFileDelegate>(SlotClose)(_object, handle);
        }
    }

    public void Write(string name, byte[] data) {
        var handle = Slot<CreateDelegate>(SlotCreate)(_object, name, (uint)data.Length);
        if (handle < 0) {
            throw new InvalidOperationException($"Create failed: {name}");
        }
        try {
            if (data.Length != 0) {
                if (Slot<WriteDelegate>(SlotWrite)(_object, handle, data,
                                                   (uint)data.Length,
                                                   out var written) == 0 ||
                    written != data.Length) {
                    throw new InvalidOperationException($"write failed: {name}");
                }
            }
        } finally {
            Slot<CloseFileDelegate>(SlotClose)(_object, handle);
        }
    }

    public List<(string Name, uint Size)> Enumerate(string pattern) {
        var results = new List<(string, uint)>();
        var search = Marshal.AllocHGlobal(SearchHandleBytes);
        var data = Marshal.AllocHGlobal(FindDataBytes);
        try {
            Clear(search, SearchHandleBytes);
            Clear(data, FindDataBytes);
            var first = Slot<FindFirstDelegate>(SlotFindFirstFile)(
                _object, search, pattern, data);
            if (first == IntPtr.Zero) {
                return results;
            }
            try {
                for (;;) {
                    if (Marshal.ReadByte(data, FindDataTypeOffset) == EntryTypeFile) {
                        var name = ReadName(data);
                        if (name.Length != 0) {
                            var size = (uint)Marshal.ReadInt32(data, FindDataSizeOffset);
                            results.Add((name, size));
                        }
                    }
                    if (Slot<FindStepDelegate>(SlotFindNextFile)(_object, first, data) == 0) {
                        break;
                    }
                }
            } finally {
                Slot<FindStepDelegate>(SlotFindClose)(_object, first, data);
            }
        } finally {
            Marshal.FreeHGlobal(search);
            Marshal.FreeHGlobal(data);
        }
        return results;
    }

    /// <summary>
    /// Enumerates a folder inside the archive. The DLL glob is relative to the
    /// current container directory, so this temporarily switches directories
    /// (slot 27) and restores the root (slot 26) around the search.
    /// </summary>
    public List<(string Name, uint Size)> EnumerateFolder(string folder, string pattern) {
        if (Slot<SetDirectoryDelegate>(SlotSetDirectory)(_object, folder) == 0) {
            return [];
        }
        try {
            return Enumerate(pattern);
        } finally {
            Slot<NoArgDelegate>(SlotResetDirectory)(_object);
        }
    }

    private static void Clear(nint buffer, int bytes) {
        var zeros = new byte[bytes];
        Marshal.Copy(zeros, 0, buffer, bytes);
    }

    private static string ReadName(nint data) {
        var bytes = new List<byte>(90);
        for (int offset = FindDataNameOffset; offset < FindDataNameOffset + 89; offset++) {
            byte value = Marshal.ReadByte(data, offset);
            if (value == 0) {
                break;
            }
            bytes.Add(value);
        }
        return Encoding.Default.GetString(bytes.ToArray());
    }

    public void Dispose() {
        if (_object != IntPtr.Zero) {
            CloseContainer();
            GetFunction<ReleaseDelegate>("GFXDllReleaseObject")(_object);
            _object = IntPtr.Zero;
        }
        if (_module != IntPtr.Zero) {
            NativeLibrary.Free(_module);
            _module = IntPtr.Zero;
        }
    }
}
