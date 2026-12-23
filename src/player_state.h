// The player's health, gun and ammo, for the reticle and the low ammo beep. Single player only.
#pragma once

namespace hl2aim {

int PlayerHealth();    // 100 if it can't be read
void* PlayerWeapon();  // the gun in hand, or nullptr

// clip and maxClip as the gun reports them. Both are -1 for a gun without a magazine, or if they can't be read.
void WeaponAmmo(void* weapon, int* clip, int* maxClip);

} // namespace hl2aim
