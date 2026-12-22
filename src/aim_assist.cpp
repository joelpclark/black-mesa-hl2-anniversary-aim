#include "aim_assist.h"

#include "hl2_rules.h"
#include "log.h"
#include "netvars.h"
#include "scan.h"

#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace hl2aim {
namespace {

using hl2::Vec3;

// ---------------------------------------------------------------- magnetism removal

// Black Mesa's pull function is __thiscall(C_BasePlayer*) with no stack arguments.
void __fastcall NoMagnetism(void* /*self*/, void* /*edx*/) {}

uint8_t* g_magCallSite = nullptr;
int32_t g_magOriginalRel = 0;
bool g_magRemoved = false;

bool WriteRel32(uint8_t* callSite, int32_t rel) {
    DWORD old;
    if (!VirtualProtect(callSite + 1, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
    std::memcpy(callSite + 1, &rel, 4);
    VirtualProtect(callSite + 1, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), callSite, 5);
    return true;
}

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

constexpr float kReferenceFrameTime = 1.0f / 60.0f;  // see SlowdownApply

struct PlayerOffsets {
    ClientClass* cls = nullptr;
    int onTarget = -1;        // m_fOnTarget (bool)
    int aimTarget = -1;       // m_hAutoAimTarget (EHANDLE)
    int aimPoint = -1;        // m_vecAutoAimPoint (Vector)
    int origin = -1;          // m_vecOrigin
    int viewOffset = -1;      // m_vecViewOffset[0..2]
    int activeWeapon = -1;    // m_hActiveWeapon (EHANDLE)
    bool ok() const {
        return onTarget >= 0 && aimTarget >= 0 && aimPoint >= 0 && origin >= 0 && viewOffset >= 0 &&
               activeWeapon >= 0;
    }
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
    g_player = o;
    if (!o.ok()) {
        LogWarn("Aim assist: player fields not found in %s (onTarget %d, target %d, point %d, origin %d, "
                "viewOffset %d, weapon %d). HL2 slowdown disabled.",
                cls->networkName ? cls->networkName : "?", o.onTarget, o.aimTarget, o.aimPoint, o.origin,
                o.viewOffset, o.activeWeapon);
        g_failed = true;
        return false;
    }
    if (!g_announced) {
        g_announced = true;
        Log("Aim assist: HL2 Enhanced slowdown active (%s: onTarget +0x%X, target +0x%X, point +0x%X, "
            "origin +0x%X, viewOffset +0x%X, weapon +0x%X).",
            cls->networkName ? cls->networkName : "?", o.onTarget, o.aimTarget, o.aimPoint, o.origin,
            o.viewOffset, o.activeWeapon);
    }
    return true;
}

// HL2's target flag for the candidate Black Mesa's server networked, re-evaluated every 0.1 s.
bool EvaluateGate(uint8_t* player, uint8_t* target, const float angles[3]) {
    if (!target) return false;
    // Crosshair directly on the target: HL2's "natural" hit, which sets the flag with no radius test.
    if (Read<uint8_t>(player, g_player.onTarget)) return true;

    Vec3 origin = Read<Vec3>(player, g_player.origin);
    Vec3 viewOffset = Read<Vec3>(player, g_player.viewOffset);
    Vec3 eye{origin.x + viewOffset.x, origin.y + viewOffset.y, origin.z + viewOffset.z};
    Vec3 center = Read<Vec3>(player, g_player.aimPoint);  // Black Mesa's BodyTarget for the candidate

    float radius = hl2::kNpcRadius;
    ClientClass* tc = ClassOf(target);
    if (tc && tc->networkName && std::strstr(tc->networkName, "Prop")) radius = hl2::kPropRadius;

    uint8_t* weapon = EntityByHandle(Read<uint32_t>(player, g_player.activeWeapon));
    ClientClass* wc = ClassOf(weapon);
    if (wc && wc->networkName && std::strcmp(wc->networkName, "CWeapon_357") == 0) radius *= hl2::k357Scale;

    return hl2::WithinGate(eye, hl2::Forward(angles[0], angles[1]), angles[0], center, radius);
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

} // namespace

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

void SlowdownReset() {
    g_gate = false;
    g_nextGate = 0.0f;
    g_lastRealtime = -1.0f;
    g_player = PlayerOffsets{};
    g_originCount = 0;
}

void SlowdownApply(const float before[3], float* viewangles, float realtime, float curtime) {
    float dt = (g_lastRealtime >= 0.0f) ? realtime - g_lastRealtime : 0.0f;
    g_lastRealtime = realtime;
    if (g_failed || !EntitiesInit()) return;

    uint8_t* player = EntityByIndex(1);  // single player: the local player is entity 1
    ClientClass* cls = ClassOf(player);
    if (!cls || !cls->networkName || !std::strstr(cls->networkName, "Player")) return;
    if (!ResolvePlayer(cls)) return;

    uint8_t* target = EntityByHandle(Read<uint32_t>(player, g_player.aimTarget));

    // HL2's server refreshes the flag every 0.1 s (next = curtime + 0.1 once curtime - next > -0.001).
    if (curtime - g_nextGate > -0.001f || g_nextGate - curtime > 1.0f) {
        g_gate = EvaluateGate(player, target, before);
        g_nextGate = curtime + hl2::kGateInterval;
    }
    if (!g_gate) return;

    // HL2's threshold and speed term use one frame's movement, and HL2 ran at 60 fps on the Steam Deck.
    // Express this frame's movement as the movement a 60 fps frame would have had at the same turn rate,
    // so the slowdown is the same at any Black Mesa frame rate.
    if (dt <= 0.0f || dt > 0.25f) dt = kReferenceFrameTime;
    float toReference = kReferenceFrameTime / dt;
    float distSqr = TargetDistSqr(player, target);
    for (int axis = 0; axis < 2; ++axis) {
        float delta = viewangles[axis] - before[axis];
        if (delta == 0.0f) continue;
        float in = std::fabs(delta) * toReference * hl2::kInputPerDegree;
        viewangles[axis] = before[axis] + delta * hl2::SlowdownFactor(in, distSqr);
    }
}

} // namespace hl2aim
