#pragma once

#include <filesystem>

namespace pk2tool {

// Opens the editor window.  Blocks until the window closes.
int RunEditor(const std::filesystem::path* archive);

} // namespace pk2tool
