#pragma once

// Native File: JMX_Library/bslib/BSLibDebug.cpp (header companion)
// Original span: 0x0049D7B0 .. 0x0049ED30

#include <cstddef>
#include <cstdint>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace bslib::debug {

enum DebugModeFlags : uint32_t {
    kFlagAlertRetryCancel = 0x0002u, // MessageBox OK/Cancel ("press ok to advance, cancel to exit")
    kFlagAlertFatalExit   = 0x0004u, // MessageBox OK ("press ok to exit program") + ExitProcess(0)
    kFlagCaptureCallStack = 0x0008u, // Walk call stack via dbghelp
    kFlagReturnBreak      = 0x0010u, // Return false so caller executes __debugbreak()
    kFlagHookPresent      = 0x0020u,
    kFlagInitialized      = 0x0100u,
    kFlagThrowOops        = 0x0200u, // Throw "oops" C++ exception
    kFlagInvokeCallback   = 0x0400u, // Call registered assert hook callback
};

using AssertCallbackFn = void (*)(int line, const char* file, const char* message);

// VA: 0x00EE58F8 (dword_EE58F8[0] = 0x112 when debugger present, [1] = 0x12A otherwise)
void     BSDebugSetFlags(uint32_t whenDebuggerPresent, uint32_t whenNoDebugger) noexcept;
uint32_t BSDebugGetFlags(bool debuggerPresent) noexcept;
void     BSDebugSetAssertCallback(AssertCallbackFn cb) noexcept;

// VA: 0x0049D7B0
void BSDebugBuildSymbolPath(char* outPath, size_t maxChars);

// VA: 0x0049DBA0
bool BSDebugEnsureDbgHelpLoaded();

// VA: 0x0049DFD0
void BSDebugCaptureCallStack(const CONTEXT* ctx, char* outBuffer, size_t bufferChars);

// VA: 0x0049E200
int BSDebugFormatSymbolAddress(HANDLE hProcess, uint64_t address, char* outBuf, size_t outBufChars);

// VA: 0x0049E490
bool BSDebugAssert(int line, const char* file, const char* format, ...);

// VA: 0x0049E890
bool BSDebugThrowOopsIfFlagged();

// VA: 0x0049E930
[[noreturn]] void BSDebugThrowOops();

// VA: 0x0049E950
[[noreturn]] void BSDebugThrowInt(int value);

// VA: 0x0049EC40 (HRESULT: 0 = S_OK, 0x80070057 = E_INVALIDARG, 0x8007007A = STRSAFE_E_INSUFFICIENT_BUFFER)
int BSStringCopyA(char* dst, size_t dstChars, const char* src) noexcept;

// VA: 0x0049ECF0
int BSStringCatA(char* dst, size_t dstChars, const char* src) noexcept;

// VA: 0x0049ED30
int BSStringLengthA(const char* str, size_t maxChars, size_t* outLen) noexcept;

// VA: 0x0049EBF0
int BSStringPrintfA(char* dst, size_t dstChars, const char* format, ...) noexcept;

} // namespace bslib::debug
