#pragma once

// Native File: Silkroad/Launcher/app/Dialogs.cpp (CConfigWindow state companion)
// Binary layout recovered from sub_43B5C0 / sub_43B850: format, version,
// width, height, then the seven byte fields at offsets +404..+410.

#include <array>
#include <cstdint>

struct SLauncherConfig {
    uint32_t format{3};
    uint32_t version{1};
    uint32_t width{1024};
    uint32_t height{768};
    // +404: graphic-quality-1 combo index (0..4).
    uint8_t graphic{2};
    // +405: brightness combo index (0..4).
    uint8_t brightness{2};
    // +406: dirty flag, always forced to 1 by sub_43D2E0.
    uint8_t changed{0};
    // +407: sound enabled, taken from checkbox 1107 (1 = on, 0 = off).
    uint8_t sound{1};
    // +408: selected language id (only meaningful when four languages exist).
    uint8_t language{0};
    // +409: graphic-quality-2 combo index (0..4).
    uint8_t graphic2{2};
    // +410: graphic-quality-1 checkbox state (1 = checked, 2 = unchecked).
    uint8_t graphic1Check{1};

    [[nodiscard]] std::array<uint8_t, 7> Tail() const noexcept {
        return {graphic, brightness, changed, sound, language, graphic2, graphic1Check};
    }

    void SetTail(const std::array<uint8_t, 7>& tail) noexcept {
        graphic = tail[0];
        brightness = tail[1];
        changed = tail[2];
        sound = tail[3];
        language = tail[4];
        graphic2 = tail[5];
        graphic1Check = tail[6];
    }
};

bool LoadLauncherConfig(SLauncherConfig& config);
bool SaveLauncherConfig(const SLauncherConfig& config);
