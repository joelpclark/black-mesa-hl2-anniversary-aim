// Bullet bending: give Black Mesa's guns HL2's near-miss correction.
//
// Both games contain CBasePlayer::GetAutoaimVector, which turns a near miss 90% of the way toward the target's
// body. HL2's guns ask it for their shot direction; Black Mesa's guns don't and fire along the view plus recoil.
// All of Black Mesa's guns fire through one server function (shooter, position, angles, ...). Its calls are
// redirected here, and for the player the angles are replaced by what GetAutoaimVector returns, provided the
// target passes HL2's own radius. A direct hit is never bent, exactly as in HL2.
#pragma once

namespace hl2aim {

bool BulletBendInstall();  // true once the guns' calls are redirected
void BulletBendRestore();
bool BulletBendInstalled();

} // namespace hl2aim
