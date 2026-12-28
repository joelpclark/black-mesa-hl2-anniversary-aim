// Half-Life 2 Anniversary's aim-assist rules, as pure functions (no game access), so they can be tested
// offline. Every constant is HL2's stock value with Aim Assist "Enhanced" (sc_autoaim_mode 2); sources are
// the disassembled functions named below (addresses in hl2_complete\bin, see research/findings.md).
#pragma once

#include <cmath>

namespace hl2aim {
namespace hl2 {

// --- Server: which target counts (CBasePlayer::AutoaimDeflection 0x101fbd00, GetAutoaimScore 0x10200300) ---
constexpr float kGateInterval = 0.1f;        // target re-evaluated every 0.1 s (CHL2_Player 0x102e8b44)
constexpr float kMaxDist = 2160.0f;          // autoaim_max_dist, compared with the 2D distance
constexpr float kMaxDeflection = 0.99f;      // GetMaxAutoAimDeflection: cos of ~8.1 deg
constexpr float kNpcRadius = 48.0f;          // CBaseEntity::GetAutoAimRadius in mode 2
constexpr float kBasicNpcRadius = 24.0f;     // the same in the other modes
constexpr float kPropRadius = 24.0f;         // CBreakableProp::GetAutoAimRadius
constexpr float kLargestRadius = 144.0f;     // CNPC_CombineGunship, the largest in HL2
constexpr float k357Scale = 0.6f;            // CWeapon357::WeaponAutoAimScale (all other weapons 1.0)

// --- Client: the camera slowdown (hl2_complete client 0x10169f50), stock cvar values ---
constexpr float kDampen = 0.5f;              // sc_autoaimdampen
constexpr float kDampenRange = 35.0f;        // sc_autoaimdampenrange
constexpr float kSpeedFactor = 0.35f;        // sc_autoaimdampen_speed_factor
constexpr float kDistanceFactor = 0.25f;     // sc_autoaimdampen_distance_factor
constexpr float kDistSqrRange = 9000000.0f;  // RemapValClamped(dist^2, 0, 3000^2, 0, 1)
constexpr float kScale = 1.0f;               // sc_autoaim_scale
constexpr float kInputPerDegree = 10.0f;     // HL2 turns 0.1 deg per unit of (Steam delta x 0.25)
constexpr float kLargestLeftover = 0.003f;   // see SlowdownForFrame; from recordings at 59, 69 and 117 fps
constexpr int kLeftoverSteps = 15;

// --- Client: the strafe pull (hl2_complete client 0x10166b30), stock cvar values ---
constexpr float kPullDegPerSec = 300.0f * 0.03f;  // 300 x sc_autoaim_magnetism, for one call
constexpr float kHl2Tick = 0.015f;                // HL2 pulls in every frame and again in every tick, see PullRate

// --- Client: the camera itself ---
// HL2 turns 0.025 deg per unit of Steam camera movement. Black Mesa turns its look sensitivity x one tick
// (1/64 s), and that setting is 0.85 by default. Scaling by this makes the default match HL2.
constexpr float kDegPerSteamUnit = 0.025f;
constexpr float kBmDefaultLook = 0.85f;      // in_gyro_look_yaw_sensitivity / in_gyro_look_pitch_sensitivity
constexpr float kBmTick = 1.0f / 64.0f;
constexpr float kLookScale = kDegPerSteamUnit / (kBmDefaultLook * kBmTick);  // 1.882
constexpr float kPitchLimit = 89.0f;         // cl_pitchup / cl_pitchdown

struct Vec3 {
    float x, y, z;
};

inline Vec3 Sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// Source AngleVectors: pitch down is positive.
inline Vec3 Forward(float pitchDeg, float yawDeg) {
    const float d2r = 3.14159265358979f / 180.0f;
    float cp = std::cos(pitchDeg * d2r), sp = std::sin(pitchDeg * d2r);
    float cy = std::cos(yawDeg * d2r), sy = std::sin(yawDeg * d2r);
    return {cp * cy, cp * sy, -sp};
}

// Scale one camera movement (pitch, yaw) to HL2's turn rate. Black Mesa has already applied its pitch limit.
inline void ScaleLook(const float* before, float* angles) {
    float limit = std::fabs(angles[0]) > kPitchLimit ? std::fabs(angles[0]) : kPitchLimit;
    float pitch = before[0] + (angles[0] - before[0]) * kLookScale;
    angles[0] = pitch > limit ? limit : (pitch < -limit ? -limit : pitch);
    angles[1] = before[1] + (angles[1] - before[1]) * kLookScale;
}

// --- Client: zoom (hl2_complete client 0x101cb9c0) ---
// HL2 multiplies the turn, after the slowdown, by current FOV / normal FOV, both whole degrees. HL2's normal is
// default_fov (75), its own default. Black Mesa's players choose theirs, so the caller passes the player's own.
inline float ZoomFactor(float fov, int normalFov) {
    int now = static_cast<int>(fov);
    return now > 0 && normalFov > 0 ? static_cast<float>(now) / static_cast<float>(normalFov) : 1.0f;
}

// The FOV on screen now (Black Mesa client 0x100ac3d0): 0 means normal, and a change is eased in over `rate` seconds.
inline float CurrentFov(int fov, int startFov, float sinceChange, float rate, int normalFov) {
    float to = static_cast<float>(fov ? fov : normalFov);
    if (startFov <= 0 || rate <= 0.0f || sinceChange >= rate) return to;
    float t = sinceChange > 0.0f ? sinceChange / rate : 0.0f;
    float from = static_cast<float>(startFov);
    return from + (to - from) * (3.0f * t * t - 2.0f * t * t * t);
}

// What a target's own GetAutoAimRadius says. Black Mesa's answer depends on its sk_autoaim_mode (1 or 2).
struct GameSize {
    float size = 0.0f;         // this target's answer
    float defaultSize = 0.0f;  // the default function's answer: 48 in mode 2, else 24
    bool fixed = false;        // its function returns one number in every mode
    bool asksMode = false;     // its function has a number for mode 2 and half of it otherwise (headcrabs)
};

// The mode 2 answer, HL2's Enhanced, from either mode. A standing zombie passes the question on to the default function,
// one cut in half has a fixed 12.
inline float EnhancedSize(const GameSize& s) {
    if (!(s.size > 0.0f)) return -1.0f;
    // Only Black Mesa's Gonarch is larger than anything in HL2 (2000). HL2's default keeps assist from always being on.
    if (s.size > kLargestRadius) return kNpcRadius;
    if (s.fixed || s.defaultSize == kNpcRadius) return s.size;
    if (s.size == s.defaultSize) return kNpcRadius;
    return s.asksMode ? s.size * 2.0f : s.size;
}

// Distance between the crosshair ray and a point (GetAutoaimScore's miss distance).
inline float RayMiss(Vec3 eye, Vec3 forward, Vec3 point) {
    Vec3 dir = Sub(point, eye);
    float along = Dot(dir, forward), sqr = Dot(dir, dir) - along * along;
    return sqr > 0.0f ? std::sqrt(sqr) : 0.0f;
}

// GetAutoaimScore > 0 plus AutoaimDeflection's range, behind and deflection checks, for one candidate.
// eye: Weapon_ShootPosition; forward: from the view angles; center: GetAutoAimCenter of the target.
// flying: both games let a flying target be at any angle, so only the radius counts for it.
inline bool WithinGate(Vec3 eye, Vec3 forward, float pitchDeg, Vec3 center, float radius, bool flying = false) {
    Vec3 dir = Sub(center, eye);
    float dist2d = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    if (dist2d > kMaxDist) return false;
    float len = std::sqrt(Dot(dir, dir));
    if (len < 1e-3f) return true;
    float along = Dot(dir, forward);
    float dot = along / len;
    if (dot < 0.0f) return false;
    // Wild shots are refused unless looking down 30-90 deg (the mode 2 exception).
    if (!flying && dot < kMaxDeflection && (pitchDeg < 30.0f || pitchDeg > 90.0f)) return false;
    float perpSqr = Dot(dir, dir) - along * along;  // squared distance from the crosshair ray
    return perpSqr <= radius * radius;
}

// The per-axis camera factor while the target flag is set. `in` = |axis movement in HL2 input units|
// (degrees x 10). distSqr = squared distance to the target, or a negative number if there is none.
inline float SlowdownFactor(float in, float distSqr) {
    float range = kDampenRange * kScale;  // x sc_sensitivity_scale (1)
    if (in >= range) return 1.0f;
    float distTerm = 0.0f;
    if (distSqr >= 0.0f) {
        float t = distSqr / kDistSqrRange;
        distTerm = (t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t)) * kDistanceFactor;
    }
    float exponent = (in / range) * kSpeedFactor + kScale + distTerm;
    float f = std::pow(kDampen, exponent);
    return f < 1.0f ? f : 1.0f;
}

// The part of a whole frame's turn (degrees, one axis) that HL2 keeps while the target flag is set.
// HL2 turns in two pieces per frame, a small leftover and the rest, and slows each piece that is under 3.5 degrees. So
// full stick (248 deg/s) is slowed at 70 fps and up, not at 58 and down, and only some of the time in between. The
// leftover is worth 0 to about 3 ms of turning and varies from frame to frame. The mod turns once per frame and can't
// know HL2's leftover, so it takes the average over that range: the same drag as HL2 without its flicker.
inline float SlowdownForFrame(float degrees, float dt, float distSqr) {
    float in = std::fabs(degrees) * kInputPerDegree;
    if (dt <= 0.0f) return SlowdownFactor(in, distSqr);
    float kept = 0.0f;
    for (int i = 0; i < kLeftoverSteps; ++i) {
        float leftover = (i + 0.5f) / kLeftoverSteps * kLargestLeftover / dt;
        if (leftover > 1.0f) leftover = 1.0f;
        float rest = 1.0f - leftover;
        kept += leftover * SlowdownFactor(in * leftover, distSqr) + rest * SlowdownFactor(in * rest, distSqr);
    }
    return kept / kLeftoverSteps;
}

inline float RemapClamped(float v, float a, float b, float c, float d) {
    float t = (v - a) / (b - a);
    return c + (d - c) * (t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t));
}

