// Optional: HL2's reticle in place of Black Mesa's crosshairs. Five dots on every gun, health in the left curve
// and ammo in the right one.
//
// It is on only while cfg\hl2aim_reticle.cfg exists. That file also holds the size, and is read again within a
// second of being saved. Black Mesa still decides when a crosshair shows at all.
#pragma once

namespace hl2aim {

bool ReticleInstalled();
bool ReticleInstall();  // true once installed; quietly does nothing without the file
void ReticleRestore();
void ReticleNewLevel();  // the low warnings start over, as in HL2

} // namespace hl2aim
