#pragma once

#include "ReplacePackage.h"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace replacer {

class IReplacerUi;

enum class ECommandError {
    None,
    NoCommand, // "Please execute launcher program."
    Code3,     // remainder after the first/second space is shorter than two chars
    Code4,     // no third space (missing client directory)
    Code5,     // no second space (missing version)
    Code6,     // no first space (missing module base)
    Abnormal,  // module base zero or empty client directory
};

struct SCommandLine {
    std::string launcherName;
    std::string clientDir;
    long moduleBase{0};
    std::int32_t version{0};
};

// Native CReplacerDlg::RunUpdate (sub_404680) split of m_lpCmdLine:
//   <launcher> <moduleBase> <version> <clientDir>
bool ParseCommandLine(std::string_view line, SCommandLine& out, ECommandError& error);

struct SUpdateHooks {
    std::function<void(unsigned)> sleep;
    std::function<bool(const std::string& commandLine, unsigned long& lastError)> launch;
};

SUpdateHooks NativeUpdateHooks();

struct SUpdateResult {
    bool ok{false};
    std::string failure;
};

// sub_404680: mutex gate, Replace.pk phase, client.exe removal, SV.T rewrite,
// then CreateProcessA on <clientDir>\<launcherName>.
SUpdateResult RunUpdate(const SCommandLine& command, IReplacerUi& ui, const SUpdateHooks& hooks);

// Parses the MFC m_lpCmdLine string and maps every native error path to its
// message box before running the update.
SUpdateResult RunUpdateFromCommandLine(std::string_view line, IReplacerUi& ui);

// Exposed for the retry tests: 20 x 500 ms delete/move loops from sub_404680.
bool ApplyReplacements(const std::string& clientDir, const SReplacePackage& package,
                       IReplacerUi& ui, const SUpdateHooks& hooks);

bool FileExists(const std::string& path);

} // namespace replacer
