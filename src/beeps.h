// Optional: HL2's low ammo beep, once when the magazine drops to a quarter.
//
// It is on only while cfg\hl2aim_beeps.cfg exists. That file also holds the volume. Black Mesa ships its own version of
// HL2's sound (hev_vox/ammowarning.wav, unused in the game), so the mod doesn't bring a sound file.
#pragma once

namespace hl2aim {

void BeepsStart();     // read the file and say in the log whether the beeps are on
void BeepsNewLevel();
void BeepsFrame();     // once per game tick

} // namespace hl2aim
