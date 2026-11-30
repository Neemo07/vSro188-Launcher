// Native File: Replacer.exe sub_401BE0 (CWinApp::InitInstance equivalent)
// The helper is a GUI-subsystem executable. The native dialog starts a 100 ms
// timer in OnInitDialog; its first tick (sub_405070) runs the update with the
// MFC-equivalent m_lpCmdLine (the command line without the program name) and
// closes the dialog when the update completes.

#include "ReplacerDlg.h"
#include "ReplacerUpdate.h"

#include <string_view>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR commandLine, int) {
    replacer::CReplacerUi ui(instance);

    const std::string_view line = commandLine ? std::string_view(commandLine) : std::string_view{};
    return ui.Run([&line, &ui] {
        const replacer::SUpdateResult result = replacer::RunUpdateFromCommandLine(line, ui);
        return result.ok ? 0 : 1;
    });
}
