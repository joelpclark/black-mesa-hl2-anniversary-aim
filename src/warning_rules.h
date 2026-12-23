// HL2's rule for "running low", for the reticle's red flash. The low ammo beep uses it too, so the two always agree.
// No game or Windows code, so tests can run it. Read from HL2 Anniversary's CHUDQuickInfo, see research/findings.md.
#pragma once

namespace hl2aim {

inline bool LowHealth(int health) { return health <= 25; }
// Guns without a magazine, or with one that holds a single round, never warn.
inline bool LowClip(int clip, int maxClip) { return maxClip > 1 && clip <= maxClip * 0.25f; }

// Notices the moment a value becomes low. It has to rise above the limit again before the next warning.
struct LowWarning {
    int value;
    bool low = false;

    // True if the value just became low. HL2 only looks when the value itself changes.
    bool Update(int now, bool isLow) {
        if (now == value) return false;
        value = now;
        const bool began = isLow && !low;
        low = isLow;
        return began;
    }
};

// What HL2 starts every level with. So a save loaded at 20 health warns right away, and an empty gun doesn't.
constexpr int kStartHealth = 100, kStartClip = 0;

} // namespace hl2aim
