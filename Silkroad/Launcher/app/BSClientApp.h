#pragma once

// Native File: Silkroad/Launcher/app/BSClientApp.cpp (header companion)
// RTTI class: CBSClientApp (vftable 0x492b5c, message map 0x492b08).
// Anchors: 0x00430D90 InitInstance, 0x00430CB0 ExitInstance,
//          0x00430E60 LoadMediaPk2, 0x00430B20 KillOtherLaunchers,
//          0x00430920 FindModule, 0x00430A70 SnapshotThreadProc.

#include "StdAfx.h"

#include <cstdint>

class IFileManager;

// BSClientApp.h:11-31: the worker that takes module snapshots of other processes
// on its own thread, so a wedged query can be abandoned after five seconds
// instead of blocking the launcher. The reference asserts sizeof == 0x18; the
// layout is re-stated here in the project's own idiom (no packed offsets), but
// the two events keep the reference's names because they are global kernel
// objects: two launchers sharing a session rendezvous on them by name.
struct SSnapshotThread {
    HANDLE  thread{nullptr};
    bool    stop{false};
    HANDLE  request{nullptr};   // "SnapShot_Req", auto-reset
    HANDLE  acknowledge{nullptr}; // "SnapShot_Ack", auto-reset
    HANDLE  snapshot{nullptr};  // worker -> FindModule
    DWORD   processId{0};
};

class CBSClientApp : public CWinApp {
public:
    CBSClientApp() noexcept = default;
    ~CBSClientApp() override = default;

    BOOL InitInstance() override;
    int  ExitInstance() override;

    // BSClientApp.cpp:204-253: terminates every other process that has a module
    // named Silkroad.exe, then stops the worker and closes its events. False when
    // a module query timed out (the worker is then terminated) or the last
    // termination failed. BUG(LD-062) is inherited: the result is only the last
    // TerminateProcess, an earlier failure is forgotten.
    bool KillOtherLaunchers();

    // BSClientApp.cpp:147-188: 1 when the process has a module with that file
    // name (case insensitive), 0 when it has not or its modules cannot be
    // listed, -1 when the worker gave no snapshot within five seconds. The
    // reference keeps this and SnapshotThreadProc protected; both are public
    // here so the row-8 fixture can drive the worker on the global app object
    // instead of constructing a second CWinApp.
    [[nodiscard]] char FindModule(DWORD processId, const char* moduleName);
    // BSClientApp.cpp:190-201: the worker body; the argument is m_snapshot.
    static void __cdecl SnapshotThreadProc(void* argument);

    // BSClientApp.h:75 in the reference.
    SSnapshotThread m_snapshot;

protected:
    BOOL OnCmdMsg(UINT code, int id, void* extra, AFX_CMDHANDLERINFO* handler) override;

private:
    bool LoadFileManager();
    // Merged build: -1 when this process is the launcher; otherwise the
    // updater phase ran (see BSClientApp.cpp) and this is its exit code.
    int TryRunReplacerMode();

    HMODULE          m_fileManagerDll{nullptr};
    IFileManager*    m_fileManager{nullptr};
    int              m_replacerExitCode{-1};
};

// BSClientApp.cpp:154 (0x4b8cc0).
extern CBSClientApp theApp;
