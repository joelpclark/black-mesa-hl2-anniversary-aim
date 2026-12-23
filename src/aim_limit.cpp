#include "aim_limit.h"

#include "hl2_rules.h"
#include "log.h"
#include "scan.h"

#include <cstdint>
#include <cstring>
#include <vector>

namespace hl2aim {
namespace {

constexpr float kStockLimit = 0.9921875f;
volatile float g_limit = hl2::kMaxDeflection;  // the game reads this once the patch is in

// The weapon's whole function: fld dword [limit]; ret
const std::vector<int> kWeaponLimitPattern = {0xCC, 0xD9, 0x05, 0x100, 0x100, 0x100, 0x100, 0xC3, 0xCC};
constexpr size_t kWeaponOperand = 3;
// In the target search: movss xmm0, [limit]; comiss xmm0, [ebp-60h]; jbe
const std::vector<int> kSearchLimitPattern = {0xF3, 0x0F, 0x10, 0x05, 0x100, 0x100, 0x100, 0x100,
                                              0x0F, 0x2F, 0x45, 0xA0, 0x76};
constexpr size_t kSearchOperand = 4;

struct Patch {
    uint8_t* at;
    uint32_t original;
};
std::vector<Patch> g_patches;
bool g_installed = false;
bool g_gaveUp = false;

// Matches whose operand is the address of the stock limit.
std::vector<uint8_t*> LimitOperands(const Module& m, const std::vector<int>& pattern, size_t operand) {
    std::vector<uint8_t*> out;
    for (uint8_t* hit : FindPatternAll(m, pattern)) {
        uint32_t address;
        std::memcpy(&address, hit + operand, 4);
        uint8_t* value = reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(address));
        if (value < m.rdata.begin || value + 4 > m.rdata.end) continue;
        if (std::memcmp(value, &kStockLimit, 4) == 0) out.push_back(hit + operand);
    }
    return out;
}

} // namespace

bool AimLimitInstalled() { return g_installed; }

void AimLimitUseHl2(bool on) { g_limit = on ? hl2::kMaxDeflection : kStockLimit; }

bool AimLimitInstall() {
    if (g_installed) return true;
    if (g_gaveUp) return false;
    Module server = FindModule("server.dll");
    if (!server.ok()) return false;  // not loaded yet; try again later

    auto weapon = LimitOperands(server, kWeaponLimitPattern, kWeaponOperand);
    auto search = LimitOperands(server, kSearchLimitPattern, kSearchOperand);
    if (weapon.size() != 1 || search.size() != 1) {
        LogWarn("Aim limit: expected 1 weapon and 1 search limit, found %u and %u. Limit left at 7.2 degrees.",
                static_cast<unsigned>(weapon.size()), static_cast<unsigned>(search.size()));
        g_gaveUp = true;
        return false;
    }
    uint32_t ours = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_limit));
    for (uint8_t* at : {weapon[0], search[0]}) {
        uint32_t original;
        std::memcpy(&original, at, 4);
        if (!WriteCode32(at, ours)) {
            LogWarn("Aim limit: could not patch the limit. Limit left at 7.2 degrees.");
            AimLimitRestore();
            g_gaveUp = true;
            return false;
        }
        g_patches.push_back({at, original});
    }
    g_installed = true;
    Log("Aim limit: targets found up to HL2's 8.1 degrees from the crosshair (server+0x%X, +0x%X).",
        static_cast<unsigned>(weapon[0] - server.base), static_cast<unsigned>(search[0] - server.base));
    return true;
}

void AimLimitRestore() {
    for (const Patch& p : g_patches) WriteCode32(p.at, p.original);
    g_patches.clear();
    if (g_installed) Log("Aim limit restored.");
    g_installed = false;
}

} // namespace hl2aim
