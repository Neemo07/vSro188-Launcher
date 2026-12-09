// Native File: Silkroad/Launcher/app/BSClientApp.cpp
// WinMain / CBSClientApp port. Anchors from Hex-Rays dump:
//   0x00432FE0 InitInstance: AfxEnableControlContainer, srand(time), WSAStartup(2,2),
//       CreateEventA("SnapShot_Req"/"SnapShot_Ack"), FileManager init, SV.T parse,
//       CBSClientDlg create, CenterWindow, ShowWindow(5), UpdateWindow.
//   0x00432DE0 LoadFileManager: GetModuleFileName -> GFXFileManager.dll LoadLibrary,
//       GFXDllCreateObject(Packed, "Media.pk2", password "169841"), error dialogs.
//   0x00432AA0 Anti-multi-client: Toolhelp32 snapshot -> terminate "Silkroad.exe".
//   0x00432C30 ExitInstance: release FileManager, WSACleanup.
//   0x00432DC0 GetRuntimeClass.

#include "StdAfx.h"

#include "BSClientApp.h"

#include "BSClientDlg.h"
#include "Dialogs.h"
#include "Managers.h"
#include "ReplacerDlg.h"
#include "ReplacerUpdate.h"

#include "GFXFileManager/GFXFileManagerAPI.hpp"

#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <memory>
#include <process.h>
#include <string>

namespace {

constexpr int32_t kPackedMode = static_cast<int32_t>(gfx::fm::FileManagerMode::Packed);
constexpr int32_t kApiVersion = gfx::fm::kDllVersion;
constexpr const char* kMediaContainer = "Media.pk2";
constexpr const char* kMediaPassword = "169841";

// BSClientApp.cpp:152: five seconds is the reference's own budget for a module
// snapshot of another process.
constexpr DWORD kSnapshotTimeoutMs = 5000;
// BSClientApp.cpp:213: the module the reference looks for. It is compared
// against each module's own file name, not against the process name, so a copy
// of the launcher renamed on disk is still recognised.
constexpr const char* kOtherClientModule = "Silkroad.exe";

// FileTransMgrFM.cpp:183 PackCallback: the hosts' error handler simply claims
// every report, so the pack manager's own message boxes never appear over the
// launcher's dialogs. Registered on the Media manager at load (BSClientApp.cpp
// in the reference passes it as the CreateObject option).
int PackCallback(int, const char*, const char*) { return 1; }

} // namespace

CBSClientApp theApp;

// BSClientApp.cpp:193-199: wait for a request, snapshot the announced process,
// acknowledge, repeat, and leave once stop is set. The stop flag is what lets
// KillOtherLaunchers end the worker instead of terminating it.
void __cdecl CBSClientApp::SnapshotThreadProc(void* argument) {
    auto* snapshot = static_cast<SSnapshotThread*>(argument);
    WaitForSingleObject(snapshot->request, INFINITE);
    while (!snapshot->stop) {
        snapshot->snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, snapshot->processId);
        SetEvent(snapshot->acknowledge);
        WaitForSingleObject(snapshot->request, INFINITE);
    }
}

BOOL CBSClientApp::InitInstance() {
    AfxEnableControlContainer();
    std::srand(static_cast<unsigned>(std::time(nullptr)));

    // Merged build: spawned by LaunchReplacer with the mode flag (or renamed
    // Replacer.exe), this process runs the updater phase instead of the
    // launcher. The flag is stripped; the rest is the legacy replacer command
    // line (launcher name, module base, version, client dir).
    if (const int replacerExit = TryRunReplacerMode(); replacerExit >= 0) {
        m_replacerExitCode = replacerExit;
        return FALSE;
    }

    WSADATA wsa{};
    const int wsaResult = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (wsaResult != 0) {
        char message[256]{};
        std::snprintf(message, sizeof(message),
                      "Initializing Network Library failed..[ error_code(%d) ] \n"
                      " Now Silkroad Online Launcher is closing..", wsaResult);
        MessageBoxA(nullptr, message, "Silkroad Online", MB_ICONSTOP);
        return FALSE;
    }

    // BSClientApp.cpp:50-51: the worker's rendezvous. The names are global kernel
    // objects, so they are kept verbatim.
    m_snapshot.request = CreateEventA(nullptr, FALSE, FALSE, "SnapShot_Req");
    m_snapshot.acknowledge = CreateEventA(nullptr, FALSE, FALSE, "SnapShot_Ack");

    if (!LoadFileManager()) {
        return FALSE;
    }
    // LauncherConfig.cpp:89 in the reference runs before any text is shown:
    // type.txt decides the language column and the service identity.
    launcher::LoadServiceType(m_fileManager);
    LoadLauncherTextStrings(m_fileManager, "server_dep\\Silkroad\\TextData\\textuisystem.txt");

    // BSClientApp.cpp:57-65 in the reference: the Taiwan service runs the
    // agreement gate before the launcher window exists and aborts the run
    // unless it ends accepted. The dialog itself opens Media.pk2 through the
    // manager it is handed, so no container is released here.
    if (launcher::RequiresAgreementGate(launcher::ServiceType(),
                                        launcher::ServiceTypeConfigured())) {
        CAgreement agreement(nullptr, m_fileManager);
        if (agreement.DoModal() != IDOK) {
            return FALSE;
        }
    }

    auto* dlg = new CBSClientDlg();
    m_pMainWnd = dlg;
    dlg->SetFiles(m_fileManager);

    const INT_PTR result = dlg->DoModal();
    delete dlg;
    m_pMainWnd = nullptr;
    return result == IDOK ? TRUE : FALSE;
}

