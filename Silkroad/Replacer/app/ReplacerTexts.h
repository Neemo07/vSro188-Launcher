#pragma once

// Native strings from Replacer.exe (sub_402460, sub_402500, sub_403980,
// sub_404680). Keep the exact spelling, captions and icon flags.

namespace replacer::texts {

inline constexpr char kCaption[]         = "Silkroad Online";
inline constexpr char kWarningCaption[]  = "WARNNING";
inline constexpr char kUpdaterTitle[]    = "Silkroad Online Updater";

inline constexpr char kPleaseExecute[]   = "Please execute launcher program.";
inline constexpr char kErrorCode[]       = "Update failed with error_code[%d]";
inline constexpr char kAbnormal[]        = "Abnormal execute detected.";

inline constexpr char kDamagedMedia[]    = "Media.pk2 file is damaged. Can't save version.";
inline constexpr char kLoadGfx[]         = "Failed to load GFXFileManager.dll.";
inline constexpr char kWriteVersion[]    = "Failed to write updated version.";
inline constexpr char kDamagedTemp[]     = "Update temp-file [%s] is damaged. Please try again.";
inline constexpr char kReplaceFailed[]   =
    "Failed to replace %s file. Please Restart Your System and Try agin.. [error_code(%d)]";
inline constexpr char kMoveFailed[]      =
    "Failed to Move %s file. Please Restart Your System and Try agin.. [error_code(%d)]";
inline constexpr char kLauncherMissing[] = "Launcher[%s] file is not exits.";
inline constexpr char kLaunchFailed[]    = "Failed to execute Launcher[%s].";

inline constexpr char kMutex[]           = "Silkroad Online Launcher";
inline constexpr char kTempPath[]        = "\\TempPath";
inline constexpr char kReplacePk[]       = "Replace.pk";
inline constexpr char kReplacerExe[]     = "Replacer.exe";
inline constexpr char kClientExe[]       = "client.exe";

} // namespace replacer::texts
