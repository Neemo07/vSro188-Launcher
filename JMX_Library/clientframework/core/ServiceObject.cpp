// Native File: JMX_Library/NetEngine/ServiceObject.cpp
// VAs: 0x004C08A0, 0x004C0910, 0x004C0930, 0x004C0940, 0x004C0960, 0x004C0B10, 0x004C0BC0, 0x004C48C0, 0x004C48F0, 0x004C4900

#include "ServiceObject.h"

// VA: 0x004C0910
int32_t CServiceObject::BindEngine(CNetEngine* engine, int32_t serviceId) noexcept {
    m_pNetEngine = engine;
    m_serviceId  = serviceId;
    return 1;
}
