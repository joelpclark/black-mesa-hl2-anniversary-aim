// How large each target is for aim assist and whether it is flying, asked from Black Mesa itself.
//
// Both games have CBaseEntity::GetAutoAimRadius, and Black Mesa's classes answer with HL2's own sizes: 24 for headcrabs,
// 12 for a zombie cut in half, 48 for a standing zombie or a soldier. The client can't tell most enemies apart, so the
// question goes to the server's copy of the enemy. The mod is off in multiplayer, so that copy is always in this process.
#pragma once

#include <cstdint>

namespace hl2aim {

// The size HL2 Enhanced uses for this client entity, whatever Black Mesa's sk_autoaim_mode is, or -1 if it can't be found.
float TargetSize(uint8_t* clientPlayer, uint8_t* clientTarget);

// Whether the game has marked this enemy as flying. Both games skip their angle limit for those. False if unknown.
bool TargetFlying(uint8_t* clientTarget);

// The same for the server's own objects (also used by tests\hooks_test.cpp).
bool TargetSizeInit();
float ServerTargetSize(void* serverPlayer, void* serverTarget);
bool ServerTargetFlying(void* serverTarget);

} // namespace hl2aim
