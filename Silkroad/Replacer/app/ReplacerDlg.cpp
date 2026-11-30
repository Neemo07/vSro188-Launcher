#include "ReplacerDlg.h"

#include "ReplacerTexts.h"

#include <commctrl.h>

#include <cstddef>

namespace replacer {
namespace {

constexpr char kWindowClass[] = "SroReplacerWindow";
constexpr int kProgressId = 1000;

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_CLOSE) {
        ::DestroyWindow(window);
        return 0;
    }
    return ::DefWindowProcA(window, message, wparam, lparam);
}

} // namespace

CReplacerUi::~CReplacerUi() {
    Destroy();
}

bool CReplacerUi::Create() {
    INITCOMMONCONTROLSEX controls{};
    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_PROGRESS_CLASS;
    ::InitCommonControlsEx(&controls);

    WNDCLASSEXA windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &WindowProc;
    windowClass.hInstance = instance_;
    windowClass.hCursor = ::LoadCursorA(nullptr, IDC_ARROW);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_BTNFACE + 1));
    windowClass.lpszClassName = kWindowClass;

    if (!::RegisterClassExA(&windowClass) && ::GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    constexpr DWORD kStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    RECT bounds{0, 0, 380, 104};
    ::AdjustWindowRectEx(&bounds, kStyle, FALSE, 0);
    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    const int left = (::GetSystemMetrics(SM_CXSCREEN) - width) / 2;
    const int top = (::GetSystemMetrics(SM_CYSCREEN) - height) / 2;

    window_ = ::CreateWindowExA(0, kWindowClass, texts::kUpdaterTitle, kStyle | WS_VISIBLE, left, top,
                                width, height, nullptr, nullptr, instance_, nullptr);
    if (!window_) {
        return false;
    }

    ::CreateWindowExA(0, "STATIC", "Updating Silkroad Online...", WS_CHILD | WS_VISIBLE, 16, 14, 340,
                      18, window_, nullptr, instance_, nullptr);
    progress_ = ::CreateWindowExA(0, PROGRESS_CLASSA, nullptr, WS_CHILD | WS_VISIBLE | PBS_SMOOTH, 16,
                                  42, 340, 18, window_,
                                  reinterpret_cast<HMENU>(static_cast<INT_PTR>(kProgressId)), instance_,
                                  nullptr);

    ::ShowWindow(window_, SW_SHOW);
    ::UpdateWindow(window_);
    Pump();
    return true;
}

void CReplacerUi::Message(const std::string& text, const std::string& caption, EMessageIcon icon) {
    const UINT flags = MB_OK | (icon == EMessageIcon::Error ? MB_ICONERROR : 0u);
    ::MessageBoxA(window_, text.c_str(), caption.c_str(), flags);
}

void CReplacerUi::SetProgress(std::size_t done, std::size_t total) {
    if (!progress_) {
        return;
    }
    ::SendMessageA(progress_, PBM_SETRANGE32, 0, static_cast<LPARAM>(total));
    ::SendMessageA(progress_, PBM_SETPOS, static_cast<WPARAM>(done), 0);
    Pump();
}

void CReplacerUi::Hide() {
    if (window_) {
        ::ShowWindow(window_, SW_HIDE);
    }
}

void CReplacerUi::Pump() {
    MSG message{};
    while (::PeekMessageA(&message, nullptr, 0, 0, PM_REMOVE)) {
        ::TranslateMessage(&message);
        ::DispatchMessageA(&message);
    }
}

void CReplacerUi::Destroy() {
    if (window_) {
        ::DestroyWindow(window_);
        window_ = nullptr;
        progress_ = nullptr;
        Pump();
    }
}

} // namespace replacer
