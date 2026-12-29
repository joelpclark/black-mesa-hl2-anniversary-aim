// Writes a short play summary to hl2aim.log (not the console) about once a minute, so test sessions on a machine
// nobody can measure still give numbers. Once a minute because SteamOS can close the game without unloading us.
#pragma once

namespace hl2aim {

void PlayLogFrame(float dt, float yaw, bool slowdown, float zoom);
void PlayLogShot(bool bent, bool onTarget, bool barrel);  // barrel: the target is an object, not an enemy
void PlayLogFlush();  // write what has been collected since the last line, if it's more than a few seconds

} // namespace hl2aim
