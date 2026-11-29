#pragma once

// Native File: JMX_Library/NetEngine/thread/AuxStdThunk.h
// RTTI Tag: CAuxStdThunk<class CSimpleThread> (N/A No COL)
//
// Phase 2 x86-to-x64 ABI Note:
// Original x86 binary at VA: 0x004C70E0 emits a 14-byte x86 JIT thunk inside the object:
//   mov eax, <this32> ; ... ; jmp <ThreadStub> ; FlushInstructionCache(...)
// Under _WIN64 / DEP, Win32 _beginthreadex natively delivers LPVOID arglist in RCX,
// so CAuxStdThunk preserves structural ancestry and forwards cleanly to T::ThreadStartProc without JIT codegen.

#include <cstdint>

template <typename T>
class CAuxStdThunk {
public:
    CAuxStdThunk() noexcept = default;
    ~CAuxStdThunk() noexcept = default;

    // Preserved ABI shim: returns standard _beginthreadex callback instead of x86 JIT bytes
    using ThreadProc = unsigned(__stdcall*)(void*);

    static unsigned __stdcall ThunkDispatch(void* lpParam) {
        return T::ThreadThunkCallback(static_cast<T*>(lpParam));
    }

    [[nodiscard]] ThreadProc GetThunkProc() const noexcept { return &ThunkDispatch; }
};
