// Aim-assist angle limit: Black Mesa stops looking for a target 7.2 degrees from the crosshair (cos 0.9921875),
// HL2 at 8.1 degrees (cos 0.99). It matters for close enemies, where 48 units is a wide angle.
//
// In both games the held weapon answers this (CBaseCombatWeapon::GetMaxAutoAimDeflection), and Black Mesa's target
// search uses the same number when there is no weapon. Both instructions are pointed at HL2's value instead.
#pragma once

namespace hl2aim {

bool AimLimitInstall();  // true once both places use HL2's limit
void AimLimitRestore();
bool AimLimitInstalled();
void AimLimitUseHl2(bool on);  // false: Black Mesa's own 7.2 degrees, for multiplayer

} // namespace hl2aim
