// Camera fix: make Black Mesa apply the Steam Input "Camera" action once per frame.
//
// Black Mesa's camera function (the one that reads the Camera analog action and turns the view by
// delta x in_gyro_look_*_sensitivity x interval_per_tick) runs from the controller-move routine, which
// Source calls once per frame AND once per game tick (64/s). Steam's delta only changes once per frame,
// so on frames that also have a tick the same delta is applied twice. Measured result:
//   turn rate = 250 deg/s x (1 + 64/fps)   (look 1.6, stock game, full stick; HL2 Anniversary = 247 deg/s)
// Running the function at most once per engine frame leaves exactly the frame-rate independent part.
//
// Each movement is then scaled so that Black Mesa's default look sensitivity (0.85) turns exactly as fast as HL2,
// and nobody has to change a setting. The game's own sensitivity setting still works on top of that.
#pragma once

namespace hl2aim {

// Find the camera function and redirect its single call site. Safe to call repeatedly;
// returns true once installed. Leaves the game untouched if anything doesn't match.
bool CameraFixInstall();
void CameraFixRemove();
bool CameraFixInstalled();

// How many players the current game allows; 1 in single player. 0 before the camera function was found.
int ClientPlayerLimit();

// The game clock in seconds; it stands still while paused. False before the camera function was found.
bool GameTime(float* seconds);

} // namespace hl2aim
