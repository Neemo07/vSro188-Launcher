#pragma once

#include "ReplacerUi.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace replacer {

// CReplacerDlg equivalent: the native dialog 102 ("Silkroad Online Updater")
// with progress control 1000, reduced to the observable surface the update
// pipeline needs.
class CReplacerUi final : public IReplacerUi {
public:
    explicit CReplacerUi(HINSTANCE instance) noexcept : instance_(instance) {}
    ~CReplacerUi() override;

    CReplacerUi(const CReplacerUi&) = delete;
    CReplacerUi& operator=(const CReplacerUi&) = delete;

    bool Create();

    void Message(const std::string& text, const std::string& caption, EMessageIcon icon) override;
    void SetProgress(std::size_t done, std::size_t total) override;
    void Hide() override;
    void Pump() override;
    void Destroy();

private:
    HINSTANCE instance_{nullptr};
    HWND window_{nullptr};
    HWND progress_{nullptr};
};

} // namespace replacer
