#pragma once

#include <filesystem>

namespace srocfg {

// Opens the configuration editor.  Blocks until the window closes.  A null
// folder uses the executable's directory.
int RunConfigWindow(const std::filesystem::path* clientDirectory);

} // namespace srocfg