int CBSClientApp::ExitInstance() {
    if (m_fileManager) {
        GFXDllReleaseObject(m_fileManager);
        m_fileManager = nullptr;
    }
    if (m_fileManagerDll) {
        FreeLibrary(m_fileManagerDll);
        m_fileManagerDll = nullptr;
    }
    if (m_snapshot.request) {
        CloseHandle(m_snapshot.request);
        m_snapshot.request = nullptr;
    }
    if (m_snapshot.acknowledge) {
        CloseHandle(m_snapshot.acknowledge);
        m_snapshot.acknowledge = nullptr;
    }
    WSACleanup();
    return m_replacerExitCode >= 0 ? m_replacerExitCode : CWinApp::ExitInstance();
}

// -1 = launcher mode. Replacer mode is selected by the "--sro-replacer" flag
// LaunchReplacer puts first (app/Replacer.cpp), or by the module being named
// Replacer.exe, in which case the whole command line is the legacy one.
int CBSClientApp::TryRunReplacerMode() {
    const char* raw = m_lpCmdLine ? m_lpCmdLine : "";
    while (*raw == ' ' || *raw == '\t') ++raw;
    std::string_view line(raw);

    constexpr std::string_view kReplacerFlag = "--sro-replacer";
    bool replacerMode = false;
    if (line.size() >= kReplacerFlag.size() &&
        line.compare(0, kReplacerFlag.size(), kReplacerFlag) == 0 &&
        (line.size() == kReplacerFlag.size() || line[kReplacerFlag.size()] == ' ' ||
         line[kReplacerFlag.size()] == '\t')) {
        line.remove_prefix(kReplacerFlag.size());
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) {
            line.remove_prefix(1);
        }
        replacerMode = true;
    } else {
        char modulePath[MAX_PATH]{};
        if (::GetModuleFileNameA(nullptr, modulePath, MAX_PATH) != 0) {
            const char* slash = std::strrchr(modulePath, '\\');
            const char* base = slash != nullptr ? slash + 1 : modulePath;
            replacerMode = _strnicmp(base, "Replacer", 8) == 0;
        }
    }
    if (!replacerMode) {
        return -1;
    }

    replacer::CReplacerUi ui(::AfxGetInstanceHandle());
    return ui.Run([&line, &ui] {
        const replacer::SUpdateResult result = replacer::RunUpdateFromCommandLine(line, ui);
        return result.ok ? 0 : 1;
    });
}

// BSClientApp.cpp:147-188: announce the process, wait up to five seconds for the
// worker's snapshot, then walk that snapshot's modules comparing each one's file
// name. A snapshot that could not be taken (INVALID_HANDLE_VALUE, e.g. a process
// this bitness cannot enumerate) reads as "no such module", which is the
// reference's 0.
char CBSClientApp::FindModule(DWORD processId, const char* moduleName) {
    m_snapshot.snapshot = nullptr;
    m_snapshot.processId = processId;
    SetEvent(m_snapshot.request);
    WaitForSingleObject(m_snapshot.acknowledge, kSnapshotTimeoutMs);

    const HANDLE handle = m_snapshot.snapshot;
    if (handle == nullptr) {
        return -1;
    }
    if (handle == INVALID_HANDLE_VALUE) {
        return 0;
    }

    MODULEENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    if (!Module32First(handle, &entry)) {
        CloseHandle(handle);
        return 0;
    }
    char found = 0;
    do {
        // BSClientApp.cpp:174-182 compares the module's own file name and
        // extension, built with _makepath_s, not its full path.
        const char* base = std::strrchr(entry.szExePath, '\\');
        const char* fileName = base != nullptr ? base + 1 : entry.szExePath;
        if (_stricmp(moduleName, fileName) == 0) {
            found = 1;
            break;
        }
    } while (Module32Next(handle, &entry));

    CloseHandle(handle);
    return found;
}

