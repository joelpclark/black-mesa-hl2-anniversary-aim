#include "aim_assist.h"

#include "debug_state.h"
#include "hl2_rules.h"
#include "log.h"
#include "multiplayer.h"
#include "netvars.h"
#include "play_log.h"
#include "scan.h"
#include "target_size.h"

#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstring>

extern "C" hl2aim::DebugState hl2aim_debug = {1};

namespace hl2aim {
namespace {

using hl2::Vec3;

// ---------------------------------------------------------------- magnetism removal

// Black Mesa's pull function is __thiscall(C_BasePlayer*) with no stack arguments.
using MagnetismFn = void(__fastcall*)(void* self, void* edx);
MagnetismFn g_magOriginal = nullptr;

void __fastcall NoMagnetism(void* self, void* edx) {
    if (Multiplayer()) g_magOriginal(self, edx);
}

uint8_t* g_magCallSite = nullptr;
int32_t g_magOriginalRel = 0;
bool g_magRemoved = false;

bool FunctionPushes(const Module& m, uint8_t* fn, size_t len, const char* s) {
    uint8_t* str = FindString(m, s);
    if (!str) return false;
    uint32_t v = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(str));
    for (uint8_t* p = fn; p + 5 <= fn + len && p + 5 <= m.text.end; ++p) {
        if (p[0] == 0x68 && std::memcmp(p + 1, &v, 4) == 0) return true;
    }
    return false;
}

// ---------------------------------------------------------------- slowdown state

struct PlayerOffsets {
    ClientClass* cls = nullptr;
    int onTarget = -1;        // m_fOnTarget (bool)
    int aimTarget = -1;       // m_hAutoAimTarget (EHANDLE)
    int aimPoint = -1;        // m_vecAutoAimPoint (Vector)
    int origin = -1;          // m_vecOrigin
    int viewOffset = -1;      // m_vecViewOffset[0..2]
    int activeWeapon = -1;    // m_hActiveWeapon (EHANDLE)
    int velocity = -1;        // m_vecVelocity[0..2]
    int vehicle = -1;         // m_hVehicle (EHANDLE)
    int fov = -1;             // m_iFOV: 0, or what the scope or iron sights ask for
    int fovStart = -1;        // m_iFOVStart
    int fovTime = -1;         // m_flFOVTime
    int fovRate = -1;         // m_Local.m_flFOVRate
    int normalFov = -1;       // m_iDefaultFOV
    bool ok() const {
        return onTarget >= 0 && aimTarget >= 0 && aimPoint >= 0 && origin >= 0 && viewOffset >= 0 &&
               activeWeapon >= 0 && velocity >= 0 && vehicle >= 0;
    }
    bool zoomOk() const { return fov >= 0 && fovStart >= 0 && fovTime >= 0 && fovRate >= 0 && normalFov >= 0; }
};

struct ClassOrigin {
    ClientClass* cls;
    int origin;
};

PlayerOffsets g_player;
ClassOrigin g_origins[128];
int g_originCount = 0;
bool g_failed = false;       // offsets not found: slowdown disabled for the session
bool g_announced = false;
bool g_gate = false;
float g_nextGate = 0.0f;
float g_lastRealtime = -1.0f;
uint64_t g_lastApplyMs = 0;

// Strafe pull state
constexpr uint32_t kNoHandle = 0xFFFFFFFFu;
Vec3 g_aimPoint{};                  // HL2's m_vecAutoAimPoint, taken when the gate is evaluated
uint32_t g_gateTarget = kNoHandle;  // the target it belongs to
uint32_t g_lastTarget = kNoHandle;  // the target at the previous call, and where it was
Vec3 g_lastTargetPos{};
float g_lastCurtime = -1.0f;
float g_curtimeMoved = 0.0f;        // realtime when curtime last changed (it stands still while paused)

template <typename T>
T Read(uint8_t* p, int offset) {
    T v;
    std::memcpy(&v, p + offset, sizeof(T));
    return v;
}

int OriginOffset(ClientClass* cls) {
    for (int i = 0; i < g_originCount; ++i) {
        if (g_origins[i].cls == cls) return g_origins[i].origin;
    }
    int off = NetvarOffset(cls, "m_vecOrigin");
    if (g_originCount < 128) g_origins[g_originCount++] = {cls, off};
    return off;
}

bool ResolvePlayer(ClientClass* cls) {
    if (g_player.cls == cls) return g_player.ok();
    PlayerOffsets o;
    o.cls = cls;
    o.onTarget = NetvarOffset(cls, "m_fOnTarget");
    o.aimTarget = NetvarOffset(cls, "m_hAutoAimTarget");
    o.aimPoint = NetvarOffset(cls, "m_vecAutoAimPoint");
    o.origin = NetvarOffset(cls, "m_vecOrigin");
    o.viewOffset = NetvarOffset(cls, "m_vecViewOffset[0]");
    o.activeWeapon = NetvarOffset(cls, "m_hActiveWeapon");
    o.velocity = NetvarOffset(cls, "m_vecVelocity[0]");
    o.vehicle = NetvarOffset(cls, "m_hVehicle");
    o.fov = NetvarOffset(cls, "m_iFOV");
    o.fovStart = NetvarOffset(cls, "m_iFOVStart");
    o.fovTime = NetvarOffset(cls, "m_flFOVTime");
    o.fovRate = NetvarOffset(cls, "m_flFOVRate");
    o.normalFov = NetvarOffset(cls, "m_iDefaultFOV");
    g_player = o;
    if (!o.ok()) {
        LogWarn("Aim assist: player fields not found in %s (onTarget %d, target %d, point %d, origin %d, "
                "viewOffset %d, weapon %d, velocity %d, vehicle %d). HL2 aim assist disabled.",
                cls->networkName ? cls->networkName : "?", o.onTarget, o.aimTarget, o.aimPoint, o.origin,
                o.viewOffset, o.activeWeapon, o.velocity, o.vehicle);
        g_failed = true;
        return false;
    }
    if (!g_announced) {
        g_announced = true;
        Log("Aim assist: HL2 Enhanced slowdown and strafe pull active (%s: onTarget +0x%X, target +0x%X, point +0x%X, "
            "origin +0x%X, viewOffset +0x%X, weapon +0x%X, velocity +0x%X, vehicle +0x%X).",
            cls->networkName ? cls->networkName : "?", o.onTarget, o.aimTarget, o.aimPoint, o.origin,
            o.viewOffset, o.activeWeapon, o.velocity, o.vehicle);
        if (o.zoomOk()) {
            Log("Zoom: HL2's slower turning active (fov +0x%X, start +0x%X, time +0x%X, rate +0x%X, normal +0x%X).",
                o.fov, o.fovStart, o.fovTime, o.fovRate, o.normalFov);
        } else {
            LogWarn("Zoom: field of view not found (fov %d, start %d, time %d, rate %d, normal %d). Zoomed turning left "
                    "at full speed.", o.fov, o.fovStart, o.fovTime, o.fovRate, o.normalFov);
        }
    }
    return true;
}

// HL2's zoom factor for the crossbow scope and iron sights; both set the player's FOV.
float Zoom(uint8_t* player, float curtime) {
    if (!g_player.zoomOk()) return 1.0f;
    int normal = Read<int>(player, g_player.normalFov);
    float fov = hl2::CurrentFov(Read<int>(player, g_player.fov), Read<int>(player, g_player.fovStart),
                                curtime - Read<float>(player, g_player.fovTime),
                                Read<float>(player, g_player.fovRate), normal);
    return hl2::ZoomFactor(fov, normal);
}

Vec3 EyePosition(uint8_t* player) {
    Vec3 origin = Read<Vec3>(player, g_player.origin);
    Vec3 viewOffset = Read<Vec3>(player, g_player.viewOffset);
    return {origin.x + viewOffset.x, origin.y + viewOffset.y, origin.z + viewOffset.z};
}

bool IsProp(uint8_t* target) {
    ClientClass* cls = ClassOf(target);
    return cls && cls->networkName && std::strstr(cls->networkName, "Prop");
}

// HL2's GetAutoAimRadius x WeaponAutoAimScale for this target and the weapon in hand.
float TargetRadius(uint8_t* player, uint8_t* target) {
    float radius = TargetSize(player, target);
    if (radius <= 0.0f) radius = IsProp(target) ? hl2::kPropRadius : hl2::kNpcRadius;

    uint8_t* weapon = EntityByHandle(Read<uint32_t>(player, g_player.activeWeapon));
    ClientClass* wc = ClassOf(weapon);
    if (wc && wc->networkName && std::strcmp(wc->networkName, "CWeapon_357") == 0) radius *= hl2::k357Scale;
    return radius;
}

// HL2's target flag for the candidate Black Mesa's server networked, re-evaluated every 0.1 s.
bool EvaluateGate(uint8_t* player, uint8_t* target, const float angles[3]) {
    if (!target) return false;
    Vec3 eye = EyePosition(player);
    Vec3 forward = hl2::Forward(angles[0], angles[1]);
    Vec3 center = Read<Vec3>(player, g_player.aimPoint);  // Black Mesa's BodyTarget for the candidate
    // Crosshair directly on the target: HL2's "natural" hit, which sets the flag with no radius test. HL2's aim
    // point is then where the crosshair hits, so the pull holds that spot instead of dragging to the body's middle.
    if (Read<uint8_t>(player, g_player.onTarget)) {
        float along = hl2::Dot(hl2::Sub(center, eye), forward);
        g_aimPoint = {eye.x + forward.x * along, eye.y + forward.y * along, eye.z + forward.z * along};
        return true;
    }
    g_aimPoint = center;
    return hl2::WithinGate(eye, forward, angles[0], center, TargetRadius(player, target), TargetFlying(target));
}

float TargetDistSqr(uint8_t* player, uint8_t* target) {
    if (!target) return -1.0f;
    int off = OriginOffset(ClassOf(target));
    if (off < 0) return -1.0f;
    Vec3 a = Read<Vec3>(player, g_player.origin);
    Vec3 b = Read<Vec3>(target, off);
    Vec3 d = hl2::Sub(b, a);
    return hl2::Dot(d, d);
}

// HL2's strafe pull: yaw only, on top of the (already slowed) stick movement.
void StrafePull(uint8_t* player, uint8_t* target, uint32_t handle, const float before[3], float* viewangles,
                float dt) {
    // HL2 moves its aim point by the target's movement since the previous call.
    Vec3 aim = g_aimPoint;
    int off = OriginOffset(ClassOf(target));
    if (off >= 0) {
        Vec3 pos = Read<Vec3>(target, off);
        if (handle == g_lastTarget) {
            Vec3 moved = hl2::Sub(pos, g_lastTargetPos);
            aim = {aim.x + moved.x, aim.y + moved.y, aim.z + moved.z};
        }
        g_lastTarget = handle;
        g_lastTargetPos = pos;
    }
    if (Read<uint32_t>(player, g_player.vehicle) != kNoHandle) return;  // HL2: not in vehicles
    if (dt > 0.1f) dt = 0.1f;  // the engine's own frametime limit

    Vec3 toAim = hl2::Sub(aim, EyePosition(player));
    float step = hl2::PullStep(hl2::Forward(before[0], before[1]), Read<Vec3>(player, g_player.velocity), toAim, dt);
    if (step <= 0.0f) return;
    float pitch, yaw;
    hl2::AnglesOf(toAim, &pitch, &yaw);
    viewangles[1] = hl2::ApproachYaw(viewangles[1], yaw, step);
}

} // namespace

