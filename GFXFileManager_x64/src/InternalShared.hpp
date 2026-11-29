#pragma once

#include "GFXFileManager/GFXFileManagerAPI.hpp"

#include <cstdint>

namespace gfx::fm::detail {

inline constexpr size_t kMaxSharedSlots = 500;

int32_t AcquireSharedSlot(uint32_t mode, const char* projectName, const char* containerPath);
void    UpdateSharedSlotCount(int32_t slot, uint32_t openCount);
void    ReleaseSharedSlot(int32_t slot);
void    CopySharedSlot(GFXFMInfoEntry* outEntry, int32_t index);

char* GetCmdLinePathBuffer() noexcept;
char* GetCmdLineExeBuffer() noexcept;

} // namespace gfx::fm::detail
