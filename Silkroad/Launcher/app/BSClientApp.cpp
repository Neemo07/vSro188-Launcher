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

#include "BSClientDlg.h"
#include "Dialogs.h"
#include "Managers.h"

#include "GFXFileManager/GFXFileManagerAPI.hpp"

#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <memory>
#include <string>

namespace {

constexpr int32_t kPackedMode = static_cast<int32_t>(gfx::fm::FileManagerMode::Packed);
constexpr int32_t kApiVersion = gfx::fm::kDllVersion;
constexpr const char* kMediaContainer = "Media.pk2";
constexpr const char* kMediaPassword = "169841";

} // namespace

class CBSClientApp : public CWinApp {
public:
    CBSClientApp() noexcept = default;
    ~CBSClientApp() override = default;

    BOOL InitInstance() override {
        AfxEnableControlContainer();
        std::srand(static_cast<unsigned>(std::time(nullptr)));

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

        m_snapshotReq = CreateEventA(nullptr, FALSE, FALSE, "SnapShot_Req");
        m_snapshotAck = CreateEventA(nullptr, FALSE, FALSE, "SnapShot_Ack");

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

    int ExitInstance() override {
        if (m_fileManager) {
            GFXDllReleaseObject(m_fileManager);
            m_fileManager = nullptr;
        }
        if (m_fileManagerDll) {
            FreeLibrary(m_fileManagerDll);
            m_fileManagerDll = nullptr;
        }
        if (m_snapshotReq) {
            CloseHandle(m_snapshotReq);
            m_snapshotReq = nullptr;
        }
        if (m_snapshotAck) {
            CloseHandle(m_snapshotAck);
            m_snapshotAck = nullptr;
        }
        WSACleanup();
        return CWinApp::ExitInstance();
    }

protected:
    BOOL OnCmdMsg(UINT code, int id, void* extra, AFX_CMDHANDLERINFO* handler) override {
        return CWinApp::OnCmdMsg(code, id, extra, handler);
    }

private:
    bool LoadFileManager() {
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
        if (m_fileManager->OpenContainer(containerPath.c_str(), kMediaPassword, 0) == 0) {
            MessageBoxA(nullptr,
                        " Media.pk2 file is damaged. \n Now Silkroad Online Launcher is closing..",
                        "Silkroad Online", MB_ICONSTOP);
            return false;
        }
        return true;
    }

    HMODULE      m_fileManagerDll{nullptr};
    IFileManager* m_fileManager{nullptr};
    HANDLE       m_snapshotReq{nullptr};
    HANDLE       m_snapshotAck{nullptr};
};

CBSClientApp theApp;
