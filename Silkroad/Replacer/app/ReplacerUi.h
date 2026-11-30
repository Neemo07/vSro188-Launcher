#pragma once

#include <cstddef>
#include <string>

namespace replacer {

enum class EMessageIcon {
    None,
    Error,
};

// The native dialog surface (CReplacerDlg): a message box sink plus the
// progress bar driven by PBM_SETRANGE32 / PBM_SETPOS. Tests substitute a
// recording implementation so no window is created.
class IReplacerUi {
public:
    virtual ~IReplacerUi() = default;

    virtual void Message(const std::string& text, const std::string& caption, EMessageIcon icon) = 0;
    virtual void SetProgress(std::size_t done, std::size_t total) = 0;
    virtual void Hide() = 0;
    virtual void Pump() {}
};

} // namespace replacer
