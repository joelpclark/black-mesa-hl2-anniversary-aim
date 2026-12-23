#include "player_state.h"

#include "log.h"
#include "netvars.h"
#include "scan.h"

#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>

namespace hl2aim {
namespace {

// Weapon methods in client.dll, checked before use.
constexpr int kMaxClipSlot = 0x520 / 4;
constexpr int kClipSlot = 0x580 / 4;
const std::vector<int> kMaxClipPattern = {
    0x56, 0x0F, 0xB7, 0xB1, 0x100, 0x100, 0x100, 0x100, 0xE8, 0x100, 0x100, 0x100, 0x100,
    0x56, 0x8B, 0xC8, 0x8B, 0x10, 0xFF, 0x52, 0x14, 0x5E, 0x8B, 0x80, 0xD8, 0x02, 0x00, 0x00, 0xC3};
const std::vector<int> kClipPattern = {0x8B, 0x81, 0x100, 0x100, 0x00, 0x00, 0xC3};

using GetIntFn = int(__fastcall*)(void* self, void* edx);

constexpr uint32_t kNoHandle = 0xFFFFFFFFu;
constexpr int kFullHealth = 100;

ClientClass* g_class = nullptr;  // the offsets below belong to this player class
int g_health = -1, g_weapon = -1;

void** g_checked = nullptr;  // the last kind of gun looked at, and whether its methods matched
bool g_matched = false, g_warned = false;

uint8_t* Player() {
    if (!EntitiesInit()) return nullptr;
    uint8_t* player = EntityByIndex(1);  // single player: the local player is entity 1
    ClientClass* cls = ClassOf(player);
    if (!cls) return nullptr;
    if (cls != g_class) {
        g_class = cls;
        g_health = NetvarOffset(cls, "m_iHealth");
        g_weapon = NetvarOffset(cls, "m_hActiveWeapon");
        if (g_health < 0) LogWarn("Player: health not found. No low health warnings.");
        if (g_weapon < 0) LogWarn("Player: the gun in hand wasn't found. No beeps.");
    }
    return player;
}

bool Matches(void** vtable, int slot, const std::vector<int>& pattern) {
    __try {
        auto* fn = static_cast<uint8_t*>(vtable[slot]);
        return FindPattern(fn, pattern.size(), pattern) == fn;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace

int PlayerHealth() {
    uint8_t* player = Player();
    if (!player || g_health < 0) return kFullHealth;
    int health;
    std::memcpy(&health, player + g_health, sizeof health);
    return health;
}

void* PlayerWeapon() {
    uint8_t* player = Player();
    if (!player || g_weapon < 0) return nullptr;
    uint32_t handle;
    std::memcpy(&handle, player + g_weapon, sizeof handle);
    return handle == kNoHandle ? nullptr : EntityByHandle(handle);
}

void WeaponAmmo(void* weapon, int* clip, int* maxClip) {
    *clip = *maxClip = -1;
    if (!weapon) return;
    void** vtable = *reinterpret_cast<void***>(weapon);
    if (vtable != g_checked) {
        g_checked = vtable;
        g_matched = Matches(vtable, kMaxClipSlot, kMaxClipPattern) && Matches(vtable, kClipSlot, kClipPattern);
        if (!g_matched && !g_warned) {
            g_warned = true;
            LogWarn("Player: a gun's ammo wasn't recognized. No low ammo warnings for it.");
        }
    }
    if (!g_matched) return;
    *clip = reinterpret_cast<GetIntFn>(vtable[kClipSlot])(weapon, nullptr);
    *maxClip = reinterpret_cast<GetIntFn>(vtable[kMaxClipSlot])(weapon, nullptr);
}

} // namespace hl2aim
