#include "object_targets.h"

#include "log.h"
#include "multiplayer.h"
#include "scan.h"

#include <cstdint>
#include <cstring>
#include <vector>

namespace hl2aim {
namespace {

using AskFn = bool(__fastcall*)(void* self, void* edx);

// In the target search: if (!target->IsAlive()) skip it; if (it is being deleted) skip it.
const std::vector<int> kAlivePattern = {
    0x8B, 0x06, 0x8B, 0xCE,                                      // mov eax, [esi]; mov ecx, esi
    0x8B, 0x80, 0x100, 0x100, 0x00, 0x00, 0xFF, 0xD0,            // mov eax, [eax+IsAlive]; call eax
    0x84, 0xC0, 0x0F, 0x84, 0x100, 0x100, 0x100, 0x100,          // test al, al; je next
    0xF6, 0x86, 0x100, 0x100, 0x00, 0x00, 0x01, 0x0F, 0x85};     // test [esi+eflags], 1; jne next
constexpr size_t kAsk = 4;            // the 8 bytes that get IsAlive and call it
constexpr size_t kAliveOperand = 6;
// The whole function that returns the entity if it is an NPC, else null. It shows IsNPC's place in the method table.
const std::vector<int> kNpcPattern = {
    0x56, 0x8B, 0xF1, 0x8B, 0x06, 0x8B, 0x80, 0x100, 0x100, 0x00, 0x00, 0xFF, 0xD0,
    0x33, 0xD2, 0x84, 0xC0, 0x0F, 0x45, 0xD6, 0x8B, 0xC2, 0x5E, 0xC3};
constexpr size_t kNpcOperand = 7;
constexpr size_t kAskSize = 8;

uint8_t* g_at = nullptr;
uint8_t g_original[kAskSize];
uint32_t g_alivePlace = 0;
uint32_t g_npcPlace = 0;
bool g_installed = false;
bool g_gaveUp = false;

bool Ask(void* entity, uint32_t place) {
    auto table = *static_cast<uint8_t**>(entity);
    return (*reinterpret_cast<AskFn*>(table + place))(entity, nullptr);
}

// Called by the search in place of IsAlive, with the target in ecx.
bool __fastcall CanBeTarget(void* entity, void*) {
    if (!Multiplayer() && !Ask(entity, g_npcPlace)) return true;
    return Ask(entity, g_alivePlace);
}

} // namespace

bool ObjectTargetsInstalled() { return g_installed; }

bool ObjectTargetsInstall() {
    if (g_installed) return true;
    if (g_gaveUp) return false;
    Module server = FindModule("server.dll");
    if (!server.ok()) return false;  // not loaded yet; try again later

    auto alive = FindPatternAll(server, kAlivePattern);
    auto npc = FindPatternAll(server, kNpcPattern);
    bool ok = alive.size() == 1 && npc.size() == 1;
    if (ok) {
        g_at = alive[0] + kAsk;
        std::memcpy(g_original, g_at, kAskSize);
        std::memcpy(&g_alivePlace, alive[0] + kAliveOperand, 4);
        std::memcpy(&g_npcPlace, npc[0] + kNpcOperand, 4);
        uint8_t code[kAskSize] = {0xE8, 0, 0, 0, 0, 0x0F, 0x1F, 0x00};  // call CanBeTarget; 3-byte nop
        int32_t rel = static_cast<int32_t>(reinterpret_cast<uint8_t*>(&CanBeTarget) - (g_at + 5));
        std::memcpy(code + 1, &rel, 4);
        ok = WriteCode(g_at, code, kAskSize);
    }
    if (!ok) {
        LogWarn("Barrels: could not change the target search (%u and %u places found). Near misses don't count for them.",
                static_cast<unsigned>(alive.size()), static_cast<unsigned>(npc.size()));
        g_gaveUp = true;
        return false;
    }
    g_installed = true;
    Log("Barrels: near misses count, like in HL2 (server+0x%X).", static_cast<unsigned>(g_at - server.base));
    return true;
}

void ObjectTargetsRestore() {
    if (!g_installed) return;
    WriteCode(g_at, g_original, kAskSize);
    g_installed = false;
    Log("Barrels restored.");
}

} // namespace hl2aim