inline float WrapDegrees(float a) {
    a = std::fmod(a + 180.0f, 360.0f);
    return a < 0.0f ? a + 180.0f : a - 180.0f;
}

// Source VectorAngles, pitch in -90..90.
inline void AnglesOf(Vec3 v, float* pitchDeg, float* yawDeg) {
    const float r2d = 180.0f / 3.14159265358979f;
    *pitchDeg = std::atan2(-v.z, std::sqrt(v.x * v.x + v.y * v.y)) * r2d;
    *yawDeg = std::atan2(v.y, v.x) * r2d;
}

// HL2's strongest pull in degrees per second, for frames of dt seconds. HL2 runs the pull in every frame and again in
// every tick (15 ms), and each run turns 9 deg/s x the frame's length. The first tick in a frame uses that length, any
// others use the tick's. It comes to 14.0 at 120 fps, 18.9 at 60 and 23.0 at 30.
inline float PullRate(float dt) {
    if (dt <= 0.0f) return 0.0f;
    return kPullDegPerSec * (dt < kHl2Tick ? 1.0f + dt / kHl2Tick : 3.0f - kHl2Tick / dt);
}

// How far (degrees) HL2 turns the view toward its target in a frame of dt seconds: full while strafing past it at 100+
// units/s, nothing while standing still or walking straight toward it.
inline float PullStep(Vec3 forward, Vec3 velocity, Vec3 toAim, float dt) {
    float speed = std::sqrt(Dot(velocity, velocity)), dist = std::sqrt(Dot(toAim, toAim));
    if (speed < 1e-3f || dist < 1e-3f || dt <= 0.0f) return 0.0f;
    float speedF = RemapClamped(speed, 20.0f, 100.0f, 0.0f, 1.0f);
    float strafeF = RemapClamped(std::fabs(Dot(forward, velocity)) / speed, 0.707f, 0.975f, 1.0f, 0.0f);
    float alignF = RemapClamped(std::fabs(Dot(forward, toAim)) / dist, 0.8f, 1.0f, 0.0f, 1.0f);
    return dt * PullRate(dt) * kScale * speedF * strafeF * strafeF * alignF;
}

// Source ApproachAngle: turn from yaw toward target by at most step, the short way round.
inline float ApproachYaw(float yaw, float target, float step) {
    float left = WrapDegrees(target - yaw);
    return yaw + (left > step ? step : (left < -step ? -step : left));
}

} // namespace hl2
} // namespace hl2aim
