// Aim assist: replace Black Mesa's view pull ("magnetism") with HL2 Anniversary Enhanced's slowdown.
//
// 1. Black Mesa's client turns the view toward the server's autoaim target every frame until the
//    crosshair is on it. Its single call is redirected to an empty function.
// 2. HL2 instead slows the camera while a target is flagged. Black Mesa's server networks a candidate
//    target (m_hAutoAimTarget) and its body point (m_vecAutoAimPoint), but flags enemies across a much wider
//    zone than HL2. So the plugin applies HL2's own rule to that candidate every 0.1 s and, while it holds,
//    scales the Steam Input camera movement by HL2's slowdown factor.
#pragma once

namespace hl2aim {

bool MagnetismRemoveInstall();  // true once Black Mesa's pull is disabled
void MagnetismRestore();
bool MagnetismRemoved();

// Called by the camera fix around the original camera function, once per frame.
// before: view angles (pitch, yaw, roll) before the camera moved them; viewangles: after, modified in place.
// realtime/curtime: client gpGlobals values.
void SlowdownApply(const float before[3], float* viewangles, float realtime, float curtime);
void SlowdownReset();

} // namespace hl2aim
