#include "bullet_bend.h"

#include "aim_assist.h"
#include "debug_state.h"
#include "hl2_rules.h"
#include "log.h"
#include "multiplayer.h"
#include "play_log.h"
#include "scan.h"

#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace hl2aim {
namespace {

// Source SDK 2013 autoaim_params_t, checked against both games' GetAutoaimVector.
struct AutoaimParams {
    hl2::Vec3 dir;          // +0x00  out: shot direction
    hl2::Vec3 point;        // +0x0C  out: the target's auto-aim center
    uint32_t entity;        // +0x18  out: EHANDLE
    bool assisting;         // +0x1C  out: a near miss was corrected
    bool onTargetNatural;   // +0x1D  out: the crosshair is on a target
    float scale;            // +0x20  in
    float maxDist;          // +0x24  in
};
static_assert(sizeof(AutoaimParams) == 0x28, "autoaim_params_t layout");

// __cdecl(shooter, position, angles, bullet type, attack mode, extra)
using FireFn = int(__cdecl*)(void*, const float*, const float*, int, int, uint32_t);
// __thiscall(CBasePlayer*, autoaim_params_t&)
using AutoaimFn = void(__fastcall*)(void* self, void* edx, AutoaimParams* params);

// Black Mesa's radius for a target is only HL2 Enhanced's when sk_autoaim_mode is 2, otherwise half for most. Ask with
// a wide scale, then apply HL2's radius. The scale doesn't change which target scores best among equal radii.
constexpr float kSearchScale = 4.0f;
constexpr int kEntityIndexMask = 0x1FFF;  // Black Mesa's EHANDLE: 13 index bits
constexpr size_t kFireCalls = 5;

const std::vector<int> kFirePattern = {
    0x55, 0x8B, 0xEC, 0x56, 0x8B, 0x75, 0x08, 0x85, 0xF6, 0x0F, 0x84, 0x100, 0x100, 0x100, 0x100,  // if (!shooter)
    0x57, 0x8B, 0x7D, 0x14, 0x57, 0xE8, 0x100, 0x100, 0x100, 0x100, 0x83, 0xC4, 0x04,              // lookup(type)
    0x85, 0xC0, 0x74, 0x100, 0x53, 0xFF, 0x75, 0x1C, 0xFF, 0x75, 0x18, 0x57,
    0xFF, 0x75, 0x10, 0xFF, 0x75, 0x0C, 0x56, 0xE8};
const std::vector<int> kAutoaimPattern = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x34, 0x56, 0x57, 0x8B, 0x7D, 0x08, 0x8B, 0xF1, 0xC6, 0x47, 0x1C, 0x00,
    0x8B, 0x06, 0x8B, 0x80, 0x100, 0x100, 0x00, 0x00, 0xFF, 0xD0, 0x84, 0xC0, 0x0F, 0x84};

FireFn g_fire = nullptr;
AutoaimFn g_autoaim = nullptr;
std::vector<uint8_t*> g_callSites;
std::vector<int32_t> g_originalRels;
bool g_installed = false;
bool g_gaveUp = false;