bool ControllerActive() { return g_lastApplyMs != 0 && GetTickCount64() - g_lastApplyMs < 500; }

float Hl2TargetRadius(int entityIndex) {
    uint8_t* player = EntityByIndex(1);
    uint8_t* target = EntityByIndex(entityIndex);
    if (!player || !target || !g_player.ok() || ClassOf(player) != g_player.cls) return -1.0f;
    return TargetRadius(player, target);
}

bool Hl2TargetFlying(int entityIndex) { return TargetFlying(EntityByIndex(entityIndex)); }

bool TargetIsObject(int entityIndex) { return IsProp(EntityByIndex(entityIndex)); }

bool MagnetismRemoved() { return g_magRemoved; }

bool MagnetismRemoveInstall() {
    if (g_magRemoved) return true;
    Module client = FindModule("client.dll");
    if (!client.ok()) return false;

    // The pull function is the one function that looks up all three sk_autoaim_magnetism<skill> cvars.
    uint8_t* str = FindString(client, "sk_autoaim_magnetism1");
    if (!str) {
        LogWarn("Aim assist: magnetism cvar not found. Black Mesa's pull left on.");
        return false;
    }
    uint8_t* fn = nullptr;
    int found = 0;
    for (uint8_t* push : FindPushes(client, str)) {
        uint8_t* start = FindFunctionStart(client, push);
        if (!start) continue;
        if (FunctionPushes(client, start, 0x100, "sk_autoaim_magnetism2") &&
            FunctionPushes(client, start, 0x100, "sk_autoaim_magnetism3")) {
            fn = start;
            ++found;
        }
    }
    if (found != 1) {
        LogWarn("Aim assist: expected 1 magnetism function, found %d. Black Mesa's pull left on.", found);
        return false;
    }
    auto calls = FindCallsTo(client, fn);
    if (calls.size() != 1) {
        LogWarn("Aim assist: expected 1 call to the magnetism function, found %u. Black Mesa's pull left on.",
                static_cast<unsigned>(calls.size()));
        return false;
    }
    g_magOriginal = reinterpret_cast<MagnetismFn>(fn);
    g_magCallSite = calls[0];
    std::memcpy(&g_magOriginalRel, g_magCallSite + 1, 4);
    int32_t rel = static_cast<int32_t>(reinterpret_cast<uint8_t*>(&NoMagnetism) - (g_magCallSite + 5));
    if (!WriteRel32(g_magCallSite, rel)) {
        LogWarn("Aim assist: could not patch the magnetism call. Black Mesa's pull left on.");
        return false;
    }
    g_magRemoved = true;
    Log("Aim assist: Black Mesa's view pull removed (client+0x%X).", static_cast<unsigned>(fn - client.base));
    return true;
}

