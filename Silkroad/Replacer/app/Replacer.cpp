// Native File: Replacer.exe sub_401BE0 (CWinApp::InitInstance equivalent)
// The helper is a GUI-subsystem executable; WinMain hands the MFC-equivalent
// m_lpCmdLine (the command line without the program name) to the update.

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
    ui.Create();

    const std::string_view line = commandLine ? std::string_view(commandLine) : std::string_view{};
    const replacer::SUpdateResult result = replacer::RunUpdateFromCommandLine(line, ui);

    ui.Destroy();
    return result.ok ? 0 : 1;
}
