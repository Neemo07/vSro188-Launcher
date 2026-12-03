#pragma once

// Launcher image payload resolution shared by the main dialog and the child
// pages. Free of MFC so the selftest can drive it against a throwaway archive.

#include <cstddef>
#include <string>
#include <vector>

class IFileManager;

namespace launcher {

// Order: <clientRoot>\Launcher\<stem>.png (loose skin), Launcher\<stem>.png in
// the archive, then the native Launcher\<name> entry. PNG bytes decode with
// alpha; BMP bytes keep the old opaque path.
bool ReadAssetBytes(const std::string& clientRoot, IFileManager* files,
                    const char* name, std::vector<std::byte>& out);

}  // namespace launcher