void MagnetismRestore() {
    if (!g_magRemoved) return;
    WriteRel32(g_magCallSite, g_magOriginalRel);
    g_magRemoved = false;
    Log("Aim assist: Black Mesa's view pull restored.");
}

void AimAssistReset() {
    g_gate = false;
    hl2aim_debug.gate = 0;
    g_nextGate = 0.0f;
    g_lastRealtime = -1.0f;
    g_gateTarget = kNoHandle;
    g_lastTarget = kNoHandle;
    g_lastCurtime = -1.0f;
    g_player = PlayerOffsets{};
    g_originCount = 0;
}

void AimAssistApply(const float before[3], float* viewangles, float realtime, float curtime) {
    float dt = (g_lastRealtime >= 0.0f) ? realtime - g_lastRealtime : 0.0f;
    g_lastRealtime = realtime;
    g_lastApplyMs = GetTickCount64();
    if (curtime != g_lastCurtime) {
        g_lastCurtime = curtime;
        g_curtimeMoved = realtime;
    }
    bool paused = realtime - g_curtimeMoved > 0.1f;
    if (g_failed || !EntitiesInit()) return;

    uint8_t* player = EntityByIndex(1);  // single player: the local player is entity 1
    ClientClass* cls = ClassOf(player);
    if (!cls || !cls->networkName || !std::strstr(cls->networkName, "Player")) return;
    if (!ResolvePlayer(cls)) return;

    uint32_t handle = Read<uint32_t>(player, g_player.aimTarget);
    uint8_t* target = EntityByHandle(handle);

    // HL2's server refreshes the flag every 0.1 s (next = curtime + 0.1 once curtime - next > -0.001).
    if (curtime - g_nextGate > -0.001f || g_nextGate - curtime > 1.0f) {
        g_gate = EvaluateGate(player, target, before);
        g_gateTarget = handle;
        hl2aim_debug.gate = g_gate;
        std::memcpy(hl2aim_debug.aimPoint, &g_aimPoint, sizeof g_aimPoint);
        g_nextGate = curtime + hl2::kGateInterval;
    }
    float zoom = Zoom(player, curtime);
    PlayLogFrame(dt, viewangles[1] - before[1], g_gate, zoom);
    if (!g_gate) {
        g_lastTarget = kNoHandle;
        for (int axis = 0; axis < 2; ++axis) viewangles[axis] = before[axis] + (viewangles[axis] - before[axis]) * zoom;
        return;
    }

    // HL2 picks a target every 0.1 s and keeps it until the next check. Black Mesa's own changes every tick, so it can
    // be gone, or be another one, before then: use the one the flag was set for.
    target = EntityByHandle(g_gateTarget);

    // HL2's slowdown depends on how far one frame turns, so it changes with the frame rate, and so does this one.
    // As in HL2, zoom doesn't count toward the threshold.
    float distSqr = TargetDistSqr(player, target);
    for (int axis = 0; axis < 2; ++axis) {
        float delta = viewangles[axis] - before[axis];
        if (delta == 0.0f) continue;
        viewangles[axis] = before[axis] + delta * hl2::SlowdownForFrame(delta, dt, distSqr) * zoom;
    }
    if (target && !paused) StrafePull(player, target, g_gateTarget, before, viewangles, dt);
}

} // namespace hl2aim
