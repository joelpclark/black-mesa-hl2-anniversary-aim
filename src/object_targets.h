// Lets near misses count for explosive barrels, like in HL2.
//
// Both games' target searches skip the dead. HL2 only asks NPCs whether they are alive, Black Mesa asks everything, and
// barrels and other props always answer no. So in Black Mesa a barrel is only a target while the crosshair is right on
// it: shots beside it aren't bent and the camera doesn't slow down. The mod asks the question HL2's way.
#pragma once

namespace hl2aim {

bool ObjectTargetsInstall();  // true once the search asks HL2's way
void ObjectTargetsRestore();
bool ObjectTargetsInstalled();

} // namespace hl2aim
