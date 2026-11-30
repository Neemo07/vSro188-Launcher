// Relaunch stub for verify_replacer_port.py.
//
// The helper starts <clientDir>\Silkroad.exe with no arguments, so the only
// observable is a marker written beside this copy. The recorded text is the
// full GetCommandLineA(), which proves the relaunch target.

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    char module[MAX_PATH]{};
    if (::GetModuleFileNameA(nullptr, module, MAX_PATH) == 0) {
        return 1;
    }

    const char* lastSlash = std::strrchr(module, '\\');
    if (lastSlash == nullptr) {
        return 1;
    }
    std::string marker(module, static_cast<std::size_t>(lastSlash - module) + 1u);
    marker += "launcher_started.txt";

    FILE* file = nullptr;
    if (fopen_s(&file, marker.c_str(), "wb") != 0 || file == nullptr) {
        return 1;
    }
    const char* line = ::GetCommandLineA();
    const std::size_t length = line ? std::strlen(line) : 0u;
    const std::size_t written = line ? std::fwrite(line, 1, length, file) : 0u;
    std::fclose(file);
    return written == length ? 0 : 1;
}
