#include "ReplacerDlg.h"

#include "ReplacerTexts.h"

#include <commctrl.h>

#include <cstddef>
#include <iterator>
#include <utility>

namespace replacer {
namespace {

// Dialog/string ids are the merged build's renumbering of the vendor
// Replacer's 102/100/101 (see extract_replacer_resources.py): the launcher's
// own 100/102 dialogs and string block 7 stay untouched.
constexpr int kUpdateDialogId = 1202;
constexpr int kAboutDialogId = 1200;
constexpr int kProgressId = 1000;
constexpr int kAboutStringId = 4789;
constexpr UINT kAboutCommand = 0x10;
constexpr UINT_PTR kUpdateTimerId = 0;
constexpr UINT kUpdateTimerElapse = 100;

} // namespace

CReplacerUi::~CReplacerUi() = default;

int CReplacerUi::Run(UpdateFn update) {
    INITCOMMONCONTROLSEX controls{};
    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_PROGRESS_CLASS;
    ::InitCommonControlsEx(&controls);

    update_ = std::move(update);
    window_ = ::CreateDialogParamA(instance_, MAKEINTRESOURCEA(kUpdateDialogId), nullptr,
                                   &CReplacerUi::DialogProc, reinterpret_cast<LPARAM>(this));
    if (!window_) {
        return 1;
    }
    ::ShowWindow(window_, SW_SHOW);
    ::UpdateWindow(window_);

    MSG message{};
    while (::GetMessageA(&message, nullptr, 0, 0) > 0) {
        if (window_ && ::IsDialogMessageA(window_, &message)) {
            continue;
        }
        ::TranslateMessage(&message);
        ::DispatchMessageA(&message);
    }

    window_ = nullptr;
    progress_ = nullptr;
    return result_;
}

void CReplacerUi::Initialize(HWND window) {
    progress_ = ::GetDlgItem(window, kProgressId);
    ::SetWindowTextA(window, texts::kUpdaterTitle);

    const HICON icon = ::LoadIconA(instance_, MAKEINTRESOURCEA(128));
    ::SendMessageA(window, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
    ::SendMessageA(window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));

    AppendAboutItem();
    ::SetTimer(window, kUpdateTimerId, kUpdateTimerElapse, nullptr);
}

void CReplacerUi::AppendAboutItem() {
    HMENU menu = ::GetSystemMenu(window_, FALSE);
    if (!menu) {
        return;
    }

    WCHAR label[128]{};
    if (::LoadStringW(instance_, kAboutStringId, label, static_cast<int>(std::size(label))) <= 0) {
        return;
    }

    char narrow[512]{};
    if (::WideCharToMultiByte(CP_ACP, 0, label, -1, narrow, static_cast<int>(std::size(narrow)),
                              nullptr, nullptr) <= 0) {
        return;
    }

    ::AppendMenuA(menu, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuA(menu, MF_STRING, kAboutCommand, narrow);
}

void CReplacerUi::OnTimer() {
    ::KillTimer(window_, kUpdateTimerId);
    if (update_) {
        result_ = update_();
    }
    if (window_) {
        ::SendMessageA(window_, WM_CLOSE, 0, 0);
    }
}

INT_PTR CALLBACK CReplacerUi::DialogProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    CReplacerUi* self = reinterpret_cast<CReplacerUi*>(
        ::GetWindowLongPtrA(window, GWLP_USERDATA));

    if (message == WM_INITDIALOG) {
        self = reinterpret_cast<CReplacerUi*>(lparam);
        ::SetWindowLongPtrA(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->window_ = window;
        self->Initialize(window);
        return TRUE;
    }
    if (!self) {
        return FALSE;
    }

    switch (message) {
    case WM_TIMER:
        if (wparam == kUpdateTimerId) {
            self->OnTimer();
            return TRUE;
        }
        break;
    case WM_COMMAND:
        if (LOWORD(wparam) == kAboutCommand && HIWORD(wparam) == 0) {
            ::DialogBoxParamA(self->instance_, MAKEINTRESOURCEA(kAboutDialogId), window,
                              &CReplacerUi::AboutProc, 0);
            return TRUE;
        }
        break;
    case WM_CLOSE:
        ::DestroyWindow(window);
        return TRUE;
    case WM_NCDESTROY:
        self->window_ = nullptr;
        self->progress_ = nullptr;
        ::PostQuitMessage(0);
        break;
    default:
        break;
    }
    return FALSE;
}

INT_PTR CALLBACK CReplacerUi::AboutProc(HWND window, UINT message, WPARAM wparam, LPARAM) {
    switch (message) {
    case WM_COMMAND:
        if (LOWORD(wparam) == IDOK || LOWORD(wparam) == IDCANCEL) {
            ::EndDialog(window, LOWORD(wparam));
            return TRUE;
        }
        break;
    case WM_CLOSE:
        ::EndDialog(window, IDCANCEL);
        return TRUE;
    default:
        break;
    }
    return FALSE;
}

void CReplacerUi::Message(const std::string& text, const std::string& caption, EMessageIcon icon) {
    const UINT flags = MB_OK | (icon == EMessageIcon::Error ? MB_ICONERROR : 0u);
    ::MessageBoxA(nullptr, text.c_str(), caption.c_str(), flags);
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
        if (window_ && ::IsDialogMessageA(window_, &message)) {
            continue;
        }
        ::TranslateMessage(&message);
        ::DispatchMessageA(&message);
    }
}

} // namespace replacer