// Class name from the object's MSVC type information, e.g. ".?AVCBlackMesaPlayer@@".
bool IsPlayer(void* object) {
    __try {
        uint8_t* locator = (*reinterpret_cast<uint8_t***>(object))[-1];
        const char* name = *reinterpret_cast<const char**>(locator + 0x0C) + 8;
        return std::strcmp(name, ".?AVCBlackMesaPlayer@@") == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The shot HL2 would fire: true and `out` when a near miss is bent. `barrel`: the game's target is an object. Only called
// for the player's own shots.
bool BendShot(void* shooter, const float* position, const float* angles, float out[3], bool* barrel) {
    AutoaimParams params{};
    params.entity = 0xFFFFFFFFu;
    params.scale = kSearchScale;
    params.maxDist = hl2::kMaxDist;
    g_autoaim(shooter, nullptr, &params);
    hl2aim_debug.onTarget = params.onTargetNatural;
    hl2aim_debug.candidate = params.assisting;
    hl2aim_debug.miss = hl2aim_debug.radius = -1.0f;
    if (params.entity == 0xFFFFFFFFu) return false;
    const int target = static_cast<int>(params.entity & kEntityIndexMask);
    *barrel = TargetIsObject(target);
    if (!params.assisting) return false;

    float radius = Hl2TargetRadius(target);
    if (radius <= 0.0f) return false;
    hl2::Vec3 eye{position[0], position[1], position[2]};
    hl2::Vec3 forward = hl2::Forward(angles[0], angles[1]);
    hl2aim_debug.radius = radius;
    hl2aim_debug.miss = hl2::RayMiss(eye, forward, params.point);
    if (!hl2::WithinGate(eye, forward, angles[0], params.point, radius, Hl2TargetFlying(target))) return false;

    float pitch, yaw;
    hl2::AnglesOf(params.dir, &pitch, &yaw);
    if (!std::isfinite(pitch) || !std::isfinite(yaw)) return false;
    out[0] = pitch;
    out[1] = yaw;
    out[2] = angles[2];
    return true;
}

int __cdecl FireHook(void* shooter, const float* position, const float* angles, int type, int mode, uint32_t extra) {
    float bent[3];
    if (shooter && position && angles && !Multiplayer() && ControllerActive() && IsPlayer(shooter)) {
        const float* aimed = angles;
        bool barrel = false;
        bool bend = BendShot(shooter, position, angles, bent, &barrel);
        PlayLogShot(bend, hl2aim_debug.onTarget != 0, barrel);
        if (bend) {
            angles = bent;
            ++hl2aim_debug.bent;
        }
        std::memcpy(hl2aim_debug.aimed, aimed, sizeof hl2aim_debug.aimed);
        std::memcpy(hl2aim_debug.fired, angles, sizeof hl2aim_debug.fired);
        ++hl2aim_debug.shots;
    }
    return g_fire(shooter, position, angles, type, mode, extra);
}

} // namespace

bool BulletBendInstalled() { return g_installed; }

bool BulletBendInstall() {
    if (g_installed) return true;
    if (g_gaveUp) return false;
    Module server = FindModule("server.dll");
    if (!server.ok()) return false;  // not loaded yet; try again later

    auto fire = FindPatternAll(server, kFirePattern);
    auto autoaim = FindPatternAll(server, kAutoaimPattern);
    if (fire.size() != 1 || autoaim.size() != 1) {
        LogWarn("Bullet bending: expected 1 firing and 1 auto-aim function, found %u and %u. Shots left stock.",
                static_cast<unsigned>(fire.size()), static_cast<unsigned>(autoaim.size()));
        g_gaveUp = true;
        return false;
    }
    auto calls = FindCallsTo(server, fire[0]);
    if (calls.size() != kFireCalls) {
        LogWarn("Bullet bending: expected %u calls to the firing function, found %u. Shots left stock.",
                static_cast<unsigned>(kFireCalls), static_cast<unsigned>(calls.size()));
        g_gaveUp = true;
        return false;
    }

    g_fire = reinterpret_cast<FireFn>(fire[0]);
    g_autoaim = reinterpret_cast<AutoaimFn>(autoaim[0]);
    for (uint8_t* site : calls) {
        int32_t original;
        std::memcpy(&original, site + 1, 4);
        int32_t rel = static_cast<int32_t>(reinterpret_cast<uint8_t*>(&FireHook) - (site + 5));
        if (!WriteRel32(site, rel)) {
            LogWarn("Bullet bending: could not patch a firing call. Shots left stock.");
            BulletBendRestore();
            g_gaveUp = true;
            return false;
        }
        g_callSites.push_back(site);
        g_originalRels.push_back(original);
    }
    g_installed = true;
    Log("Bullet bending: HL2's near-miss correction active (server+0x%X, %u gun calls).",
        static_cast<unsigned>(fire[0] - server.base), static_cast<unsigned>(calls.size()));
    return true;
}

void BulletBendRestore() {
    for (size_t i = 0; i < g_callSites.size(); ++i) WriteRel32(g_callSites[i], g_originalRels[i]);
    g_callSites.clear();
    g_originalRels.clear();
    if (g_installed) Log("Bullet bending removed.");
    g_installed = false;
}

} // namespace hl2aim