// BSClientApp.cpp:204-253: every other process is asked for a Silkroad.exe
// module; the ones that have it are terminated with their own exit code. The
// worker is then stopped through its flag rather than terminated, and the two
// events are closed.
bool CBSClientApp::KillOtherLaunchers() {
    m_snapshot.thread = reinterpret_cast<HANDLE>(
        _beginthread(SnapshotThreadProc, 0, &m_snapshot));

    const HANDLE handle = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (handle == INVALID_HANDLE_VALUE) {
        // No process list means no verdict about other launchers. Stop the worker
        // and report the failure the way a timed-out query would.
        m_snapshot.stop = true;
        SetEvent(m_snapshot.request);
        WaitForSingleObject(m_snapshot.thread, kSnapshotTimeoutMs);
        CloseHandle(m_snapshot.request);
        CloseHandle(m_snapshot.acknowledge);
        m_snapshot.request = nullptr;
        m_snapshot.acknowledge = nullptr;
        return false;
    }

    PROCESSENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    const DWORD self = GetCurrentProcessId();
    bool result = true;

    bool first = true;
    while (first ? Process32First(handle, &entry) != FALSE
                 : Process32Next(handle, &entry) != FALSE) {
        first = false;
        if (entry.th32ProcessID == self || entry.th32ProcessID == 0) {
            continue;
        }
        const char found = FindModule(entry.th32ProcessID, kOtherClientModule);
        if (found == -1) {
            result = false;
            break;
        }
        if (found == 1) {
            HANDLE process = OpenProcess(PROCESS_ALL_ACCESS, FALSE, entry.th32ProcessID);
            if (process != nullptr) {
                DWORD exitCode = 0;
                GetExitCodeProcess(process, &exitCode);
                // BUG(LD-062): only this last result survives; an earlier failure
                // is forgotten. Kept as the reference behaves.
                result = TerminateProcess(process, exitCode) != FALSE;
                CloseHandle(process);
            }
        }
    }
    CloseHandle(handle);

    if (result) {
        m_snapshot.stop = true;
        SetEvent(m_snapshot.request);
        WaitForSingleObject(m_snapshot.thread, kSnapshotTimeoutMs);
    } else {
        // BSClientApp.cpp:248: a worker that is still waiting cannot be asked to
        // leave, so the reference terminates the thread outright.
        TerminateThread(m_snapshot.thread, 0);
    }
    CloseHandle(m_snapshot.request);
    CloseHandle(m_snapshot.acknowledge);
    m_snapshot.request = nullptr;
    m_snapshot.acknowledge = nullptr;
    return result;
}

BOOL CBSClientApp::OnCmdMsg(UINT code, int id, void* extra, AFX_CMDHANDLERINFO* handler) {
    return CWinApp::OnCmdMsg(code, id, extra, handler);
}

bool CBSClientApp::LoadFileManager() {
    char modulePath[MAX_PATH]{};
    GetModuleFileNameA(nullptr, modulePath, MAX_PATH);
    std::filesystem::path base = std::filesystem::path(modulePath).parent_path();
    const std::string dllPath = (base / "GFXFileManager.dll").string();
    const std::string containerPath = (base / kMediaContainer).string();

    m_fileManagerDll = LoadLibraryA(dllPath.c_str());
    if (!m_fileManagerDll) {
        MessageBoxA(nullptr,
                    " Couldn't find FileManager.dll \n Now Silkroad Online Launcher is closing..",
                    "Silkroad Online", MB_ICONSTOP);
        return false;
    }
    using CreateFn = int32_t(GFX_FM_CALL*)(int32_t, IFileManager**, int32_t);
    auto* create = reinterpret_cast<CreateFn>(GetProcAddress(m_fileManagerDll, "GFXDllCreateObject"));
    if (!create || create(kPackedMode, &m_fileManager, kApiVersion) != 0 || !m_fileManager) {
        MessageBoxA(nullptr,
                    " Media.pk2 file is damaged. \n Now Silkroad Online Launcher is closing..",
                    "Silkroad Online", MB_ICONSTOP);
        return false;
    }
    m_fileManager->RegisterErrorHandler(&PackCallback);
    if (m_fileManager->OpenContainer(containerPath.c_str(), kMediaPassword, 0) == 0) {
        MessageBoxA(nullptr,
                    " Media.pk2 file is damaged. \n Now Silkroad Online Launcher is closing..",
                    "Silkroad Online", MB_ICONSTOP);
        return false;
    }
    return true;
}
