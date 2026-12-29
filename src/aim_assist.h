// Aim assist: replace Black Mesa's view pull ("magnetism") with HL2 Anniversary Enhanced's slowdown.
//
// 1. Black Mesa's client turns the view toward the server's autoaim target every frame until the
//    crosshair is on it. Its single call is redirected to an empty function.
// 2. HL2 instead slows the camera while a target is flagged. Black Mesa's server networks a candidate
//    target (m_hAutoAimTarget) and its body point (m_vecAutoAimPoint), but flags enemies across a much wider
//    zone than HL2. So the plugin applies HL2's own rule to that candidate every 0.1 s and, while it holds,
//    scales the Steam Input camera movement by HL2's slowdown factor.
// 3. While the target is flagged and the player strafes, HL2 also turns the view gently toward it.
// 4. Zoomed in (crossbow scope, iron sights), HL2 turns slower in step with the field of view, target or not.
#pragma once

namespace hl2aim {

bool MagnetismRemoveInstall();  // true once Black Mesa's pull is disabled
void MagnetismRestore();
bool MagnetismRemoved();

// Slowdown and zoom, then strafe pull. Called by the camera fix around the original camera function, once per frame.
// Black Mesa only runs that function while a Steam Input controller is active.
// before: view angles (pitch, yaw, roll) before the camera moved them; viewangles: after, modified in place.
// realtime/curtime: client gpGlobals values.
void AimAssistApply(const float before[3], float* viewangles, float realtime, float curtime);
void AimAssistReset();

// For the server-side bullet bending (bullet_bend.cpp):
bool ControllerActive();                 // AimAssistApply ran within the last half second
float Hl2TargetRadius(int entityIndex);  // HL2's radius x weapon scale for this target, or -1 if unknown
bool Hl2TargetFlying(int entityIndex);   // no angle limit for this target
bool TargetIsObject(int entityIndex);    // a barrel or other prop, not an enemy

} // namespace hl2aim
