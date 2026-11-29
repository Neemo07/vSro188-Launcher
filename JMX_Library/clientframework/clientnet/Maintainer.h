#pragma once

// Native File: JMX_Library/NetEngine/Maintainer.cpp (header companion)
// RTTI Classes:
//   CMaintainer                                       (VTable VA: 0x00E1AEEC, 6 methods)
//   CScheduledCallbacker<class CMaintainer, unsigned long> (VTable VA: 0x00E1AF08, 1 method)

#include "ServiceObject.h"

#include <cstdint>
#include <vector>

class CMaintainer;

struct MaintainerConfig {
    uint32_t reserved{0};
    uint32_t flags{0};               // bit 0: disconnect idle sessions, bit 2: keepalive tick
    uint32_t sessionIdleIntervalMs{0};
    uint32_t reserved3[3]{};
    uint32_t keepAliveIntervalMs{0};
    uint32_t reserved7{0};
};

// VA: 0x004C24D0, 0x004C2580, 0x004C25F0, 0x004C26A0
template <typename TOwner, typename TArg>
class CScheduledCallbacker {
public:
    using CallbackFn = void (TOwner::*)();

    struct Entry {
        uint32_t   elapsed{0};
        uint32_t   interval{0};
        TOwner*    owner{nullptr};
        CallbackFn fn{nullptr};
    };

    virtual ~CScheduledCallbacker() = default;

    void Schedule(uint32_t intervalMs, TOwner* owner, CallbackFn fn) {
        m_entries.push_back(Entry{0, intervalMs, owner, fn});
    }

    // VA: 0x004C2580
    void Tick(uint32_t deltaMs) {
        if (deltaMs == 0) {
            return;
        }
        for (Entry& e : m_entries) {
            e.elapsed += deltaMs;
            if (e.interval > 0 && e.elapsed >= e.interval) {
                if (e.owner && e.fn) {
                    (e.owner->*e.fn)();
                }
                e.elapsed -= e.interval;
            }
        }
    }

    void Clear() noexcept { m_entries.clear(); }

private:
    std::vector<Entry> m_entries;
};

// VA: 0x004C2150..0x004C23E0
class CMaintainer : public CServiceObject {
public:
    static constexpr const char* kClassName = "CMaintainer";

    CMaintainer() noexcept = default;

    // VA: 0x004C21F0 / 0x004C2210
    ~CMaintainer() override;

    // VA: 0x004C2150
    const char* GetClassNameStr() const noexcept { return kClassName; }

    // VA: 0x004C2290
    int32_t Start(int32_t param1 = 0, int32_t param2 = 0) override;

    // VA: 0x004C2320
    uint32_t RunWorker(const volatile int32_t* stopFlag, int32_t param) override;

    // VA: 0x004C23E0
    int32_t Stop() override;

    bool StartWithConfig(CNetEngine* engine, const MaintainerConfig& cfg);

private:
    // VA: 0x004C23A0 / 0x004C23D0
    void OnCheckSessionTimeouts();
    void OnKeepAliveTick();

    HANDLE                                      m_stopEvent{nullptr}; // +76
    uint32_t                                    m_pollIntervalMs{1000};
    MaintainerConfig                            m_config{};
    CScheduledCallbacker<CMaintainer, uint32_t> m_scheduler;
};
