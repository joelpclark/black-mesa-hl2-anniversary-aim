#include "target_size.h"

#include "hl2_rules.h"
#include "log.h"
#include "scan.h"

#include <windows.h>
#include <cstring>
#include <vector>

namespace hl2aim {
namespace {

using SizeFn = float(__fastcall*)(void* self, void* edx);
using ServerEntityFn = void*(__fastcall*)(void* self, void* edx, void* clientEntity);

// CBaseEntity::GetAutoAimRadius, whole: return gamerules->GetAutoAimMode() == 2 ? 48 : 24. The headcrabs' version has the
// same code with other numbers.
const std::vector<int> kDefaultSizePattern = {
    0x8B, 0x0D, 0x100, 0x100, 0x100, 0x100, 0x8B, 0x01, 0xFF, 0x90, 0x100, 0x100, 0x00, 0x00,
    0x83, 0xF8, 0x02, 0x75, 0x07, 0xD9, 0x05, 0x100, 0x100, 0x100, 0x100, 0xC3,
    0xD9, 0x05, 0x100, 0x100, 0x100, 0x100, 0xC3};
constexpr size_t kModeCheck = 14;       // cmp eax, 2
constexpr size_t kEnhancedOperand = 21;
constexpr size_t kOtherOperand = 28;

// In the game's target search: if (target->m_fFlags & FL_FLY) skip the angle limit; else ask the weapon for it.
const std::vector<int> kFlyingPattern = {
    0xF7, 0x86, 0x100, 0x100, 0x100, 0x100, 0x00, 0x08, 0x00, 0x00, 0x75, 0x100,  // test [esi+flags], 800h; jne
    0x8B, 0x4D, 0x100, 0x85, 0xC9, 0x74, 0x100, 0x8B, 0x01, 0x8B, 0x80, 0x100, 0x100, 0x00, 0x00, 0xFF, 0xD0};
constexpr size_t kFlagsOperand = 2;
constexpr uint32_t kFlying = 0x800;
constexpr uint32_t kLargestOffset = 0x1000;

// IServerTools::GetIServerEntity(client entity): the server's copy, or null if it is gone.
const std::vector<int> kServerEntityPattern = {0x55, 0x8B, 0xEC, 0x8B, 0x4D, 0x08, 0x85, 0xC9, 0x75, 0x06, 0x33,
                                               0xC0, 0x5D, 0xC2, 0x04, 0x00, 0x8B, 0x01, 0xFF, 0x50, 0x08};
constexpr int kServerEntitySlot = 1;
constexpr int kMaxSlots = 256;

Module g_server;
uint8_t* g_defaultSize = nullptr;
void* g_tools = nullptr;
int g_slot = -1;
uint32_t g_flagsOffset = 0;
bool g_gaveUp = false;
bool g_warned = false;

float FloatAt(const uint8_t* operand) {
    uint32_t address;
    std::memcpy(&address, operand, 4);
    uint8_t* value = reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(address));
    if (value < g_server.rdata.begin || value + 4 > g_server.rdata.end) return -1.0f;
    float f;
    std::memcpy(&f, value, 4);
    return f;
}

bool InText(const uint8_t* p, size_t len) { return p >= g_server.text.begin && p + len <= g_server.text.end; }

// The player has the default size, so its method table shows which slot the function is in.
int FindSlot(void* serverPlayer) {
    int slot = -1;
    __try {
        auto table = *reinterpret_cast<uint8_t***>(serverPlayer);
        for (int i = 0; i < kMaxSlots && InText(table[i], 1); ++i) {
            if (table[i] != g_defaultSize) continue;
            if (slot >= 0) return -1;
            slot = i;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return slot;
}

void* ServerEntity(uint8_t* clientEntity) {
    __try {
        auto fn = reinterpret_cast<ServerEntityFn>((*reinterpret_cast<void***>(g_tools))[kServerEntitySlot]);
        return fn(g_tools, nullptr, clientEntity);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool ToolsInit() {
    if (g_tools) return true;
    using CreateInterfaceFn = void*(__cdecl*)(const char*, int*);
    auto create = reinterpret_cast<CreateInterfaceFn>(
        GetProcAddress(reinterpret_cast<HMODULE>(g_server.base), "CreateInterface"));
    void* tools = create ? create("VSERVERTOOLS003", nullptr) : nullptr;
    if (!tools) return false;
    uint8_t* fn = (*reinterpret_cast<uint8_t***>(tools))[kServerEntitySlot];
    size_t len = kServerEntityPattern.size();
    if (!InText(fn, len) || FindPattern(fn, len, kServerEntityPattern) != fn) return false;
    g_tools = tools;
    return true;
}

float Unknown(const char* why) {
    if (!g_warned) {
        g_warned = true;
        LogWarn("Target sizes: %s. Using 48 for every enemy and 24 for objects.", why);
    }
    return -1.0f;
}

} // namespace

bool TargetSizeInit() {
    if (g_defaultSize) return true;
    if (g_gaveUp) return false;
    g_server = FindModule("server.dll");
    if (!g_server.ok()) return false;
    uint8_t* found = nullptr;
    int count = 0;
    for (uint8_t* hit : FindPatternAll(g_server, kDefaultSizePattern)) {
        if (FloatAt(hit + kEnhancedOperand) != hl2::kNpcRadius) continue;
        if (FloatAt(hit + kOtherOperand) != hl2::kBasicNpcRadius) continue;
        found = hit;
        ++count;
    }
    if (count != 1) {
        g_gaveUp = true;
        return false;
    }
    g_defaultSize = found;

    auto flying = FindPatternAll(g_server, kFlyingPattern);
    if (flying.size() == 1) std::memcpy(&g_flagsOffset, flying[0] + kFlagsOperand, 4);
    if (g_flagsOffset > kLargestOffset) g_flagsOffset = 0;
    if (!g_flagsOffset) LogWarn("Flying enemies: the game's check was not found. The 8.1 degree limit applies to them too.");
    return true;
}

bool ServerTargetFlying(void* serverTarget) {
    if (!serverTarget || !TargetSizeInit() || !g_flagsOffset) return false;
    __try {
        uint32_t flags;
        std::memcpy(&flags, static_cast<uint8_t*>(serverTarget) + g_flagsOffset, 4);
        return (flags & kFlying) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool TargetFlying(uint8_t* clientTarget) {
    if (!clientTarget || !TargetSizeInit() || !ToolsInit()) return false;
    return ServerTargetFlying(ServerEntity(clientTarget));
}

float ServerTargetSize(void* serverPlayer, void* serverTarget) {
    if (!serverPlayer || !serverTarget || !TargetSizeInit()) return -1.0f;
    if (g_slot < 0) {
        g_slot = FindSlot(serverPlayer);
        if (g_slot < 0) return -1.0f;
        Log("Target sizes: asking the game for each enemy (server+0x%X, slot %d).",
            static_cast<unsigned>(g_defaultSize - g_server.base), g_slot);
    }
    __try {
        uint8_t* fn = (*reinterpret_cast<uint8_t***>(serverTarget))[g_slot];
        constexpr size_t kLook = 21;
        if (!InText(fn, kLook)) return -1.0f;
        hl2::GameSize s;
        s.size = reinterpret_cast<SizeFn>(fn)(serverTarget, nullptr);
        s.defaultSize = reinterpret_cast<SizeFn>(g_defaultSize)(serverTarget, nullptr);
        s.fixed = fn[0] == 0xD9 && fn[1] == 0x05 && fn[6] == 0xC3;  // fld [number]; ret
        s.asksMode = std::memcmp(fn + kModeCheck, "\x83\xF8\x02\x75\x07\xD9\x05", 7) == 0;
        return hl2::EnhancedSize(s);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1.0f;
    }
}

float TargetSize(uint8_t* clientPlayer, uint8_t* clientTarget) {
    if (!clientPlayer || !clientTarget) return -1.0f;
    if (!TargetSizeInit()) return Unknown("the game's size function was not recognized");
    if (!ToolsInit()) return Unknown("the game's entity lookup was not recognized");
    void* player = ServerEntity(clientPlayer);
    if (!player) return Unknown("the game's own copy of the player was not found");
    void* target = ServerEntity(clientTarget);
    if (!target) return -1.0f;  // it just died or was removed
    float size = ServerTargetSize(player, target);
    return size > 0.0f ? size : Unknown("the size function was not found on the player or the target");
}

} // namespace hl2aim
