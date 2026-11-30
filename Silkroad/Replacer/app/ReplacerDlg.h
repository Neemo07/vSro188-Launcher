#pragma once

#include "ReplacerUi.h"

#include <functional>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace replacer {

// CReplacerDlg equivalent: the vendor dialog 102 ("Silkroad Online Updater")
// with progress control 1000, driven by the native 100 ms timer. The dialog
// template, the About dialog (100), the icon set and the string table are the
// vendor resources embedded byte for byte by Replacer.res.
class CReplacerUi final : public IReplacerUi {
public:
    // Runs the update the way sub_405070 does: first WM_TIMER fires the update,
    // then the dialog closes and Run returns the update result (0 = success).
    using UpdateFn = std::function<int()>;

    explicit CReplacerUi(HINSTANCE instance) noexcept : instance_(instance) {}
    ~CReplacerUi() override;

    CReplacerUi(const CReplacerUi&) = delete;
    CReplacerUi& operator=(const CReplacerUi&) = delete;

    int Run(UpdateFn update);

    void Message(const std::string& text, const std::string& caption, EMessageIcon icon) override;
    void SetProgress(std::size_t done, std::size_t total) override;
    void Hide() override;
    void Pump() override;

private:
    static INT_PTR CALLBACK DialogProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    static INT_PTR CALLBACK AboutProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

    void Initialize(HWND window);
    void AppendAboutItem();
    void OnTimer();

    HINSTANCE instance_{nullptr};
    HWND window_{nullptr};
    HWND progress_{nullptr};
    UpdateFn update_;
    int result_{0};
};

} // namespace replacer
