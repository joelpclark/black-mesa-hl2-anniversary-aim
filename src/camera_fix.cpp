#include "camera_fix.h"

#include "aim_assist.h"
#include "hl2_rules.h"
#include "log.h"
#include "multiplayer.h"
#include "scan.h"

#include <windows.h>
#include <cstdint>
#include <cstring>

namespace hl2aim {
namespace {

// The camera function is __thiscall(CInput* this, float frametime, QAngle* viewangles, CUserCmd* cmd)
// and pops its three stack arguments (ret 0Ch). A __fastcall function with a dummy EDX argument has the
// same calling convention, so we can both stand in for it and call it.
using CameraFn = void(__fastcall*)(void* self, void* edx, float frametime, float* viewangles, void* cmd);

// Debug text only the Camera function prints (the "Could not get Camera analog action data" warning is
// shared with the Joystick Camera function, so it can't identify ours).
constexpr char kCameraString[] = "Gyro input: %f, %f";

CameraFn g_original = nullptr;
uint8_t* g_callSite = nullptr;       // the E8 call we redirected
int32_t g_originalRel = 0;           // its original rel32, restored on unload
uint8_t** g_globalsPtr = nullptr;    // &gpGlobals (client CGlobalVarsBase*)
int g_lastFrame = -1;
bool g_installed = false;

int CurrentFrame() {
    uint8_t* globals = *g_globalsPtr;
    if (!globals) return -1;
    return *reinterpret_cast<int*>(globals + 0x04);  // CGlobalVarsBase::framecount
}

void __fastcall CameraHook(void* self, void* edx, float frametime, float* viewangles, void* cmd) {
    if (Multiplayer()) {
        g_original(self, edx, frametime, viewangles, cmd);
        return;
    }
    int frame = CurrentFrame();
    if (frame != -1 && frame == g_lastFrame) {
        return;  // this frame's Steam delta has already been applied
    }
    g_lastFrame = frame;
    if (!viewangles) {
        g_original(self, edx, frametime, viewangles, cmd);
        return;
    }
    float before[3] = {viewangles[0], viewangles[1], viewangles[2]};
    g_original(self, edx, frametime, viewangles, cmd);
    hl2::ScaleLook(before, viewangles);
    uint8_t* globals = *g_globalsPtr;
    if (globals) {
        float realtime = *reinterpret_cast<float*>(globals + 0x00);  // CGlobalVarsBase::realtime
        float curtime = *reinterpret_cast<float*>(globals + 0x0C);   // CGlobalVarsBase::curtime
        AimAssistApply(before, viewangles, realtime, curtime);
    }
}

} // namespace

bool CameraFixInstalled() { return g_installed; }

int ClientPlayerLimit() {
    if (!g_globalsPtr || !*g_globalsPtr) return 0;
    return *reinterpret_cast<int*>(*g_globalsPtr + 0x14);  // CGlobalVarsBase::maxClients
}

bool GameTime(float* seconds) {
    if (!g_globalsPtr || !*g_globalsPtr) return false;
    *seconds = *reinterpret_cast<float*>(*g_globalsPtr + 0x0C);  // CGlobalVarsBase::curtime
    return true;
}

bool CameraFixInstall() {
    if (g_installed) return true;

    Module client = FindModule("client.dll");
    if (!client.ok()) return false;  // not loaded yet; try again later

    // 1. The camera function is the only code that uses this debug string.
    uint8_t* str = FindString(client, kCameraString);
    if (!str) {
        LogWarn("Camera fix: anchor string not found. Game version not supported; camera left stock.");
        return false;
    }
    auto pushes = FindPushes(client, str);
    if (pushes.size() != 1) {
        LogWarn("Camera fix: expected 1 reference to the anchor string, found %u. Camera left stock.",
                static_cast<unsigned>(pushes.size()));
        return false;
    }
    uint8_t* fn = FindFunctionStart(client, pushes[0]);
    if (!fn) {
        LogWarn("Camera fix: function start not found. Camera left stock.");
        return false;
    }

    // 2. Inside it: "mov ecx, [gpGlobals]" followed by "mulss xmm0, [ecx+1Ch]" (x interval_per_tick).
    uint8_t* hit = FindPattern(fn, 0x200, {0x8B, 0x0D, 0x100, 0x100, 0x100, 0x100,  // mov ecx,[imm32]
                                           0x8B, 0x15, 0x100, 0x100, 0x100, 0x100,  // mov edx,[imm32]
                                           0xF3, 0x0F, 0x59, 0x41, 0x1C});          // mulss xmm0,[ecx+1C]
    if (!hit) {
        LogWarn("Camera fix: gpGlobals reference not found. Camera left stock.");
        return false;
    }
    uint32_t globalsAddr;
    std::memcpy(&globalsAddr, hit + 2, 4);
    g_globalsPtr = reinterpret_cast<uint8_t**>(static_cast<uintptr_t>(globalsAddr));

    // 3. It must have exactly one caller: the controller-move routine.
    auto calls = FindCallsTo(client, fn);
    if (calls.size() != 1) {
        LogWarn("Camera fix: expected 1 call to the camera function, found %u. Camera left stock.",
                static_cast<unsigned>(calls.size()));
        return false;
    }

    // 4. Redirect that call to our hook.
    g_original = reinterpret_cast<CameraFn>(fn);
    g_callSite = calls[0];
    std::memcpy(&g_originalRel, g_callSite + 1, 4);
    int32_t newRel = static_cast<int32_t>(reinterpret_cast<uint8_t*>(&CameraHook) - (g_callSite + 5));
    if (!WriteRel32(g_callSite, newRel)) {
        LogWarn("Camera fix: could not patch the call site. Camera left stock.");
        return false;
    }
    g_lastFrame = -1;
    AimAssistReset();
    g_installed = true;
    Log("Camera fix active: Steam Input camera applies once per frame at HL2's turn speed (client+0x%X).",
        static_cast<unsigned>(fn - client.base));
    return true;
}

void CameraFixRemove() {
    if (!g_installed) return;
    WriteRel32(g_callSite, g_originalRel);
    g_installed = false;
    Log("Camera fix removed.");
}

} // namespace hl2aim
