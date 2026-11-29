// Native File: JMX_Library/NetEngine/BSNet.cpp
// RTTI Tag: IBSNet (N/A No COL)

#include "BSNet.h"
#include "NetEngine.h"

#include <cstring>

// VA: 0x004A0050 (IID comparison helper)
bool MatchNetEngineIID(const uint32_t* iid4) noexcept {
    if (!iid4) {
        return false;
    }
    return std::memcmp(iid4, kIidIBSNet, sizeof(kIidIBSNet)) == 0;
}
