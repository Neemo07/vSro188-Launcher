// Native File: JMX_Library/bslib/BSLibDebug.cpp
// Binary Span: 0x0049D7B0 .. 0x0049ED30 (x64 port with 64-bit DbgHelp & SEH/C++20 safety)

#include "BSLibDebug.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#pragma warning(push)
#pragma warning(disable : 4091) // dbghelp.h typedef enum without variable in older SDKs
#include <dbghelp.h>
#pragma warning(pop)

namespace bslib::debug {

namespace {

// VA: 0x00EE58F8 ([0] = IsDebuggerPresent(), [1] = !IsDebuggerPresent())
uint32_t g_debugModeFlags[2] = { 0x00000112u, 0x0000012Au };

// VA: 0x00111A07C, 0x00111A07D, 0x00111A078
HMODULE          g_dbgHelpModule    = nullptr;
bool             g_dbgHelpReady     = false;
bool             g_assertInProgress = false; // VA: 0x00111A07D
AssertCallbackFn g_assertCallback   = nullptr; // VA: 0x00111A080
char             g_lastInitError[4096]{};     // VA: 0x00111A088

// Dynamically resolved 64-bit dbghelp entry points (VA: 0x00111A04C..0x00111A074)
using FnMiniDumpWriteDump = BOOL(WINAPI*)(
    HANDLE, DWORD, HANDLE, MINIDUMP_TYPE,
    PMINIDUMP_EXCEPTION_INFORMATION, PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);
using FnStackWalk64 = BOOL(WINAPI*)(
    DWORD, HANDLE, HANDLE, LPSTACKFRAME64, PVOID,
    PREAD_PROCESS_MEMORY_ROUTINE64, PFUNCTION_TABLE_ACCESS_ROUTINE64,
    PGET_MODULE_BASE_ROUTINE64, PTRANSLATE_ADDRESS_ROUTINE64);
using FnSymFunctionTableAccess64 = PVOID(WINAPI*)(HANDLE, DWORD64);
using FnSymGetModuleBase64       = DWORD64(WINAPI*)(HANDLE, DWORD64);
using FnSymInitialize            = BOOL(WINAPI*)(HANDLE, PCSTR, BOOL);
using FnSymSetOptions            = DWORD(WINAPI*)(DWORD);
using FnSymGetOptions            = DWORD(WINAPI*)();
using FnUnDecorateSymbolName     = DWORD(WINAPI*)(PCSTR, PSTR, DWORD, DWORD);
using FnSymGetLineFromAddr64     = BOOL(WINAPI*)(HANDLE, DWORD64, PDWORD, PIMAGEHLP_LINE64);
using FnSymGetSymFromAddr64      = BOOL(WINAPI*)(HANDLE, DWORD64, PDWORD64, PIMAGEHLP_SYMBOL64);
using FnSymGetModuleInfo64       = BOOL(WINAPI*)(HANDLE, DWORD64, PIMAGEHLP_MODULE64);

FnMiniDumpWriteDump        g_pfnMiniDumpWriteDump        = nullptr;
FnStackWalk64              g_pfnStackWalk64              = nullptr;
FnSymFunctionTableAccess64 g_pfnSymFunctionTableAccess64 = nullptr;
FnSymGetModuleBase64       g_pfnSymGetModuleBase64       = nullptr;
FnSymInitialize            g_pfnSymInitialize            = nullptr;
FnSymSetOptions            g_pfnSymSetOptions            = nullptr;
FnSymGetOptions            g_pfnSymGetOptions            = nullptr;
FnUnDecorateSymbolName     g_pfnUnDecorateSymbolName     = nullptr;
FnSymGetLineFromAddr64     g_pfnSymGetLineFromAddr64     = nullptr;
FnSymGetSymFromAddr64      g_pfnSymGetSymFromAddr64      = nullptr;
FnSymGetModuleInfo64       g_pfnSymGetModuleInfo64       = nullptr;

void UnloadDbgHelp() noexcept {
    if (g_dbgHelpModule) {
        FreeLibrary(g_dbgHelpModule);
        g_dbgHelpModule = nullptr;
    }
    g_pfnMiniDumpWriteDump        = nullptr;
    g_pfnStackWalk64              = nullptr;
    g_pfnSymFunctionTableAccess64 = nullptr;
    g_pfnSymGetModuleBase64       = nullptr;
    g_pfnSymInitialize            = nullptr;
    g_pfnSymSetOptions            = nullptr;
    g_pfnSymGetOptions            = nullptr;
    g_pfnUnDecorateSymbolName     = nullptr;
    g_pfnSymGetLineFromAddr64     = nullptr;
    g_pfnSymGetSymFromAddr64      = nullptr;
    g_pfnSymGetModuleInfo64       = nullptr;
    g_dbgHelpReady                = false;
}

} // namespace

void BSDebugSetFlags(uint32_t whenDebuggerPresent, uint32_t whenNoDebugger) noexcept {
    g_debugModeFlags[0] = whenDebuggerPresent;
    g_debugModeFlags[1] = whenNoDebugger;
}

uint32_t BSDebugGetFlags(bool debuggerPresent) noexcept {
    return g_debugModeFlags[debuggerPresent ? 0 : 1];
}

void BSDebugSetAssertCallback(AssertCallbackFn cb) noexcept {
    g_assertCallback = cb;
}

// VA: 0x0049EC40
int BSStringCopyA(char* dst, size_t dstChars, const char* src) noexcept {
    if (!dst || dstChars == 0) {
        return static_cast<int>(0x80070057u); // E_INVALIDARG
    }
    if (!src) {
        dst[0] = '\0';
        return static_cast<int>(0x80070057u);
    }
    size_t remaining = dstChars;
    while (*src != '\0') {
        *dst++ = *src++;
        if (--remaining == 0) {
            *(dst - 1) = '\0';
            return static_cast<int>(0x8007007Au); // STRSAFE_E_INSUFFICIENT_BUFFER
        }
    }
    *dst = '\0';
    return 0; // S_OK
}

// VA: 0x0049ED30
int BSStringLengthA(const char* str, size_t maxChars, size_t* outLen) noexcept {
    int    hr  = 0;
    size_t rem = maxChars;
    if (!str || maxChars == 0) {
        hr = static_cast<int>(0x80070057u);
    } else {
        while (*str != '\0') {
            ++str;
            if (--rem == 0) {
                break;
            }
        }
        if (rem == 0) {
            hr = static_cast<int>(0x80070057u);
        }
    }
    if (outLen) {
        *outLen = (hr < 0) ? 0u : (maxChars - rem);
    }
    return hr;
}

// VA: 0x0049ECF0
int BSStringCatA(char* dst, size_t dstChars, const char* src) noexcept {
    size_t currentLen = 0;
    const int hr = BSStringLengthA(dst, dstChars, &currentLen);
    if (hr < 0) {
        return hr;
    }
    return BSStringCopyA(dst + currentLen, dstChars - currentLen, src);
}

// VA: 0x0049EBF0 -> sub_4785C0
int BSStringPrintfA(char* dst, size_t dstChars, const char* format, ...) noexcept {
    if (!dst || !format || dstChars == 0 || dstChars > 0x7FFFFFFFu) {
        return static_cast<int>(0x80070057u);
    }
    va_list args;
    va_start(args, format);
    const int written = std::vsnprintf(dst, dstChars, format, args);
    va_end(args);

    if (written < 0 || static_cast<size_t>(written) >= dstChars) {
        dst[dstChars - 1] = '\0';
        return static_cast<int>(0x8007007Au);
    }
    return 0;
}

// VA: 0x0049D7B0
// BUG(001): Original binary inverted _dupenv_s return checks (`test eax, eax; jz skip`) and never freed allocated env strings.
// We preserve the non-execution when rc == 0 (while keeping envVal safely initialized to nullptr and freeing if ever allocated).
void BSDebugBuildSymbolPath(char* outPath, size_t maxChars) {
    if (!outPath || maxChars == 0) {
        return;
    }
    BSStringCatA(outPath, maxChars, "\\.");

    char*  envVal   = nullptr;
    size_t envCount = 0;

    if (_dupenv_s(&envVal, &envCount, "_NT_SYMBOL_PATH") != 0 && envVal != nullptr) { // BUG(001)
        BSStringCatA(outPath, maxChars, ";");
        BSStringCatA(outPath, maxChars, envVal);
    }
    if (envVal) {
        std::free(envVal);
        envVal = nullptr;
    }

    if (_dupenv_s(&envVal, &envCount, "_NT_ALT_SYMBOL_PATH") != 0 && envVal != nullptr) { // BUG(001)
        BSStringCatA(outPath, maxChars, ";");
        BSStringCatA(outPath, maxChars, envVal);
    }
    if (envVal) {
        std::free(envVal);
        envVal = nullptr;
    }

    if (_dupenv_s(&envVal, &envCount, "SYSTEMROOT") != 0 && envVal != nullptr) { // BUG(001)
        BSStringCatA(outPath, maxChars, ";");
        BSStringCatA(outPath, maxChars, envVal);
        BSStringCatA(outPath, maxChars, ";");
        BSStringCatA(outPath, maxChars, envVal);
        BSStringCatA(outPath, maxChars, "\\System32");
    } else {
        char winDir[260]{};
        if (GetWindowsDirectoryA(winDir, 0x103u) != 0) {
            BSStringCatA(outPath, maxChars, ";");
            BSStringCatA(outPath, maxChars, winDir);
            BSStringCatA(outPath, maxChars, ";");
            BSStringCatA(outPath, maxChars, winDir);
            BSStringCatA(outPath, maxChars, "\\System");
        }
    }
    if (envVal) {
        std::free(envVal);
        envVal = nullptr;
    }
}

// VA: 0x0049DBA0
bool BSDebugEnsureDbgHelpLoaded() {
    if (g_dbgHelpReady) {
        return true;
    }
    HMODULE mod = LoadLibraryA("dbghelp.dll");
    g_dbgHelpModule = mod;
    if (!mod) {
        BSStringCatA(g_lastInitError, sizeof(g_lastInitError), "cannot load dbghelp.dll");
        return false;
    }

    g_pfnMiniDumpWriteDump        = reinterpret_cast<FnMiniDumpWriteDump>(GetProcAddress(mod, "MiniDumpWriteDump"));
    g_pfnStackWalk64              = reinterpret_cast<FnStackWalk64>(GetProcAddress(mod, "StackWalk64"));
    g_pfnSymFunctionTableAccess64 = reinterpret_cast<FnSymFunctionTableAccess64>(GetProcAddress(mod, "SymFunctionTableAccess64"));
    g_pfnSymGetModuleBase64       = reinterpret_cast<FnSymGetModuleBase64>(GetProcAddress(mod, "SymGetModuleBase64"));
    g_pfnSymInitialize            = reinterpret_cast<FnSymInitialize>(GetProcAddress(mod, "SymInitialize"));
    g_pfnSymSetOptions            = reinterpret_cast<FnSymSetOptions>(GetProcAddress(mod, "SymSetOptions"));
    g_pfnSymGetOptions            = reinterpret_cast<FnSymGetOptions>(GetProcAddress(mod, "SymGetOptions"));
    g_pfnUnDecorateSymbolName     = reinterpret_cast<FnUnDecorateSymbolName>(GetProcAddress(mod, "UnDecorateSymbolName"));
    g_pfnSymGetLineFromAddr64     = reinterpret_cast<FnSymGetLineFromAddr64>(GetProcAddress(mod, "SymGetLineFromAddr64"));
    g_pfnSymGetSymFromAddr64      = reinterpret_cast<FnSymGetSymFromAddr64>(GetProcAddress(mod, "SymGetSymFromAddr64"));
    g_pfnSymGetModuleInfo64       = reinterpret_cast<FnSymGetModuleInfo64>(GetProcAddress(mod, "SymGetModuleInfo64"));

    if (!g_pfnMiniDumpWriteDump || !g_pfnStackWalk64 || !g_pfnSymFunctionTableAccess64 ||
        !g_pfnSymGetModuleBase64 || !g_pfnSymInitialize || !g_pfnSymSetOptions ||
        !g_pfnSymGetOptions || !g_pfnUnDecorateSymbolName || !g_pfnSymGetLineFromAddr64 ||
        !g_pfnSymGetSymFromAddr64 || !g_pfnSymGetModuleInfo64) {
        BSStringCatA(g_lastInitError, sizeof(g_lastInitError), "cannot load dbghelp.dll : wrong version or SymInitialize fail");
        UnloadDbgHelp();
        return false;
    }

    const DWORD curOpts = g_pfnSymGetOptions();
    g_pfnSymSetOptions((curOpts & 0xFFFFFBE9u) | 0x414u);

    char symPath[260]{};
    BSDebugBuildSymbolPath(symPath, sizeof(symPath));
    if (!g_pfnSymInitialize(GetCurrentProcess(), symPath, TRUE)) {
        BSStringCatA(g_lastInitError, sizeof(g_lastInitError), "cannot load dbghelp.dll : wrong version or SymInitialize fail");
        UnloadDbgHelp();
        return false;
    }

    g_dbgHelpReady = true;
    return true;
}

// VA: 0x0049E200
int BSDebugFormatSymbolAddress(HANDLE hProcess, uint64_t address, char* outBuf, size_t outBufChars) {
    if (!outBuf || outBufChars == 0) {
        return 0;
    }
    outBuf[0] = '\0';

    if (!BSDebugEnsureDbgHelpLoaded()) {
        BSStringPrintfA(outBuf, outBufChars, "\t<unknown module>: 0x%016llX\n\n",
                        static_cast<unsigned long long>(address));
        return 0;
    }

    IMAGEHLP_MODULE64 modInfo{};
    modInfo.SizeOfStruct = sizeof(IMAGEHLP_MODULE64);
    if (g_pfnSymGetModuleInfo64(hProcess, address, &modInfo)) {
        const char* lastSlash = std::strrchr(modInfo.LoadedImageName, '\\');
        const char* modName   = lastSlash ? (lastSlash + 1) : modInfo.LoadedImageName;
        BSStringPrintfA(outBuf, outBufChars, "\t%s: ", modName);
    } else {
        BSStringPrintfA(outBuf, outBufChars, "\t<unknown module>: ");
    }

    size_t curLen = std::strlen(outBuf);

    constexpr size_t kMaxSymName = 512;
    alignas(IMAGEHLP_SYMBOL64) uint8_t symStorage[sizeof(IMAGEHLP_SYMBOL64) + kMaxSymName]{};
    auto* sym          = reinterpret_cast<IMAGEHLP_SYMBOL64*>(symStorage);
    sym->SizeOfStruct  = sizeof(IMAGEHLP_SYMBOL64);
    sym->MaxNameLength = static_cast<DWORD>(kMaxSymName);

    DWORD64 displacement = 0;
    if (g_pfnSymGetSymFromAddr64(hProcess, address, &displacement, sym)) {
        IMAGEHLP_LINE64 lineInfo{};
        lineInfo.SizeOfStruct = sizeof(IMAGEHLP_LINE64);
        DWORD lineDisp        = 0;
        if (g_pfnSymGetLineFromAddr64(hProcess, address, &lineDisp, &lineInfo)) {
            char fname[_MAX_FNAME]{};
            char ext[_MAX_EXT]{};
            _splitpath_s(lineInfo.FileName, nullptr, 0, nullptr, 0, fname, sizeof(fname), ext, sizeof(ext));
            BSStringPrintfA(outBuf + curLen, outBufChars - curLen, "%s%s (%lu)",
                            fname, ext, static_cast<unsigned long>(lineInfo.LineNumber));
            curLen = std::strlen(outBuf);
        }

        char undecorated[260]{};
        g_pfnUnDecorateSymbolName(sym->Name, undecorated, sizeof(undecorated), 0x42E2u);
        const char* displayName = (undecorated[0] != '\0') ? undecorated : sym->Name;
        BSStringPrintfA(outBuf + curLen, outBufChars - curLen, "\n\t\t%s", displayName);
    } else {
        BSStringPrintfA(outBuf + curLen, outBufChars - curLen, "<unknown symbol>");
    }

    curLen = std::strlen(outBuf);
    BSStringPrintfA(outBuf + curLen, outBufChars - curLen, "\n\n");
    return 0;
}

// VA: 0x0049DFD0 (ported from 32-bit x86 StackWalk to x64 StackWalk64)
void BSDebugCaptureCallStack(const CONTEXT* ctx, char* outBuffer, size_t bufferChars) {
    if (!outBuffer || bufferChars == 0) {
        return;
    }
    outBuffer[0] = '\0';

    if (!BSDebugEnsureDbgHelpLoaded()) {
        return;
    }

    CONTEXT localCtx{};
    if (ctx) {
        localCtx = *ctx;
    } else {
        RtlCaptureContext(&localCtx);
    }

    STACKFRAME64 frame{};
    frame.AddrPC.Offset    = localCtx.Rip;
    frame.AddrPC.Mode      = AddrModeFlat;
    frame.AddrFrame.Offset = localCtx.Rbp;
    frame.AddrFrame.Mode   = AddrModeFlat;
    frame.AddrStack.Offset = localCtx.Rsp;
    frame.AddrStack.Mode   = AddrModeFlat;

    HANDLE hProcess = GetCurrentProcess();
    HANDLE hThread  = GetCurrentThread();

    std::vector<uint64_t> returnAddrs;
    returnAddrs.reserve(64);
    for (uint32_t i = 0; i < 64; ++i) {
        if (!g_pfnStackWalk64(
                IMAGE_FILE_MACHINE_AMD64,
                hProcess,
                hThread,
                &frame,
                &localCtx,
                nullptr,
                g_pfnSymFunctionTableAccess64,
                g_pfnSymGetModuleBase64,
                nullptr)) {
            break;
        }
        if (i >= 3 && frame.AddrPC.Offset != 0) {
            returnAddrs.push_back(frame.AddrPC.Offset);
        }
    }

    size_t remaining = bufferChars;
    char   lineBuf[520]{};
    for (const uint64_t addr : returnAddrs) {
        BSDebugFormatSymbolAddress(hProcess, addr, lineBuf, sizeof(lineBuf));
        const size_t lineLen = std::strlen(lineBuf);
        if (remaining <= lineLen) {
            break;
        }
        BSStringCatA(outBuffer, bufferChars, lineBuf);
        remaining -= lineLen;
    }
}

// VA: 0x0049E890
bool BSDebugThrowOopsIfFlagged() {
    const bool noDbg = (IsDebuggerPresent() == FALSE);
    if ((g_debugModeFlags[noDbg ? 1 : 0] & kFlagThrowOops) != 0) {
        throw "oops";
    }
    return noDbg;
}

// VA: 0x0049E930
[[noreturn]] void BSDebugThrowOops() {
    BSDebugThrowOopsIfFlagged();
    throw 0;
}

// VA: 0x0049E950
[[noreturn]] void BSDebugThrowInt(int value) {
    throw value;
}

// VA: 0x0049E490
bool BSDebugAssert(int line, const char* file, const char* format, ...) {
    g_assertInProgress = true;
    const uint32_t flags = g_debugModeFlags[IsDebuggerPresent() ? 0 : 1];

    char callStack[4096]{};
    if ((flags & kFlagThrowOops) != 0) {
        BSDebugCaptureCallStack(nullptr, callStack, sizeof(callStack));
    }

    char exprBuf[1028]{};
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(exprBuf, 1024, format ? format : "", args);
    va_end(args);

    if (n < 0 || n >= 1024) {
        return false;
    }
    exprBuf[1023] = '\0';

    if ((flags & kFlagInvokeCallback) != 0 && g_assertCallback != nullptr) {
        g_assertCallback(line, file ? file : "", exprBuf);
    }

    if ((flags & (kFlagAlertRetryCancel | kFlagAlertFatalExit)) == 0) {
        if ((flags & kFlagThrowOops) == 0 && (flags & kFlagReturnBreak) == 0) {
            return true;
        }
        return (flags & kFlagReturnBreak) == 0;
    }

    char msgText[4096]{};
    if (BSStringPrintfA(msgText, sizeof(msgText),
                        "Debug Assertion Failed.\n\nExpression : %s\nLine : %d\nFile : %s\n\n",
                        exprBuf, line, file ? file : "<unknown>") < 0) {
        return false;
    }

    if ((flags & kFlagCaptureCallStack) != 0) {
        if (callStack[0] == '\0') {
            BSDebugCaptureCallStack(nullptr, callStack, sizeof(callStack));
        }
        BSStringCatA(msgText, sizeof(msgText), "CallStack:\n");
        BSStringCatA(msgText, sizeof(msgText), callStack);
        BSStringCatA(msgText, sizeof(msgText), "\n\n");
    }

    if ((flags & kFlagAlertRetryCancel) == 0) {
        BSStringCatA(msgText, sizeof(msgText), "(press \"ok\" to exit program)");
        MessageBoxA(nullptr, msgText, "BSLib Debug Module", MB_ICONERROR | MB_OK);
        ExitProcess(0);
    }

    BSStringCatA(msgText, sizeof(msgText), "(press \"ok\" to advance, press \"cancel\" to exit)");
    if (MessageBoxA(nullptr, msgText, "BSLib Debug Module", MB_ICONERROR | MB_OKCANCEL) != IDOK) {
        ExitProcess(0);
    }

    return (flags & kFlagReturnBreak) == 0;
}

} // namespace bslib::debug
