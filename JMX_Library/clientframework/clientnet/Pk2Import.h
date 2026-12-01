#pragma once

// Shared by every pk2 writer (launcher transfer manager, Replacer helper).
// GFXFileManager.dll is frozen by the deployment rules, so the overflow bug in
// its Create() is worked around by the callers instead of a rebuild.

#include <cstdint>
#include <string>

class IFileManager;

// Creates `path` inside an open pk2.
//
// CPFileManager::Create() takes the new file's data offset from the container
// length *before* InsertEntryInFolder() may append a directory block at that
// same offset. When the target folder block is full, the appended block lands
// on the reserved data offset and the payload overwrites it, leaving a
// corrupted entry with the payload's first bytes as its header. Both the
// Media.pk2 root (20 entries: ".", 12 folders, 7 files) and any other full
// block hit this path.
//
// The workaround grows the folder with a zero-byte probe entry first: the probe
// forces the overflow block to be appended, and deleting it frees the slot the
// real Create() then reuses in place, so its data starts after the block.
int32_t CreatePk2File(IFileManager* files, const std::string& path, uint32_t createFlags);
